import { MoneyFormatter } from "/assets/money.js";
import { AccountingUi } from "/assets/accounting.js";

export class NetworkUi {
  #api;
  #submit;
  #select;
  #state = null;
  #blocked = true;
  #switchBlocked = true;
  #stages = [];
  #optionsSignature = "";
  #financeRun = 0;
  #financeRevision = null;

  #element(id) { return document.getElementById(id); }

  #make(tag, text) {
    const element = document.createElement(tag);
    element.textContent = text;
    return element;
  }

  #options(select, items, all) {
    const previous = select.value;
    const nodes = [];
    if (all) {
      const option = this.#make("option", "Вся сеть");
      option.value = "0";
      nodes.push(option);
    }
    for (const item of items) {
      const option = this.#make("option", item.name);
      option.value = item.id;
      nodes.push(option);
    }
    select.replaceChildren(...nodes);
    for (const option of nodes) {
      if (option.value === previous) select.value = previous;
    }
  }

  #controls() {
    const selector = this.#element("point-selector");
    selector.disabled = this.#switchBlocked;
    for (const stage of this.#stages) stage.button.disabled = this.#blocked || !stage.available;
    const controls = document.querySelectorAll("#transfer-form [data-mutation]");
    const unavailable = this.#state === null || this.#state.points.length < 2;
    for (const control of controls) control.disabled = this.#blocked || unavailable;
  }

  async #finances() {
    if (this.#state === null) return;
    const run = ++this.#financeRun;
    const revision = this.#state.revision;
    const query = { fromDay: 1, toDay: this.#state.day, pointId: 0, expectedRevision: revision };
    const target = this.#element("network-finances");
    try {
      const report = await this.#api.query("/api/report", query);
      if (run !== this.#financeRun || this.#state.revision !== revision) return;
      const purchases = MoneyFormatter.Amount(report.purchases);
      const rent = MoneyFormatter.Amount(report.rent);
      const expansion = MoneyFormatter.Amount(report.expansion);
      const result = MoneyFormatter.Amount(report.result);
      target.textContent = `Сеть за всё время: закупки ${purchases} · аренда ${rent} · развитие ${expansion} · результат ${result}.`;
      this.#financeRevision = revision;
    } catch (error) {
      if (run === this.#financeRun) target.textContent = `Финансовая сводка не обновлена: ${error.message}`;
    }
  }

  constructor(api, submit, select) {
    this.#api = api;
    this.#submit = submit;
    this.#select = select;
  }

  setBlocked(blocked, switchBlocked) {
    this.#blocked = blocked;
    this.#switchBlocked = switchBlocked;
    this.#controls();
  }

  updateState(state, simulationActive) {
    const previousPoint = this.#state === null ? null : this.#state.pointId;
    this.#state = state;
    const pointNames = state.points.map(point => `${point.id}:${point.name}`);
    const signature = pointNames.join("|");
    if (signature !== this.#optionsSignature) {
      this.#optionsSignature = signature;
      for (const id of ["point-selector", "transfer-source", "transfer-target"]) {
        const select = this.#element(id);
        this.#options(select, state.points, false);
      }
      for (const id of ["report-point", "reconcile-point", "summary-point"]) {
        const select = this.#element(id);
        this.#options(select, state.points, true);
      }
      const journal = document.querySelector('#journal-filter select[name="pointId"]');
      this.#options(journal, state.points, true);
    }
    const selector = this.#element("point-selector");
    selector.value = state.pointId;
    if (previousPoint !== state.pointId) {
      const source = this.#element("transfer-source");
      source.value = state.pointId;
    }
    const overview = this.#element("network-overview");
    const nodes = [];
    const stages = ["Ларёк", "Магазин", "Торговая сеть"];
    const cash = MoneyFormatter.Amount(state.networkCash);
    const revenue = MoneyFormatter.Amount(state.networkRevenue);
    const heading = this.#make("p", `${stages[state.stage]} · точек: ${state.points.length} · общая касса ${cash} · выручка ${revenue}`);
    nodes.push(heading);
    for (const point of state.points) {
      const balance = MoneyFormatter.Amount(point.cash);
      const debt = BigInt(point.cash) < 0n;
      const line = this.#make("p", `${point.name}: ${balance}${debt ? " · задолженность, расширение заблокировано" : ""}`);
      if (debt) line.className = "danger-text";
      nodes.push(line);
    }
    overview.replaceChildren(...nodes);
    const container = this.#element("development-stages");
    const cards = [];
    this.#stages = [];
    for (const stage of state.development) {
      const card = this.#make("article", "");
      card.className = "development-stage";
      const title = this.#make("h3", stage.title);
      const description = this.#make("p", stage.description);
      const list = this.#make("ul", "");
      for (const text of stage.requirements) {
        const item = this.#make("li", text);
        list.append(item);
      }
      const cost = MoneyFormatter.Amount(stage.cost);
      const transfer = MoneyFormatter.Amount(stage.transfer);
      const amount = this.#make("p", `Расход ${cost} · перевод ${transfer}. Источник: ${state.pointName}.`);
      const button = this.#make("button", stage.action === "upgrade" ? "Улучшить до магазина" : "Открыть новую точку");
      button.type = "button";
      button.className = "button primary";
      button.addEventListener("click", () => this.#submit(`/api/development/${stage.action}`, { pointId: state.pointId }));
      this.#stages.push({ button, available: stage.available });
      card.append(title, description, amount, list, button);
      cards.push(card);
    }
    container.replaceChildren(...cards);
    const filter = document.querySelector('#journal-filter select[name="productId"]');
    const productIds = state.products.map(product => product.id);
    const productSignature = productIds.join("|");
    if (filter.dataset.signature !== productSignature) {
      filter.dataset.signature = productSignature;
      const previous = filter.value;
      const all = this.#make("option", "Все товары");
      all.value = "";
      const options = [all];
      for (const product of state.products) {
        const option = this.#make("option", product.name);
        option.value = product.id;
        options.push(option);
      }
      filter.replaceChildren(...options);
      filter.value = previous;
      if (filter.selectedIndex < 0) filter.value = "";
    }
    if (!simulationActive && this.#financeRevision !== state.revision) this.#finances();
    if (simulationActive && this.#financeRevision !== state.revision) {
      const finance = this.#element("network-finances");
      finance.textContent = "Дни рассчитываются. Для расходов и результата запросите свежую финансовую сводку.";
    }
    this.#controls();
  }

  start() {
    const selector = this.#element("point-selector");
    selector.addEventListener("change", () => {
      const point = Number(selector.value);
      this.#select(point);
    });
    const form = this.#element("transfer-form");
    form.addEventListener("submit", event => {
      event.preventDefault();
      if (this.#blocked) return;
      try {
        const source = this.#element("transfer-source");
        const target = this.#element("transfer-target");
        const input = this.#element("transfer-amount");
        const amount = AccountingUi.ParseAmount(input.value);
        const pointId = Number(source.value);
        const targetPointId = Number(target.value);
        this.#submit("/api/transfer", { pointId, targetPointId, amount });
      } catch (error) {
        const status = this.#element("transfer-status");
        status.textContent = error.message;
      }
    });
    const refresh = this.#element("network-refresh");
    refresh.addEventListener("click", () => this.#finances());
  }
}
