export class AdaptationUi {
  #api;
  #submit;
  #state = null;
  #snapshot = null;
  #blocked = true;
  #active = true;
  #ready = false;
  #run = 0;
  #timer = null;
  #views = new Map();

  #element(id) { return document.getElementById(id); }

  #text(node, value) {
    const text = String(value);
    if (node.textContent !== text) node.textContent = text;
  }

  #controls() {
    const disabled = this.#blocked || !this.#active || !this.#ready;
    for (const id of ["adaptation-toggle", "adaptation-reset", "adaptation-confirm"]) {
      const element = this.#element(id);
      element.disabled = disabled;
    }
  }

  #render(snapshot) {
    this.#snapshot = snapshot;
    const toggle = this.#element("adaptation-toggle");
    toggle.setAttribute("aria-pressed", snapshot.enabled ? "true" : "false");
    this.#text(toggle, snapshot.enabled ? "Выключить адаптацию всей сети" : "Включить адаптацию всей сети");
    const status = this.#element("adaptation-status");
    const mode = snapshot.enabled ? "Включена для всей сети. Покупатели выбирают товары по сохранённым весам." : "Параметры сохранены; обучение приостановлено; по 10 запросов на товар.";
    this.#text(status, mode);
    const container = this.#element("adaptation-items");
    const wanted = new Set();
    for (const item of snapshot.items) {
      wanted.add(item.productId);
      let view = this.#views.get(item.productId);
      if (!view) {
        const card = AdaptationUi.Make("article", "demand-card", "");
        const title = AdaptationUi.Make("h3", "", item.productName);
        const values = AdaptationUi.Make("p", "demand-values", "");
        const next = AdaptationUi.Make("p", "", "");
        const learning = AdaptationUi.Make("p", "help", "");
        const latest = AdaptationUi.Make("p", "help", "");
        card.append(title, values, next, learning, latest);
        container.append(card);
        view = { card, title, values, next, learning, latest };
        this.#views.set(item.productId, view);
      }
      const parameters = item.parameters;
      const average = AdaptationUi.Format(parameters.average);
      const coefficient = AdaptationUi.Format(parameters.coefficient);
      const probability = AdaptationUi.Format(item.next.probability * 100);
      const expected = AdaptationUi.Format(item.next.expectedRequests);
      this.#text(view.title, `Точка № ${item.pointId} · ${item.productName}`);
      this.#text(view.values, `Среднее: ${average} ед./день · коэффициент: ${coefficient} · подходящих дней: ${parameters.suitableDays}`);
      const forecast = snapshot.enabled ? `Следующий день: вероятность запроса ${probability}%, ожидается ${expected} запросов. Фактическое количество случайно.` : "Следующий день: ровно 10 запросов. Сохранённый коэффициент пока не применяется.";
      this.#text(view.next, forecast);
      const days = BigInt(parameters.suitableDays);
      const remaining = days < 3n ? 3n - days : 0n;
      const progress = remaining > 0n ? `До применения обученного коэффициента: ещё ${remaining} подходящих дней.` : "Обученный коэффициент применяется только при включённой адаптации.";
      this.#text(view.learning, progress);
      const latest = item.latest;
      const explanation = latest === null ? "Завершённых дней с данными адаптации пока нет." : `Последний результат, день ${latest.day}: ${latest.reason}. Продажи: вручную ${latest.manualSales}, покупателям ${latest.simulatedSales}. Подробности — в «Итоге дня». Исторические результаты сохраняются после сброса.`;
      this.#text(view.latest, explanation);
    }
    for (const [id, view] of this.#views) {
      const keep = wanted.has(id);
      if (!keep) {
        view.card.remove();
        this.#views.delete(id);
      }
    }
  }

  async refresh() {
    if (!this.#active || this.#state === null) return;
    if (this.#timer !== null) clearTimeout(this.#timer);
    const run = ++this.#run;
    const pointId = this.#state.pointId;
    try {
      const snapshot = await this.#api.query("/api/adaptation", { pointId });
      if (!this.#active || run !== this.#run) return;
      this.#ready = true;
      this.#render(snapshot);
      const error = this.#element("adaptation-error");
      this.#text(error, "");
    } catch (error) {
      if (!this.#active || run !== this.#run) return;
      this.#ready = false;
      const target = this.#element("adaptation-error");
      this.#text(target, `Данные адаптации не подтверждены. ${error.message}`);
    } finally {
      if (this.#active && run === this.#run) {
        this.#controls();
        const poll = () => this.refresh();
        this.#timer = setTimeout(poll, 2000);
      }
    }
  }

  constructor(api, submit) {
    this.#api = api;
    this.#submit = submit;
  }

  static Make(tag, className, text) {
    const node = document.createElement(tag);
    node.className = className;
    node.textContent = text;
    return node;
  }

  static Format(value) {
    return value.toLocaleString("ru-RU", { maximumFractionDigits: 6 });
  }

  static RenderDay(container, days, showSales, showOperation) {
    const title = AdaptationUi.Make("h3", "", "Как данные изменили спрос");
    container.append(title);
    if (days.length === 0) {
      const empty = AdaptationUi.Make("p", "help", "Данные адаптации не собирались. Старые дни не пересчитываются.");
      container.append(empty);
      return;
    }
    const grid = AdaptationUi.Make("div", "demand-grid", "");
    for (const day of days) {
      const card = AdaptationUi.Make("article", "demand-card", "");
      const heading = AdaptationUi.Make("h4", "", `Точка № ${day.pointId} · ${day.productName} · день ${day.day}`);
      const sales = AdaptationUi.Make("p", "", `Продано ${day.sales} ед.: вручную ${day.manualSales}, покупателям ${day.simulatedSales}. Запас после автозакупок: ${day.startingStock} ед.`);
      const reasonText = day.suitable ? `${day.reason}.` : `${day.reason}. День исключён; среднее, коэффициент и счётчик сохранены.`;
      const reason = AdaptationUi.Make("p", day.suitable ? "success-text" : "danger-text", reasonText);
      const averageBefore = AdaptationUi.Format(day.before.average);
      const averageAfter = AdaptationUi.Format(day.after.average);
      const coefficientBefore = AdaptationUi.Format(day.before.coefficient);
      const coefficientAfter = AdaptationUi.Format(day.after.coefficient);
      const formula = day.suitable ? `0,8 × ${averageBefore} + 0,2 × ${day.sales} = ${averageAfter}.` : `Среднее: ${averageBefore} → ${averageAfter}.`;
      const changes = AdaptationUi.Make("p", "", `${formula} Подходящих дней: ${day.before.suitableDays} → ${day.after.suitableDays}. Коэффициент: ${coefficientBefore} → ${coefficientAfter}.`);
      const weight = AdaptationUi.Format(day.applied.weight);
      const probability = AdaptationUi.Format(day.applied.probability * 100);
      const expected = AdaptationUi.Format(day.applied.expectedRequests);
      const behavior = day.enabled ? `Применённый вес: ${weight}; вероятность ${probability}%; ожидалось ${expected} запросов, фактически ${day.requests}.` : `Адаптация была выключена: 10 запросов на товар; фактически ${day.requests}.`;
      const applied = AdaptationUi.Make("p", "", behavior);
      const afterDays = BigInt(day.after.suitableDays);
      let future = "Новые параметры применяются только к последующим дням при включённой адаптации. Проведённые операции сохраняются.";
      if (day.suitable && afterDays < 3n) future = "Пока накапливается статистика: коэффициент остаётся 1 до третьего подходящего дня.";
      const note = AdaptationUi.Make("p", "help", future);
      const algorithm = AdaptationUi.Make("small", "help", `Алгоритм покупателей: ${day.algorithm}`);
      const button = AdaptationUi.Make("button", "button secondary", "Показать продажи");
      button.type = "button";
      const openSales = () => showSales(day.day, day.pointId, day.productId);
      button.addEventListener("click", openSales);
      card.append(heading, sales, reason, changes, applied, note, algorithm, button);
      if (day.exhaustedOperationId !== "0") {
        const exhausted = AdaptationUi.Make("button", "button quiet", `Продажа, исчерпавшая запас · № ${day.exhaustedOperationId}`);
        exhausted.type = "button";
        const openOperation = () => showOperation(day.exhaustedOperationId);
        exhausted.addEventListener("click", openOperation);
        card.append(exhausted);
      }
      grid.append(card);
    }
    container.append(grid);
  }

  updateState(state) {
    const changed = this.#state === null || this.#state.pointId !== state.pointId;
    this.#state = state;
    this.#ready = false;
    if (changed) {
      this.#ready = false;
      this.#snapshot = null;
      this.#views.clear();
      const container = this.#element("adaptation-items");
      container.replaceChildren();
    }
    this.#controls();
    this.refresh();
  }

  setBlocked(blocked) {
    this.#blocked = blocked;
    this.#controls();
  }

  close() {
    this.#active = false;
    ++this.#run;
    if (this.#timer !== null) clearTimeout(this.#timer);
    const dialog = this.#element("adaptation-dialog");
    if (dialog.open) dialog.close();
    this.#controls();
  }

  start() {
    const toggle = this.#element("adaptation-toggle");
    const toggleAction = () => {
      if (this.#blocked || !this.#ready || this.#snapshot === null) return;
      const enabled = !this.#snapshot.enabled;
      this.#submit("/api/adaptation", { enabled });
    };
    toggle.addEventListener("click", toggleAction);
    const dialog = this.#element("adaptation-dialog");
    const reset = this.#element("adaptation-reset");
    const resetAction = () => {
      if (this.#blocked || !this.#ready) return;
      dialog.showModal();
    };
    reset.addEventListener("click", resetAction);
    const cancel = this.#element("adaptation-cancel");
    const cancelAction = () => dialog.close();
    cancel.addEventListener("click", cancelAction);
    const confirm = this.#element("adaptation-confirm");
    const confirmAction = () => {
      if (this.#blocked || !this.#ready) return;
      dialog.close();
      this.#submit("/api/adaptation/reset", {});
    };
    confirm.addEventListener("click", confirmAction);
  }
}
