import { MoneyFormatter } from "/assets/money.js";
import { OperationView } from "/assets/operation_view.js";

export class AccountingUi {
  #api;
  #submit;
  #resync;
  #reconcileWanted = false;
  #state = null;
  #active = true;
  #blocked = true;
  #queries = { products: {}, journal: {} };
  #pages = { products: 1, journal: 1 };
  #pageCounts = { products: 0, journal: 0 };
  #runs = { products: 0, journal: 0, report: 0, detail: 0, reconciliation: 0 };
  #names = { opening: "Начальный капитал", supply: "Поставка", sale: "Продажа", unfulfilled: "Нет товара", withdrawal: "Изъятие", price_change: "Изменение цены", rent_accrued: "Начисление аренды", debt_payment: "Оплата долга", day_closed: "Аренда и завершение дня" };

  #element(id) { return document.getElementById(id); }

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

  #decimal(value) {
    const amount = BigInt(value);
    const whole = amount / 100n;
    const fraction = amount % 100n;
    const text = String(fraction);
    const padded = text.padStart(2, "0");
    return `${whole},${padded}`;
  }

  #values(formId) {
    const form = this.#element(formId);
    const data = new FormData(form);
    const entries = data.entries();
    return Object.fromEntries(entries);
  }

  #apply(kind) {
    const formId = kind === "products" ? "products-filter" : "journal-filter";
    this.#queries[kind] = this.#values(formId);
    this.#pages[kind] = 1;
    this.#loadTable(kind);
  }

  async #loadTable(kind) {
    if (!this.#active || this.#state === null) return;
    const run = ++this.#runs[kind];
    const expected = this.#state.revision;
    const query = { ...this.#queries[kind], page: this.#pages[kind], expectedRevision: expected };
    const path = kind === "products" ? "/api/products" : "/api/journal";
    this.#clearTable(kind);
    this.#text(`${kind}-status`, "Загружаем страницу…");
    try {
      const page = await this.#api.query(path, query);
      if (!this.#active || run !== this.#runs[kind]) return;
      if (page.revision !== expected || this.#state.revision !== expected) { this.#stale(kind); return; }
      this.#pages[kind] = page.page;
      this.#pageCounts[kind] = page.pages;
      if (kind === "products") this.#renderProducts(page.items);
      else this.#renderJournal(page.items);
      this.#text(`${kind}-status`, `Найдено: ${page.total}.`);
      const count = page.pages === 0 ? "Нет записей" : `Страница ${page.page} из ${page.pages}`;
      this.#text(`${kind}-page`, count);
      const previous = this.#element(`${kind}-prev`);
      const next = this.#element(`${kind}-next`);
      previous.disabled = page.page <= 1;
      next.disabled = page.page >= page.pages;
    } catch (error) {
      if (this.#active && run === this.#runs[kind]) this.#readError(kind, error);
    }
  }

  #renderProducts(products) {
    const table = this.#element("products-table");
    table.replaceChildren();
    for (const product of products) {
      const row = this.#make("tr", "", "");
      const name = this.#make("td", "", product.name);
      const code = this.#make("span", "operation-sub", product.id);
      name.append(code);
      const stock = this.#make("td", "", `${product.stock} ед.`);
      const purchaseText = MoneyFormatter.Amount(product.purchasePrice);
      const purchase = this.#make("td", "", purchaseText);
      const retailText = MoneyFormatter.Amount(product.retailPrice);
      const retail = this.#make("td", "", retailText);
      const editor = this.#make("td", "", "");
      const form = this.#make("form", "price-editor", "");
      const input = this.#make("input", "price-input", "");
      input.type = "text";
      input.inputMode = "decimal";
      input.required = true;
      input.dataset.mutation = "";
      input.value = this.#decimal(product.retailPrice);
      input.setAttribute("aria-label", `Новая цена: ${product.name}, ₽`);
      input.disabled = this.#blocked;
      const button = this.#make("button", "button secondary", "Сохранить");
      button.type = "submit";
      button.dataset.mutation = "";
      button.disabled = this.#blocked;
      form.append(input, button);
      form.addEventListener("submit", event => {
        event.preventDefault();
        if (this.#blocked || !this.#active) return;
        try {
          const retailPrice = AccountingUi.ParseAmount(input.value);
          this.#submit("/api/price", { productId: product.id, retailPrice });
        } catch (error) { this.#text("products-status", error.message); }
      });
      editor.append(form);
      row.append(name, stock, purchase, retail, editor);
      table.append(row);
    }
    if (products.length === 0) this.#empty(table, 5);
  }

  #empty(table, columns) {
    const row = this.#make("tr", "", "");
    const cell = this.#make("td", "", "По выбранным условиям записей нет.");
    cell.colSpan = columns;
    row.append(cell);
    table.append(row);
  }

  #renderJournal(operations) {
    const table = this.#element("journal-table");
    table.replaceChildren();
    for (const operation of operations) {
      const row = this.#make("tr", "", "");
      const number = this.#make("td", "", `№ ${operation.id} · день ${operation.day}`);
      const type = this.#make("td", "", this.#names[operation.type]);
      const source = operation.source === "system" ? "Система" : "Вручную";
      const sourceNode = this.#make("span", "operation-sub", source);
      type.append(sourceNode);
      const product = this.#make("td", "", operation.productName || "—");
      const description = OperationView.Details(operation);
      if (description) {
        const detail = this.#make("span", "operation-sub", description);
        product.append(detail);
      }
      if (operation.reason && operation.quantity > 0) {
        const reason = this.#make("span", "operation-reason", operation.reason);
        product.append(reason);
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
      button.addEventListener("click", () => this.#detail(operation.id));
      action.append(button);
      row.append(number, type, product, ...movements, cash, action);
      table.append(row);
    }
    if (operations.length === 0) this.#empty(table, 7);
  }

  #detailValue(list, label, value) {
    const name = this.#make("dt", "", label);
    const text = this.#make("dd", "", value);
    list.append(name, text);
  }

  async #detail(id) {
    if (!this.#active) return;
    const run = ++this.#runs.detail;
    const dialog = this.#element("operation-dialog");
    this.#text("operation-detail", "Загружаем операцию…");
    if (!dialog.open) dialog.showModal();
    try {
      const operation = await this.#api.query(`/api/journal/${id}`, {});
      if (!this.#active || run !== this.#runs.detail) return;
      this.#text("operation-title", `№ ${operation.id} · ${this.#names[operation.type]}`);
      const container = this.#element("operation-detail");
      container.replaceChildren();
      const list = this.#make("dl", "detail-values", "");
      this.#detailValue(list, "Игровой день", operation.day);
      this.#detailValue(list, "Точка", `Ларёк № ${operation.pointId}`);
      const source = operation.source === "system" ? "Система" : "Вручную";
      this.#detailValue(list, "Источник", source);
      this.#detailValue(list, "Команда", operation.commandId || "Запись Шага 1 / открытие игры");
      this.#detailValue(list, "Товар", operation.productName || "Без товарных строк");
      if (operation.quantity > 0) {
        this.#detailValue(list, "Количество", operation.quantity);
        const price = MoneyFormatter.Amount(operation.price);
        this.#detailValue(list, "Историческая цена", price);
        this.#detailValue(list, "Остаток", `${operation.stockBefore} → ${operation.stockAfter}`);
      }
      if (operation.type === "price_change") {
        const before = MoneyFormatter.Amount(operation.priceBefore);
        const after = MoneyFormatter.Amount(operation.priceAfter);
        this.#detailValue(list, "Розничная цена", `${before} → ${after}`);
      }
      const totalLabel = OperationView.TotalLabel(operation.type);
      if (totalLabel) {
        const total = MoneyFormatter.Amount(operation.total);
        this.#detailValue(list, totalLabel, total);
      }
      for (const [field, label] of [["cash", "Касса"], ["wallet", "Кошелёк"]]) {
        const before = MoneyFormatter.Amount(operation[`${field}Before`]);
        const after = MoneyFormatter.Amount(operation[`${field}After`]);
        const movement = MoneyFormatter.Change(operation[`${field}Delta`]);
        this.#detailValue(list, label, `${before} → ${after}; изменение ${movement}`);
      }
      if (operation.reason) this.#detailValue(list, "Причина", operation.reason);
      if (operation.type === "day_closed") {
        this.#detailValue(list, "Переход дня", `${operation.day} → ${operation.nextDay}`);
      }
      container.append(list);
      const sources = this.#make("p", "table-note", "Исходные записи журнала: ");
      for (const sourceId of operation.operationIds) {
        const link = this.#make("a", "", `№ ${sourceId} `);
        link.href = `/api/operations/${sourceId}`;
        link.target = "_blank";
        link.rel = "noopener";
        sources.append(link);
      }
      container.append(sources);
    } catch (error) {
      if (this.#active && run === this.#runs.detail) this.#text("operation-detail", error.message);
    }
  }

  #reportValue(container, label, value, movement) {
    const line = this.#make("p", "", label);
    const formatted = movement ? MoneyFormatter.Change(value) : MoneyFormatter.Amount(value);
    const amount = this.#make("strong", "", formatted);
    line.append(amount);
    container.append(line);
  }

  async #loadReport() {
    if (!this.#active || this.#state === null) return;
    const run = ++this.#runs.report;
    const query = this.#values("report-filter");
    const expected = this.#state.revision;
    query.expectedRevision = expected;
    this.#text("report-result", "Рассчитываем отчёт по журналу…");
    try {
      const report = await this.#api.query("/api/report", query);
      if (!this.#active || run !== this.#runs.report) return;
      if (report.revision !== expected || this.#state.revision !== expected) { this.#stale("report"); return; }
      const container = this.#element("report-result");
      container.replaceChildren();
      const status = report.incomplete ? "Текущий день ещё не завершён; аренда за него пока не списана." : "Все дни выбранного периода завершены.";
      const heading = this.#make("p", "", `Дни ${report.fromDay}–${report.toDay}. ${status}`);
      const values = this.#make("div", "report-values", "");
      for (const [field, label] of [["revenue", "Выручка"], ["purchases", "Закупки"], ["rent", "Аренда"], ["expansion", "Расширение"], ["result", "Денежный результат"], ["withdrawals", "Изъятия (отдельно)"], ["walletChange", "Изменение кошелька"]]) {
        const movement = field === "result" || field === "walletChange";
        this.#reportValue(values, label, report[field], movement);
      }
      container.append(heading, values);
      const balances = this.#make("dl", "detail-values", "");
      for (const [field, label] of [["cash", "Касса"], ["wallet", "Кошелёк"]]) {
        const before = MoneyFormatter.Amount(report.beginning[field]);
        const after = MoneyFormatter.Amount(report.ending[field]);
        this.#detailValue(balances, `${label}: начало → конец`, `${before} → ${after}`);
      }
      container.append(balances);
      const scroll = this.#make("div", "table-scroll", "");
      scroll.tabIndex = 0;
      const table = this.#make("table", "", "");
      const head = this.#make("tr", "", "");
      for (const text of ["Товар", "На начало, ед.", "На конец, ед."]) {
        const cell = this.#make("th", "", text);
        head.append(cell);
      }
      const thead = this.#make("thead", "", "");
      thead.append(head);
      const body = this.#make("tbody", "", "");
      for (const product of report.ending.products) {
        let beginning = 0;
        for (const before of report.beginning.products) {
          if (before.id === product.id) beginning = before.stock;
        }
        const row = this.#make("tr", "", "");
        for (const text of [product.name, beginning, product.stock]) {
          const cell = this.#make("td", "", text);
          row.append(cell);
        }
        body.append(row);
      }
      table.append(thead, body);
      scroll.append(table);
      container.append(scroll);
    } catch (error) {
      if (this.#active && run === this.#runs.report) this.#readError("report", error);
    }
  }

  async #reconcile() {
    if (!this.#active || this.#state === null) return;
    this.#reconcileWanted = true;
    const expected = this.#state.revision;
    const run = ++this.#runs.reconciliation;
    const button = this.#element("reconcile");
    button.disabled = true;
    this.#text("reconcile-result", "Восстанавливаем состояние по всей истории…");
    try {
      const result = await this.#api.query("/api/reconciliation", { expectedRevision: expected });
      if (!this.#active || run !== this.#runs.reconciliation) return;
      if (result.revision !== expected || this.#state.revision !== expected) { this.#stale("reconciliation"); return; }
      this.#reconcileWanted = false;
      const container = this.#element("reconcile-result");
      container.replaceChildren();
      const message = !result.complete ? `Восстановление остановлено. Итоговые остатки не проверены. Обработано операций: ${result.operations}.` : result.matched ? `Сверка успешна. Проверено операций: ${result.operations}.` : `Найдены расхождения. Проверено операций: ${result.operations}. Данные не изменены.`;
      const heading = this.#make("p", result.matched ? "success-text" : "danger-text", message);
      container.append(heading);
      const labels = { cash: "Касса", wallet: "Кошелёк", debt: "Долг", stock: "Остаток", revenue: "Выручка", retail_price: "Розничная цена", purchase_price: "Закупочная цена", cash_before: "Касса до", cash_after: "Касса после", debt_before: "Долг до", debt_after: "Долг после", wallet_before: "Кошелёк до", wallet_after: "Кошелёк после", stock_before: "Остаток до", stock_after: "Остаток после", day: "Игровой день", completed_days: "Завершённые дни", historical_price: "Историческая цена", price_before: "Цена до изменения", payment: "Сумма оплаты", rent_amount: "Начисленная аренда", total: "Сумма операции", opening_capital: "Начальный капитал", revision: "Число изменений состояния", order: "Порядок операций", point: "Номер точки", missing_opening: "Наличие начального капитала", duplicate_opening: "Повтор начального капитала", opening: "Открытие игры", closing_order: "Порядок закрытия дня", closing_command: "Связь записей закрытия дня", product: "Наличие товара", trade_arithmetic: "Арифметика товарной операции", unfulfilled_stock: "Причина отказа покупателю", price_floor: "Цена не ниже закупочной", duplicate_rent: "Повтор начисления аренды", payment_order: "Порядок оплаты долга", missing_rent: "Начисление аренды при закрытии дня", missing_payment: "Неоплаченная доступная часть долга", nonnegative_balances: "Допустимые балансы", stock_bounds: "Допустимый остаток товара", capacity: "Вместимость склада", unfinished_day: "Незавершённая цепочка закрытия дня" };
      const moneyFields = ["cash", "wallet", "debt", "revenue", "retail_price", "purchase_price", "cash_before", "cash_after", "debt_before", "debt_after", "wallet_before", "wallet_after", "historical_price", "price_before", "payment", "rent_amount", "total", "opening_capital", "missing_payment"];
      for (const difference of result.discrepancies) {
        const monetary = moneyFields.includes(difference.indicator);
        const expected = monetary ? MoneyFormatter.Amount(difference.expected) : difference.expected;
        const actual = monetary ? MoneyFormatter.Amount(difference.actual) : difference.actual;
        const label = labels[difference.indicator] || "Проверка операции";
        const description = difference.message || "Обнаружено расхождение.";
        const values = difference.hasValues ? ` Ожидается ${expected}, фактически ${actual}.` : "";
        const line = this.#make("p", "danger-text", `${label}: ${description} Точка ${difference.pointId}${difference.productId ? `, товар ${difference.productId}` : ""}${difference.operationId !== "0" ? `, операция № ${difference.operationId}` : ""}.${values}`);
        container.append(line);
      }
    } catch (error) {
      if (this.#active && run === this.#runs.reconciliation) {
        if (error.code !== "state_changed") this.#reconcileWanted = false;
        this.#readError("reconciliation", error);
      }
    } finally {
      if (this.#active && run === this.#runs.reconciliation) button.disabled = false;
    }
  }

  #clearTable(kind) {
    const table = this.#element(`${kind === "products" ? "products" : "journal"}-table`);
    table.replaceChildren();
    for (const suffix of ["prev", "next"]) {
      const button = this.#element(`${kind}-${suffix}`);
      button.disabled = true;
    }
  }

  #stale(kind) {
    if (kind === "products" || kind === "journal") this.#clearTable(kind);
    const refreshing = this.#resync();
    const message = refreshing ? "Данные изменились в другой вкладке. Обновляем состояние…" : "Данные устарели. Нажмите «Обновить состояние».";
    const target = kind === "reconciliation" ? "reconcile-result" : kind === "report" ? "report-result" : `${kind}-status`;
    this.#text(target, message);
  }

  #readError(kind, error) {
    if (error.code === "state_changed") { this.#stale(kind); return; }
    const target = kind === "reconciliation" ? "reconcile-result" : kind === "report" ? "report-result" : `${kind}-status`;
    this.#text(target, error.message);
  }

  constructor(api, submit, resync) {
    this.#api = api;
    this.#submit = submit;
    this.#resync = resync;
  }

  static ParseAmount(value) {
    const text = value.trim();
    const match = /^(\d{1,17})(?:[.,](\d{1,2}))?$/.exec(text);
    if (match === null) throw new Error("Введите сумму в рублях, не более двух знаков после запятой.");
    const whole = BigInt(match[1]);
    const fractionText = match[2] || "";
    const padded = fractionText.padEnd(2, "0");
    const fraction = BigInt(padded);
    const amount = whole * 100n + fraction;
    if (amount <= 0n || amount > 9223372036854775807n) throw new Error("Сумма должна быть положительной и находиться в допустимом диапазоне.");
    return String(amount);
  }

  showJournal(id) { this.#detail(id); }

  setBlocked(blocked) {
    this.#blocked = blocked;
    const controls = document.querySelectorAll("[data-mutation]");
    for (const control of controls) control.disabled = blocked;
  }

  setActive(active) {
    if (active === this.#active) return;
    this.#active = active;
    if (!active) {
      for (const key of ["products", "journal", "report", "detail", "reconciliation"]) ++this.#runs[key];
      const dialog = this.#element("operation-dialog");
      if (dialog.open) dialog.close();
    }
  }

  beginRefresh() {
    for (const kind of ["products", "journal"]) {
      ++this.#runs[kind];
      this.#clearTable(kind);
      this.#text(`${kind}-status`, "Обновляем состояние…");
    }
    ++this.#runs.report;
    ++this.#runs.reconciliation;
    this.#text("report-result", "Обновляем состояние…");
    this.#text("reconcile-result", "Обновляем состояние. Предыдущая сверка не применяется.");
    const button = this.#element("reconcile");
    button.disabled = false;
  }

  updateState(state) {
    if (!this.#active) return;
    const previousDay = this.#state === null ? null : this.#state.day;
    this.#state = state;
    const wallet = MoneyFormatter.Amount(state.wallet);
    this.#text("wallet", wallet);
    this.#text("completed-days", `Завершённых дней: ${state.completedDays}. Следующее закрытие дня спишет 50 ₽ из кассы.`);
    const to = this.#element("report-to");
    const from = this.#element("report-from");
    if (previousDay === null) to.value = state.day;
    to.max = state.day;
    from.max = state.day;
    {
      ++this.#runs.reconciliation;
      const button = this.#element("reconcile");
      button.disabled = false;
      this.#text("reconcile-result", "Состояние обновлено. Нажмите «Сверить» для проверки текущего состояния.");
    }
    this.#loadTable("products");
    this.#loadTable("journal");
    this.#loadReport();
    if (this.#reconcileWanted) this.#reconcile();
  }

  start() {
    for (const kind of ["products", "journal"]) {
      const formId = kind === "products" ? "products-filter" : "journal-filter";
      const form = this.#element(formId);
      this.#queries[kind] = this.#values(formId);
      form.addEventListener("submit", event => { event.preventDefault(); this.#apply(kind); });
      form.addEventListener("input", () => this.#apply(kind));
      for (const [suffix, delta] of [["prev", -1], ["next", 1]]) {
        const button = this.#element(`${kind}-${suffix}`);
        button.disabled = true;
        button.addEventListener("click", () => {
          const next = this.#pages[kind] + delta;
          if (next < 1 || next > this.#pageCounts[kind]) return;
          this.#pages[kind] = next;
          this.#loadTable(kind);
        });
      }
    }
    const withdraw = this.#element("withdraw-form");
    withdraw.addEventListener("submit", event => {
      event.preventDefault();
      if (this.#blocked || !this.#active) return;
      try {
        const input = this.#element("withdraw-amount");
        const amount = AccountingUi.ParseAmount(input.value);
        this.#submit("/api/withdraw", { amount });
      } catch (error) { this.#text("notice", error.message); }
    });
    const endDay = this.#element("end-day");
    endDay.addEventListener("click", () => {
      if (this.#blocked || !this.#active || this.#state === null) return;
      this.#submit("/api/end-day", { expectedDay: this.#state.day });
    });
    const report = this.#element("report-filter");
    report.addEventListener("submit", event => { event.preventDefault(); this.#loadReport(); });
    const reconcile = this.#element("reconcile");
    reconcile.addEventListener("click", () => this.#reconcile());
    const close = this.#element("operation-close");
    close.addEventListener("click", () => {
      ++this.#runs.detail;
      const dialog = this.#element("operation-dialog");
      dialog.close();
    });
  }
}
