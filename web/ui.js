import { ApiClient } from "/assets/api.js";
import { AccountingUi } from "/assets/accounting.js";
import { MoneyFormatter } from "/assets/money.js";
import { OperationView } from "/assets/operation_view.js";

class UiController {
  #api;
  #accounting;
  #state = null;
  #pending = null;
  #busy = false;
  #refreshing = false;
  #lifecycle = "running";
  #lastAnimated = 0n;
  #resyncBudget = 1;
  #resyncRequested = false;
  #syncTimer = null;

  #element(id) {
    return document.getElementById(id);
  }

  #make(tag, className, text) {
    const element = document.createElement(tag);
    element.className = className;
    element.textContent = text;
    return element;
  }

  #text(id, text) {
    const element = this.#element(id);
    element.textContent = text;
  }

  #notice(message, tone) {
    const element = this.#element("notice");
    element.textContent = message;
    element.dataset.tone = tone;
  }

  #controls() {
    const running = this.#lifecycle === "running";
    const closing = this.#lifecycle === "closing";
    const working = closing || (running && (this.#busy || this.#refreshing));
    document.body.dataset.lifecycle = this.#lifecycle;
    document.body.dataset.busy = working ? "true" : "false";
    const blocked = this.#busy || this.#refreshing || !running || this.#pending !== null || this.#state === null;
    const controls = document.querySelectorAll("#supply-form input, #supply-form select, #supply-form button, #sale-form input, #sale-form select, #sale-form button");
    for (const control of controls) {
      control.disabled = blocked;
    }
    this.#accounting.setBlocked(blocked);
    this.#accounting.setActive(running);
    const exit = this.#element("exit");
    exit.disabled = this.#busy || !running;
    exit.hidden = !running;
    const retry = this.#element("retry");
    retry.hidden = this.#pending === null || !running;
    retry.disabled = this.#busy || this.#refreshing;
    const refresh = this.#element("refresh");
    refresh.disabled = this.#busy || !running || this.#refreshing;
    const gameScreen = this.#element("game-screen");
    gameScreen.hidden = !running;
    const exitScreen = this.#element("exit-screen");
    exitScreen.hidden = running;
    const retryExit = this.#element("retry-exit");
    retryExit.hidden = this.#lifecycle !== "unconfirmed";
    retryExit.disabled = this.#busy;
    const homeLink = this.#element("home-link");
    if (running) {
      homeLink.setAttribute("href", "/");
      homeLink.removeAttribute("aria-disabled");
    } else {
      homeLink.removeAttribute("href");
      homeLink.setAttribute("aria-disabled", "true");
    }
  }

  #showExitState() {
    const labels = { closing: "Завершается", closed: "Закрыто", unconfirmed: "Завершение не подтверждено" };
    const label = labels[this.#lifecycle];
    this.#text("lifecycle-label", label);
    this.#text("lifecycle-footer", "Для следующего запуска откройте ShopSimulator.exe. Базу сохранения удалять не нужно.");
    const panels = document.querySelectorAll("[data-exit-state]");
    for (const panel of panels) {
      panel.hidden = panel.dataset.exitState !== this.#lifecycle;
    }
    const error = this.#element("exit-error");
    error.hidden = this.#lifecycle !== "unconfirmed";
    document.title = `${label} · Shop Simulator`;
    this.#controls();
    const heading = this.#element(`${this.#lifecycle}-title`);
    heading.focus();
  }

  #icon(productId) {
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    const use = document.createElementNS("http://www.w3.org/2000/svg", "use");
    svg.setAttribute("aria-hidden", "true");
    use.setAttribute("href", `#${productId}-icon`);
    svg.append(use);
    return svg;
  }

  #renderProducts() {
    const cards = this.#element("stock-cards");
    const shelf = this.#element("shelf-products");
    cards.replaceChildren();
    shelf.replaceChildren();
    for (const product of this.#state.products) {
      const card = this.#make("article", "stock-card", "");
      const heading = this.#make("h3", "", product.name);
      const stock = this.#make("p", "stock", `${product.stock} `);
      const unit = this.#make("small", "", "ед.");
      stock.append(unit);
      const prices = this.#make("div", "prices", "");
      const purchase = MoneyFormatter.Amount(product.purchasePrice);
      const retail = MoneyFormatter.Amount(product.retailPrice);
      const purchaseLine = this.#make("div", "", `Закупка ${purchase}`);
      const retailLine = this.#make("div", "", `Продажа ${retail}`);
      prices.append(purchaseLine, retailLine);
      card.append(heading, stock, prices);
      if (product.stock === 0) {
        const empty = this.#make("span", "empty-label", "Нет в наличии");
        heading.append(empty);
      }
      cards.append(card);
      const shelfItem = this.#make("div", product.stock === 0 ? "empty" : "", "");
      const icon = this.#icon(product.id);
      const label = this.#make("span", "shelf-label", product.name);
      shelfItem.append(icon, label);
      shelf.append(shelfItem);
    }
    for (const kind of ["supply", "sale"]) {
      const select = this.#element(`${kind}-product`);
      const previous = select.value;
      select.replaceChildren();
      for (const product of this.#state.products) {
        const option = this.#make("option", "", product.name);
        option.value = product.id;
        option.selected = product.id === previous;
        select.append(option);
      }
    }
    this.#prices();
  }

  #prices() {
    if (this.#state === null) return;
    for (const kind of ["supply", "sale"]) {
      const select = this.#element(`${kind}-product`);
      for (const product of this.#state.products) {
        if (product.id !== select.value) continue;
        const amount = kind === "supply" ? product.purchasePrice : product.retailPrice;
        const formatted = MoneyFormatter.Amount(amount);
        const label = kind === "supply" ? "Закупочная цена" : "Розничная цена";
        this.#text(`${kind}-price`, `${label}: ${formatted} за единицу`);
      }
    }
  }

  #renderState(state) {
    const revision = BigInt(state.revision);
    if (this.#state !== null) {
      const previous = BigInt(this.#state.revision);
      if (revision < previous) return false;
    }
    this.#state = state;
    const cash = MoneyFormatter.Amount(state.cash);
    const revenue = MoneyFormatter.Amount(state.revenue);
    this.#text("cash", cash);
    const negative = BigInt(state.cash) < 0n;
    const cashElement = this.#element("cash");
    cashElement.classList.toggle("danger-text", negative);
    const cashCaption = negative ? "Отрицательный остаток кассы означает задолженность" : "Обновляется после сохранения";
    this.#text("cash-caption", cashCaption);
    this.#text("revenue", revenue);
    this.#text("capacity", `${state.used} / ${state.capacity} ед.`);
    this.#text("day", `День ${state.day}`);
    const bar = this.#element("capacity-bar");
    bar.max = state.capacity;
    bar.value = state.used;
    this.#renderProducts();
    const caption = state.used === 0 ? "Полки пока пусты. Начните с небольшой поставки." : "Ларёк открыт. На полках — ваши товары, у прилавка — новые возможности.";
    this.#text("scene-caption", caption);
    const stages = this.#element("development-stages");
    stages.replaceChildren();
    for (const stage of state.development) {
      const card = this.#make("article", "development-stage", "");
      const heading = this.#make("h3", "", stage.title);
      const description = this.#make("p", "", stage.description);
      const requirements = this.#make("ul", "", "");
      for (const text of stage.requirements) {
        const item = this.#make("li", "", text);
        requirements.append(item);
      }
      card.append(heading, description, requirements);
      stages.append(card);
    }
    this.#accounting.updateState(state);
    this.#controls();
    return true;
  }

  #renderOperations(operations) {
    const table = this.#element("operations");
    table.replaceChildren();
    const names = { opening: "Начальный капитал", supply: "Поставка", sale: "Продажа", unfulfilled: "Нет товара", withdrawal: "Изъятие", price_change: "Изменение цены", rent_accrued: "Аренда начислена", debt_payment: "Оплата долга", day_closed: "Аренда и завершение дня" };
    for (const operation of operations) {
      const row = this.#make("tr", "", "");
      const number = this.#make("td", "", `№ ${operation.id}`);
      const day = this.#make("span", "operation-sub", `День ${operation.day}`);
      number.append(day);
      const kindCell = this.#make("td", "", "");
      const kind = this.#make("span", "operation-kind", names[operation.type]);
      kind.dataset.kind = operation.type;
      const source = operation.source === "system" ? "Система" : "Вручную";
      const sourceNode = this.#make("span", "operation-sub", source);
      kindCell.append(kind, sourceNode);
      if (operation.reason) {
        const reason = this.#make("span", "operation-reason", operation.reason);
        kindCell.append(reason);
      }
      const product = this.#make("td", "", operation.productName || "—");
      const description = OperationView.Details(operation);
      if (description) {
        const detail = this.#make("span", "operation-sub", description);
        product.append(detail);
      }
      const movements = [];
      for (const field of ["cashDelta", "walletDelta"]) {
        const formatted = MoneyFormatter.Change(operation[field]);
        const cell = this.#make("td", "money-movement", formatted);
        movements.push(cell);
      }
      const before = MoneyFormatter.Amount(operation.cashBefore);
      const after = MoneyFormatter.Amount(operation.cashAfter);
      const cash = this.#make("td", "", `${before} → ${after}`);
      const action = this.#make("td", "", "");
      const button = this.#make("button", "button quiet", "Открыть");
      button.type = "button";
      button.addEventListener("click", () => this.#accounting.showJournal(operation.id));
      action.append(button);
      row.append(number, kindCell, product, ...movements, cash, action);
      table.append(row);
    }
    if (operations.length > 0) {
      const latest = BigInt(operations[0].id);
      if (latest > this.#lastAnimated) this.#lastAnimated = latest;
    }
  }

  #savePending() {
    try {
      if (this.#pending === null) {
        sessionStorage.removeItem("shop-pending-command");
      } else {
        const text = JSON.stringify(this.#pending);
        sessionStorage.setItem("shop-pending-command", text);
      }
    } catch {
      // Storage can be disabled. The in-memory identifier still protects retries in this tab.
    }
  }

  #restorePending() {
    try {
      const text = sessionStorage.getItem("shop-pending-command");
      if (!text) return;
      const pending = JSON.parse(text);
      const tradePath = pending.path === "/api/supply" || pending.path === "/api/sale";
      const validQuantity = Number.isInteger(pending.command.quantity);
      const validTrade = tradePath && validQuantity && typeof pending.command.productId === "string";
      const validWithdraw = pending.path === "/api/withdraw" && typeof pending.command.amount === "string";
      const validPrice = pending.path === "/api/price" && typeof pending.command.productId === "string" && typeof pending.command.retailPrice === "string";
      const validDay = pending.path === "/api/end-day" && Number.isInteger(pending.command.expectedDay);
      if ((validTrade || validWithdraw || validPrice || validDay) && typeof pending.command.id === "string") {
        this.#pending = pending;
      }
    } catch {
      this.#pending = null;
    }
  }

  #applySnapshot(state, operations) {
    const applied = this.#renderState(state);
    if (!applied) return false;
    this.#renderOperations(operations);
    return true;
  }

  #newSyncCycle() {
    this.#resyncBudget = 1;
    this.#resyncRequested = false;
    if (this.#syncTimer !== null) clearTimeout(this.#syncTimer);
    this.#syncTimer = null;
  }

  #requestResync() {
    if (this.#lifecycle !== "running") return false;
    if (this.#resyncRequested) return true;
    if (this.#resyncBudget === 0) {
      this.#notice("Состояние снова изменилось в другой вкладке. Нажмите «Обновить состояние».", "error");
      return false;
    }
    --this.#resyncBudget;
    this.#resyncRequested = true;
    this.#drainResync();
    return true;
  }

  #drainResync() {
    if (!this.#resyncRequested || this.#syncTimer !== null || this.#busy || this.#refreshing || this.#lifecycle !== "running") return;
    this.#syncTimer = setTimeout(() => {
      this.#syncTimer = null;
      if (this.#busy || this.#refreshing || this.#lifecycle !== "running") return;
      this.#resyncRequested = false;
      this.#refresh(false);
    }, 0);
  }

  async #refresh(allowRetry) {
    if (this.#refreshing || this.#busy || this.#lifecycle !== "running") return;
    if (allowRetry) this.#newSyncCycle();
    this.#refreshing = true;
    this.#accounting.beginRefresh();
    this.#controls();
    try {
      const state = await this.#api.state();
      if (this.#busy || this.#lifecycle !== "running") return;
      const applied = this.#applySnapshot(state, state.journalEntries);
      if (!applied) return;
      const message = this.#pending === null ? "Сохранение загружено. Все подтверждённые действия записаны в базу." : "Остался запрос без подтверждения. Нажмите «Повторить тот же запрос», чтобы безопасно уточнить его результат.";
      this.#notice(message, this.#pending === null ? "neutral" : "error");
    } catch (error) {
      if (!this.#busy && this.#lifecycle === "running") {
        this.#notice(error.message, "error");
        if (this.#state !== null) this.#accounting.updateState(this.#state);
      }
    } finally {
      this.#refreshing = false;
      this.#controls();
      this.#drainResync();
    }
  }

  async #submit(kind, event) {
    event.preventDefault();
    if (this.#busy || this.#lifecycle !== "running" || this.#pending !== null || this.#refreshing) return;
    const input = this.#element(`${kind}-quantity`);
    const quantity = Number(input.value);
    const integer = Number.isInteger(quantity);
    if (!integer || quantity <= 0 || quantity > 2147483647) {
      this.#notice("Введите целое количество от 1 до 2 147 483 647.", "error");
      return;
    }
    const product = this.#element(`${kind}-product`);
    const id = crypto.randomUUID();
    this.#pending = { path: `/api/${kind}`, command: { id, productId: product.value, quantity } };
    this.#savePending();
    await this.#sendPending();
  }

  async #sendPending() {
    if (this.#pending === null || this.#busy || this.#lifecycle !== "running" || this.#refreshing) return;
    this.#newSyncCycle();
    this.#busy = true;
    this.#accounting.beginRefresh();
    this.#controls();
    this.#notice("Проверяем действие и сохраняем результат…", "neutral");
    const pending = this.#pending;
    try {
      const response = await this.#api.trade(pending.path, pending.command);
      const operationId = BigInt(response.operationId);
      const animate = operationId > this.#lastAnimated;
      this.#pending = null;
      this.#savePending();
      const applied = this.#applySnapshot(response.state, response.journalEntries);
      this.#notice(response.message, response.accepted ? "success" : "error");
      const trade = pending.path === "/api/supply" || pending.path === "/api/sale";
      if (applied && animate && trade) {
        const scene = this.#element("scene");
        const kind = pending.path === "/api/supply" ? "supply" : "sale";
        scene.dataset.event = response.accepted ? kind : "unfulfilled";
        this.#text("scene-caption", response.message);
      }
    } catch (error) {
      if (error.definite) {
        this.#pending = null;
        this.#savePending();
      }
      this.#notice(error.message, "error");
      if (this.#state !== null) this.#accounting.updateState(this.#state);
    } finally {
      this.#busy = false;
      this.#controls();
      this.#drainResync();
    }
  }

  async #exit() {
    if (this.#busy || this.#lifecycle === "closing" || this.#lifecycle === "closed") return;
    this.#busy = true;
    this.#lifecycle = "closing";
    this.#newSyncCycle();
    this.#showExitState();
    try {
      await this.#api.exit();
      this.#lifecycle = "closed";
    } catch (error) {
      this.#lifecycle = "unconfirmed";
      this.#text("exit-error", error.message);
      console.warn("Не удалось подтвердить выход из Shop Simulator.", error);
    } finally {
      this.#busy = false;
      this.#showExitState();
    }
  }

  async #queue(path, fields) {
    if (this.#busy || this.#refreshing || this.#lifecycle !== "running" || this.#pending !== null) return;
    const id = crypto.randomUUID();
    this.#pending = { path, command: { id, ...fields } };
    this.#savePending();
    await this.#sendPending();
  }
  constructor() {
    const meta = document.querySelector('meta[name="session-token"]');
    this.#api = new ApiClient(meta.content);
    this.#accounting = new AccountingUi(this.#api, (path, command) => this.#queue(path, command), () => this.#requestResync());
  }



  start() {
    this.#accounting.start();
    for (const kind of ["supply", "sale"]) {
      const form = this.#element(`${kind}-form`);
      form.addEventListener("submit", event => this.#submit(kind, event));
      const select = this.#element(`${kind}-product`);
      select.addEventListener("change", () => this.#prices());
    }
    const retry = this.#element("retry");
    retry.addEventListener("click", () => this.#sendPending());
    const refresh = this.#element("refresh");
    refresh.addEventListener("click", () => this.#refresh(true));
    const exit = this.#element("exit");
    exit.addEventListener("click", () => this.#exit());
    const retryExit = this.#element("retry-exit");
    retryExit.addEventListener("click", () => this.#exit());
    window.addEventListener("focus", () => this.#refresh(true));
    document.addEventListener("visibilitychange", () => {
      if (!document.hidden) this.#refresh(true);
    });
    const scene = this.#element("scene");
    scene.addEventListener("animationend", () => { delete scene.dataset.event; });
    this.#restorePending();
    this.#refresh(true);
  }

  static Boot() {
    const controller = new UiController();
    controller.start();
  }
}

UiController.Boot();
