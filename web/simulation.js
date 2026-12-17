import { MoneyFormatter } from "/assets/money.js";
import { AdaptationUi } from "/assets/adaptation.js";

export class SimulationUi {
  #api;
  #submit;
  #activity;
  #refresh;
  #showSales;
  #showOperation;
  #state = null;
  #job = null;
  #views = new Map();
  #pointViews = new Map();
  #blocked = true;
  #observing = true;
  #timer = null;
  #polling = false;
  #generation = 0;
  #signature = "";
  #summarySelectedDay = 0;
  #summaryLoadedKey = "";
  #summaryPendingKey = "";
  #summaryRequests = new Map();
  #summaryRun = 0;
  #latestSummary = true;
  #stopping = false;

  #element(id) { return document.getElementById(id); }

  #make(tag, className, text) {
    const node = document.createElement(tag);
    node.className = className;
    node.textContent = text;
    return node;
  }

  #text(id, value) {
    const node = this.#element(id);
    const text = String(value);
    if (node.textContent !== text) node.textContent = text;
  }

  #active() {
    if (this.#job === null) return false;
    const statuses = ["queued", "running", "stopping"];
    return statuses.includes(this.#job.status);
  }

  #ruleView(rule, name) {
    let view = this.#views.get(rule.productId);
    if (view) return view;
    const form = this.#make("form", "automation-rule", "");
    const heading = this.#make("h3", "", name);
    const enabledLabel = this.#make("label", "rule-toggle", "");
    const enabled = this.#make("input", "", "");
    enabled.type = "checkbox";
    enabled.setAttribute("data-mutation", "");
    const enabledText = this.#make("span", "", "Использовать автозакупку");
    enabledLabel.append(enabled, enabledText);
    const fields = this.#make("div", "rule-fields", "");
    const inputs = [];
    for (const label of ["Порог, ед.", "Цель, ед."]) {
      const wrapper = this.#make("label", "", label);
      const input = this.#make("input", "", "");
      input.type = "number";
      input.min = "0";
      input.max = String(this.#state.capacity);
      input.step = "1";
      input.required = true;
      input.inputMode = "numeric";
      input.setAttribute("data-mutation", "");
      wrapper.append(input);
      fields.append(wrapper);
      inputs.push(input);
    }
    const button = this.#make("button", "button secondary", "Сохранить правило");
    button.type = "submit";
    button.setAttribute("data-mutation", "");
    const draft = this.#make("p", "help rule-draft", "");
    const attempt = this.#make("p", "help rule-attempt", "Попыток автозакупки ещё не было.");
    form.append(heading, enabledLabel, fields, button, draft, attempt);
    view = { form, enabled, threshold: inputs[0], target: inputs[1], button, draft, attempt, dirty: false };
    form.addEventListener("input", () => {
      view.dirty = true;
      view.draft.textContent = "Есть несохранённые изменения.";
    });
    form.addEventListener("submit", event => {
      event.preventDefault();
      if (this.#blocked || this.#state === null) return;
      const threshold = Number(view.threshold.value);
      const target = Number(view.target.value);
      const validThreshold = Number.isInteger(threshold);
      const validTarget = Number.isInteger(target);
      if (!validThreshold || !validTarget || threshold < 0 || target < threshold || target > this.#state.capacity || (view.enabled.checked && threshold < 1)) {
        view.draft.textContent = `Для включённого правила: 1 ≤ порог ≤ цель ≤ ${this.#state.capacity}. Введите целые значения.`;
        return;
      }
      this.#submit("/api/automation", { pointId: this.#state.pointId, productId: rule.productId, enabled: view.enabled.checked, threshold, target });
    });
    this.#views.set(rule.productId, view);
    const container = this.#element("automation-rules");
    container.append(form);
    return view;
  }

  #controls() {
    const active = this.#active();
    const controls = document.querySelectorAll("#simulation-form input, #simulation-form button");
    for (const control of controls) control.disabled = this.#blocked || active;
    for (const view of this.#views.values()) {
      for (const input of [view.enabled, view.threshold, view.target, view.button]) input.disabled = this.#blocked || active;
    }
    const stop = this.#element("simulation-stop");
    stop.disabled = !this.#observing || !active || this.#job.status === "stopping" || this.#stopping;
  }

  async #attempts() {
    if (this.#state === null) return;
    const point = this.#state.pointId;
    try {
      const snapshot = await this.#api.query("/api/automation", {});
      if (!this.#observing || this.#state.pointId !== point) return;
      for (const attempt of snapshot.attempts) {
        const view = this.#views.get(attempt.productId);
        if (!view) continue;
        let message;
        if (attempt.type === "supply") {
          const cost = MoneyFormatter.Amount(attempt.total);
          message = `День ${attempt.day}: поставлено ${attempt.quantity} ед. за ${cost}.`;
        } else {
          const cost = MoneyFormatter.Amount(attempt.requestedTotal);
          message = `День ${attempt.day}: заказ ${attempt.quantity} ед. за ${cost} отклонён. ${attempt.reason}`;
        }
        if (view.attempt.textContent !== message) view.attempt.textContent = message;
      }
      const names = this.#state.products.map(product => product.name);
      const order = names.join(" → ");
      this.#text("automation-status", `Настройки точки № ${point} сохранены. Снимок № ${snapshot.revision}. Порядок: ${order}.`);
    } catch (error) {
      if (this.#observing) this.#text("automation-status", `Результаты автозакупок не обновлены: ${error.message}`);
    }
  }

  async #poll() {
    if (!this.#observing || this.#polling) return;
    this.#polling = true;
    const generation = this.#generation;
    try {
      const response = await this.#api.query("/api/simulation", {});
      if (!this.#observing || generation !== this.#generation) return;
      this.applyJob(response.job, false);
      const job = response.job;
      const signature = job === null ? "none" : `${job.id}:${job.completedDays}:${job.status}`;
      if (signature !== this.#signature) {
        const updated = await this.#refresh();
        if (updated && this.#observing && generation === this.#generation) {
          this.#signature = signature;
          await this.#attempts();
        }
      }
    } catch (error) {
      if (this.#observing) {
        this.#text("simulation-error", `Статус не подтверждён: ${error.message}`);
        this.#activity(true);
      }
    } finally {
      this.#polling = false;
      if (this.#observing) this.#timer = setTimeout(() => this.#poll(), 500);
    }
  }

  async #stop() {
    if (!this.#active() || this.#stopping) return;
    this.#stopping = true;
    this.#controls();
    try {
      const path = `/api/simulation/${this.#job.id}/stop`;
      const response = await this.#api.trade(path, {});
      if (this.#observing) this.applyJob(response.job, true);
    } catch (error) {
      if (this.#observing) this.#text("simulation-error", `Остановка не подтверждена. Повтор безопасен: ${error.message}`);
    } finally {
      this.#stopping = false;
      this.#controls();
    }
  }

  async #summary(day) {
    if (!this.#observing) return;
    const scope = this.#element("summary-point");
    const pointId = Number(scope.value);
    const key = `${day}:${pointId}`;
    if (this.#summaryPendingKey === key) return;
    const run = ++this.#summaryRun;
    this.#summarySelectedDay = day;
    this.#summaryLoadedKey = "";
    this.#summaryPendingKey = key;
    const area = pointId === 0 ? "Вся сеть" : `Точка № ${pointId}`;
    const container = this.#element("day-summary");
    container.replaceChildren();
    container.setAttribute("aria-busy", "true");
    this.#text("day-summary-status", `${area} · загружаем итог дня ${day}…`);
    let request;
    try {
      request = this.#summaryRequests.get(key);
      if (request === undefined) {
        request = this.#api.query(`/api/days/${day}`, { pointId });
        this.#summaryRequests.set(key, request);
      }
      const summary = await request;
      if (!this.#observing || run !== this.#summaryRun) return;
      const requests = this.#make("p", "", `Покупатели: ${summary.requests} запросов · ${summary.purchasesCount} покупок · ${summary.unfulfilled} уходов без покупки.`);
      const values = this.#make("div", "report-values", "");
      for (const [field, label] of [["revenue", "Выручка"], ["purchases", "Закупки"], ["rent", "Аренда"], ["expansion", "Развитие"], ["result", "Денежный результат"], ["cash", "Касса"], ["wallet", "Личный кошелёк"]]) {
        const line = this.#make("p", "", label);
        const amount = MoneyFormatter.Amount(summary[field]);
        const strong = this.#make("strong", "", amount);
        line.append(strong);
        values.append(line);
      }
      const stocks = [];
      for (const product of summary.products) stocks.push(`${product.name}: ${product.stock} ед.`);
      const stockText = stocks.join(" · ");
      const remaining = this.#make("p", "", `Остатки: ${stockText}`);
      container.append(requests, values, remaining);
      for (const attempt of summary.automation) {
        const accepted = attempt.type === "supply";
        const value = accepted ? attempt.total : attempt.requestedTotal;
        const cost = MoneyFormatter.Amount(value);
        const result = accepted ? "поставка принята" : `отказ: ${attempt.reason}`;
        const line = this.#make("p", accepted ? "success-text" : "danger-text", `Точка № ${attempt.pointId} · автозакупка: ${attempt.productName}, ${attempt.quantity} ед., ${cost} — ${result}.`);
        container.append(line);
      }
      if (summary.automation.length === 0) {
        const line = this.#make("p", "help", "Автозакупки в этот день не запускались.");
        container.append(line);
      }
      AdaptationUi.RenderDay(container, summary.adaptation, this.#showSales, this.#showOperation);
      this.#text("day-summary-status", `${area} · день ${summary.day} завершён и сохранён. Финансы включают ручные действия этого дня.`);
      this.#summaryLoadedKey = key;
    } catch (error) {
      if (!this.#observing || run !== this.#summaryRun) return;
      container.replaceChildren();
      const message = error.code === "not_found" ? "Нет итога за этот день в выбранной области." : error.message;
      this.#text("day-summary-status", `${area} · день ${day}: ${message} Нажмите «Показать итог», чтобы повторить запрос.`);
    } finally {
      const pending = this.#summaryRequests.get(key);
      if (pending === request) this.#summaryRequests.delete(key);
      if (this.#observing && run === this.#summaryRun) {
        this.#summaryPendingKey = "";
        container.setAttribute("aria-busy", "false");
      }
    }
  }

  applyJob(job, fromCommand) {
    if (fromCommand) ++this.#generation;
    this.#job = job;
    const active = this.#active();
    this.#activity(active);
    const labels = { queued: "Ожидает расчёта", running: "Выполняется", stopping: "Остановка после текущего дня", completed: "Завершено", cancelled: "Остановлено", interrupted: "Прервано при закрытии программы", failed: "Ошибка расчёта" };
    const progress = this.#element("simulation-progress");
    progress.max = job === null ? 1 : job.requestedDays;
    progress.value = job === null ? 0 : job.completedDays;
    const caption = job === null ? "Расчёт дней ещё не запускался." : `${labels[job.status]} · ${job.completedDays} из ${job.requestedDays} дней`;
    this.#text("simulation-status", caption);
    this.#text("simulation-error", job === null ? "" : job.error);
    this.#controls();
  }

  updateState(state) {
    const changed = this.#state !== null && this.#state.pointId !== state.pointId;
    if (changed) {
      this.#pointViews.set(this.#state.pointId, this.#views);
      const saved = this.#pointViews.get(state.pointId);
      this.#views = saved || new Map();
      const container = this.#element("automation-rules");
      container.replaceChildren();
      for (const view of this.#views.values()) container.append(view.form);
      ++this.#summaryRun;
      this.#summaryLoadedKey = "";
      this.#summaryPendingKey = "";
    }
    this.#state = state;
    for (const rule of state.rules) {
      let name = rule.productId;
      for (const product of state.products) {
        if (product.id === rule.productId) name = product.name;
      }
      const view = this.#ruleView(rule, name);
      view.threshold.max = state.capacity;
      view.target.max = state.capacity;
      if (!view.dirty) {
        view.enabled.checked = rule.enabled;
        view.threshold.value = rule.threshold;
        view.target.value = rule.target;
        view.draft.textContent = rule.enabled ? "Сохранено · срабатывает при остатке строго ниже порога." : "Сохранено · правило выключено.";
      }
    }
    if (changed) this.#attempts();
    const dayInput = this.#element("summary-day");
    const latestDay = state.day - 1;
    dayInput.max = latestDay > 0 ? latestDay : 1;
    const summaryDay = this.#latestSummary ? latestDay : this.#summarySelectedDay;
    const scope = this.#element("summary-point");
    const pointId = Number(scope.value);
    const key = `${summaryDay}:${pointId}`;
    const needsSummary = this.#latestSummary || changed;
    if (needsSummary && summaryDay > 0 && key !== this.#summaryLoadedKey && key !== this.#summaryPendingKey) {
      dayInput.value = summaryDay;
      this.#summary(summaryDay);
    }
    this.#controls();
  }

  confirmRule(productId) {
    const view = this.#views.get(productId);
    if (view) view.dirty = false;
  }

  setBlocked(blocked) {
    this.#blocked = blocked;
    this.#controls();
  }

  close() {
    this.#observing = false;
    if (this.#timer !== null) clearTimeout(this.#timer);
    ++this.#summaryRun;
    this.#controls();
  }

  constructor(api, submit, activity, refresh, showSales, showOperation) {
    this.#api = api;
    this.#submit = submit;
    this.#activity = activity;
    this.#refresh = refresh;
    this.#showSales = showSales;
    this.#showOperation = showOperation;
  }

  start() {
    const form = this.#element("simulation-form");
    form.addEventListener("submit", event => {
      event.preventDefault();
      if (this.#blocked || this.#state === null || this.#active()) return;
      const input = this.#element("simulation-days");
      const days = Number(input.value);
      const integer = Number.isInteger(days);
      if (!integer || days < 1 || days > 365) {
        this.#text("simulation-error", "Введите целое число дней от 1 до 365.");
        return;
      }
      this.#submit("/api/simulation", { expectedDay: this.#state.day, days });
    });
    const stop = this.#element("simulation-stop");
    stop.addEventListener("click", () => this.#stop());
    const summary = this.#element("day-summary-form");
    summary.addEventListener("submit", event => {
      event.preventDefault();
      const input = this.#element("summary-day");
      const day = Number(input.value);
      const integer = Number.isInteger(day);
      if (!integer || day < 1 || this.#state === null || day >= this.#state.day) return;
      this.#latestSummary = false;
      this.#summary(day);
    });
    const scope = this.#element("summary-point");
    scope.addEventListener("change", () => {
      if (this.#summarySelectedDay > 0) this.#summary(this.#summarySelectedDay);
    });
    const latest = this.#element("summary-latest");
    latest.addEventListener("click", () => {
      this.#latestSummary = true;
      if (this.#state === null || this.#state.day <= 1) return;
      const day = this.#state.day - 1;
      const input = this.#element("summary-day");
      input.value = day;
      this.#summary(day);
    });
    this.#poll();
  }
}
