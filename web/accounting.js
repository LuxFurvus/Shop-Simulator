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
  #simulationRunning = false;
  #viewRevisions = { products: null, journal: null, report: null, reconciliation: null };
  #syncing = false;
  #journalHead = null;
  #needsRead = { products: true, journal: true, report: true };
  #loading = { products: false, journal: false, report: false };
  #loaded = { products: false, journal: false, report: false };
  #totals = { products: 0, journal: 0 };
  #productRows = new Map();
  #journalRows = new Map();
  #drafts = new Map();
  #pointDrafts = new Map();
  #emptyRows = new Map();
  #reportView = null;
  #reconcileSignature = "";
  #queries = { products: {}, journal: {} };
  #pages = { products: 1, journal: 1 };
  #pageCounts = { products: 0, journal: 0 };
  #runs = { products: 0, journal: 0, report: 0, detail: 0, reconciliation: 0 };
  #names = { opening: "Начальный капитал", supply: "Поставка", sale: "Продажа", unfulfilled: "Нет товара", withdrawal: "Изъятие", price_change: "Изменение цены", rent_accrued: "Начисление аренды", debt_payment: "Оплата долга", day_closed: "Аренда и завершение дня", auto_supply_rejected: "Автозакупка отклонена", automation_rule_changed: "Изменение автозакупки", point_upgraded: "Улучшение магазина", expansion_expense: "Расход на открытие", point_opened: "Создание точки", transfer_out: "Исходящий перевод", transfer_in: "Входящий перевод", network_stage_changed: "Переход к сети", network_day_closed: "Общий день завершён" };

  #element(id) { return document.getElementById(id); }

  #make(tag, className, text) {
    const element = document.createElement(tag);
    element.className = className;
    element.textContent = text;
    return element;
  }

  #text(id, text) {
    const element = this.#element(id);
    this.#setText(element, text);
  }

  #decimal(value) {
    const amount = BigInt(value);
    const whole = amount / 100n;
    const fraction = amount % 100n;
    const text = String(fraction);
    const padded = text.padStart(2, "0");
    return `${whole},${padded}`;
  }

  #maximumRetailPrice(purchasePrice) {
    const purchase = BigInt(purchasePrice);
    const doubled = purchase * 2n;
    const maximum = 9223372036854775807n;
    return doubled > maximum ? maximum : doubled;
  }

  #values(formId) {
    const form = this.#element(formId);
    const data = new FormData(form);
    const entries = data.entries();
    return Object.fromEntries(entries);
  }

  #setText(node, text) {
    const value = String(text);
    if (node.textContent !== value) node.textContent = value;
  }

  #attribute(node, name, value) {
    const text = String(value);
    if (node.getAttribute(name) !== text) node.setAttribute(name, text);
  }

  #syncChildren(parent, nodes) {
    const scroll = parent.closest(".table-scroll");
    const left = scroll === null ? 0 : scroll.scrollLeft;
    const top = scroll === null ? 0 : scroll.scrollTop;
    const wanted = new Set(nodes);
    const children = Array.from(parent.children);
    for (const child of children) {
      if (!wanted.has(child)) child.remove();
    }
    const focused = document.activeElement;
    const start = focused.selectionStart;
    const end = focused.selectionEnd;
    let cursor = parent.firstElementChild;
    for (const node of nodes) {
      if (node === cursor) cursor = cursor.nextElementSibling;
      else parent.insertBefore(node, cursor);
    }
    if (focused.isConnected && document.activeElement !== focused && focused !== document.body) {
      focused.focus({ preventScroll: true });
      if (typeof start === "number") focused.setSelectionRange(start, end);
    }
    if (scroll !== null) {
      if (scroll.scrollLeft !== left) scroll.scrollLeft = left;
      if (scroll.scrollTop !== top) scroll.scrollTop = top;
    }
  }

  #panelStatus(kind, message, loading, stale) {
    const target = kind === "reconciliation" ? "reconcile-status" : `${kind}-status`;
    this.#text(target, message);
    const content = kind === "report" ? "report-result" : kind === "reconciliation" ? "reconcile-result" : `${kind}-table`;
    const panel = this.#element(content);
    this.#attribute(panel, "aria-busy", loading);
    this.#attribute(panel, "data-stale", stale);
  }

  #apply(kind) {
    const formId = kind === "products" ? "products-filter" : "journal-filter";
    this.#queries[kind] = this.#values(formId);
    this.#pages[kind] = 1;
    this.#needsRead[kind] = true;
    this.#loadTable(kind);
  }

  async #loadTable(kind) {
    if (!this.#active || this.#state === null) return;
    if (this.#syncing) { this.#needsRead[kind] = true; return; }
    const run = ++this.#runs[kind];
    const expected = this.#state.revision;
    const detached = this.#simulationRunning;
    const query = { ...this.#queries[kind], page: this.#pages[kind] };
    if (!detached) query.expectedRevision = expected;
    const path = kind === "products" ? "/api/products" : "/api/journal";
    this.#needsRead[kind] = false;
    this.#loading[kind] = true;
    this.#tableControls(kind, true);
    const message = this.#loaded[kind] ? `Найдено: ${this.#totals[kind]}. Обновляется…` : "Загружаем страницу…";
    this.#panelStatus(kind, message, true, true);
    try {
      const page = await this.#api.query(path, query);
      if (!this.#active || run !== this.#runs[kind]) return;
      if (!detached && (page.revision !== expected || this.#state.revision !== expected)) { this.#stale(kind); return; }
      this.#pages[kind] = page.page;
      this.#pageCounts[kind] = page.pages;
      this.#totals[kind] = page.total;
      if (kind === "products") this.#renderProducts(page.items);
      else this.#renderJournal(page.items);
      this.#loaded[kind] = true;
      this.#viewRevisions[kind] = page.revision;
      const snapshotRevision = BigInt(page.revision);
      const stateRevision = BigInt(this.#state.revision);
      const stale = snapshotRevision < stateRevision;
      this.#panelStatus(kind, `Найдено: ${page.total}. Снимок № ${page.revision}${stale ? " · есть более новые данные" : ""}.`, false, stale);
      const count = page.pages === 0 ? "Нет записей" : `Страница ${page.page} из ${page.pages}`;
      this.#text(`${kind}-page`, count);
    } catch (error) {
      if (this.#active && run === this.#runs[kind]) this.#readError(kind, error);
    } finally {
      if (this.#active && run === this.#runs[kind]) {
        this.#loading[kind] = false;
        this.#tableControls(kind, false);
      }
    }
  }

  #tableControls(kind, loading) {
    const previous = this.#element(`${kind}-prev`);
    const next = this.#element(`${kind}-next`);
    const previousDisabled = loading || this.#pages[kind] <= 1;
    const nextDisabled = loading || this.#pages[kind] >= this.#pageCounts[kind];
    if (previous.disabled !== previousDisabled) previous.disabled = previousDisabled;
    if (next.disabled !== nextDisabled) next.disabled = nextDisabled;
  }

  #productRow(product) {
    let view = this.#productRows.get(product.id);
    if (view) return view;
    const row = this.#make("tr", "", "");
    row.dataset.productId = product.id;
    const nameCell = this.#make("td", "", "");
    const name = this.#make("span", "", product.name);
    const code = this.#make("span", "operation-sub", product.id);
    nameCell.append(name, code);
    const stock = this.#make("td", "", "");
    const purchase = this.#make("td", "", "");
    const retail = this.#make("td", "", "");
    const editor = this.#make("td", "", "");
    const form = this.#make("form", "price-editor", "");
    const input = this.#make("input", "price-input", "");
    input.type = "text";
    input.inputMode = "decimal";
    input.required = true;
    input.dataset.mutation = "";
    input.disabled = this.#blocked;
    const button = this.#make("button", "button secondary", "Сохранить");
    button.type = "submit";
    button.dataset.mutation = "";
    button.disabled = this.#blocked;
    form.append(input, button);
    const limits = this.#make("p", "help", "");
    input.addEventListener("input", () => this.#drafts.set(product.id, input.value));
    input.addEventListener("blur", () => {
      if (!this.#drafts.has(product.id)) {
        const formatted = this.#decimal(view.currentRetail);
        if (input.value !== formatted) input.value = formatted;
      }
    });
    form.addEventListener("submit", event => {
      event.preventDefault();
      if (this.#blocked || !this.#active) return;
      try {
        const retailPrice = AccountingUi.ParseAmount(input.value);
        const amount = BigInt(retailPrice);
        const minimum = BigInt(view.purchasePrice);
        const maximum = this.#maximumRetailPrice(view.purchasePrice);
        if (amount < minimum || amount > maximum) {
          const from = MoneyFormatter.Amount(minimum);
          const to = MoneyFormatter.Amount(maximum);
          const message = `Розничная цена должна быть от ${from} до ${to}. Максимальная наценка — 100%.`;
          throw new Error(message);
        }
        this.#submit("/api/price", { productId: product.id, retailPrice });
      } catch (error) { this.#text("products-status", error.message); }
    });
    editor.append(form, limits);
    row.append(nameCell, stock, purchase, retail, editor);
    view = { row, name, stock, purchase, retail, input, button, limits, purchasePrice: product.purchasePrice, currentRetail: product.retailPrice };
    this.#productRows.set(product.id, view);
    return view;
  }

  #renderProducts(products) {
    const table = this.#element("products-table");
    const nodes = [];
    for (const product of products) {
      const view = this.#productRow(product);
      this.#setText(view.name, product.name);
      this.#setText(view.stock, `${product.stock} ед.`);
      const purchase = MoneyFormatter.Amount(product.purchasePrice);
      const retail = MoneyFormatter.Amount(product.retailPrice);
      this.#setText(view.purchase, purchase);
      this.#setText(view.retail, retail);
      view.purchasePrice = product.purchasePrice;
      view.currentRetail = product.retailPrice;
      const maximum = this.#maximumRetailPrice(product.purchasePrice);
      const maximumText = MoneyFormatter.Amount(maximum);
      const currentPrice = BigInt(product.retailPrice);
      const range = `Допустимая цена: ${purchase}–${maximumText}. Наценка до 100%.`;
      const legacy = currentPrice > maximum ? " Прежняя цена сохранена; следующая устанавливаемая цена должна быть в указанном диапазоне." : "";
      this.#setText(view.limits, range + legacy);
      this.#attribute(view.input, "title", range + legacy);
      this.#attribute(view.input, "aria-label", `Новая цена: ${product.name}, ₽`);
      const draft = this.#drafts.get(product.id);
      if (draft !== undefined) {
        if (view.input.value !== draft) view.input.value = draft;
      } else if (document.activeElement !== view.input) {
        const formatted = this.#decimal(product.retailPrice);
        if (view.input.value !== formatted) view.input.value = formatted;
      }
      nodes.push(view.row);
    }
    if (nodes.length === 0) {
      const empty = this.#empty("products", 5);
      nodes.push(empty);
    }
    this.#syncChildren(table, nodes);
  }

  #empty(kind, columns) {
    let row = this.#emptyRows.get(kind);
    if (row) return row;
    row = this.#make("tr", "", "");
    const cell = this.#make("td", "", "По выбранным условиям записей нет.");
    cell.colSpan = columns;
    row.append(cell);
    this.#emptyRows.set(kind, row);
    return row;
  }

  #journalRow(operation) {
    const row = this.#make("tr", "", "");
    row.dataset.operationId = operation.id;
    const number = this.#make("td", "", `№ ${operation.id} · день ${operation.day}`);
    const type = this.#make("td", "", this.#names[operation.type]);
    const source = OperationView.Source(operation.source);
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
    return row;
  }

  #renderJournal(operations) {
    const table = this.#element("journal-table");
    const nodes = [];
    const keys = new Set();
    for (const operation of operations) {
      keys.add(operation.id);
      let row = this.#journalRows.get(operation.id);
      if (!row) {
        row = this.#journalRow(operation);
        this.#journalRows.set(operation.id, row);
      }
      nodes.push(row);
    }
    if (nodes.length === 0) {
      const empty = this.#empty("journal", 7);
      nodes.push(empty);
    }
    this.#syncChildren(table, nodes);
    for (const key of this.#journalRows.keys()) {
      if (!keys.has(key)) this.#journalRows.delete(key);
    }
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
      this.#detailValue(list, "Точка", `Точка № ${operation.pointId}`);
      const source = OperationView.Source(operation.source);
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
      if (operation.type === "automation_rule_changed") {
        const before = OperationView.Rule(operation.ruleBefore);
        const after = OperationView.Rule(operation.ruleAfter);
        this.#detailValue(list, "Правило до изменения", before);
        this.#detailValue(list, "Правило после изменения", after);
      }
      if (operation.type === "auto_supply_rejected") {
        const requested = MoneyFormatter.Amount(operation.requestedTotal);
        this.#detailValue(list, "Запрошенная стоимость", requested);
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
      if (operation.type === "day_closed" && operation.modelVersion >= 5) {
        this.#detailValue(list, "Завершение дня", `День ${operation.day} завершён для точки № ${operation.pointId}`);
      } else if (operation.type === "day_closed" || operation.type === "network_day_closed") {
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

  #ensureReport() {
    if (this.#reportView !== null) return this.#reportView;
    const container = this.#element("report-result");
    const heading = this.#make("p", "", "");
    const values = this.#make("div", "report-values", "");
    const amounts = new Map();
    for (const [field, label] of [["revenue", "Выручка"], ["purchases", "Закупки"], ["rent", "Аренда"], ["expansion", "Расширение"], ["result", "Денежный результат"], ["withdrawals", "Изъятия (отдельно)"], ["walletChange", "Изменение общего кошелька"], ["incomingTransfers", "Входящие переводы"], ["outgoingTransfers", "Исходящие переводы"]]) {
      const line = this.#make("p", "", label);
      const amount = this.#make("strong", "", "");
      line.append(amount);
      values.append(line);
      amounts.set(field, amount);
    }
    const balances = this.#make("dl", "detail-values", "");
    const balanceValues = new Map();
    for (const [field, label] of [["cash", "Касса"], ["wallet", "Кошелёк"]]) {
      const term = this.#make("dt", "", `${label}: начало → конец`);
      const value = this.#make("dd", "", "");
      balances.append(term, value);
      balanceValues.set(field, value);
    }
    const scroll = this.#make("div", "table-scroll", "");
    scroll.tabIndex = 0;
    const table = this.#make("table", "", "");
    const head = this.#make("tr", "", "");
    for (const label of ["Товар", "На начало, ед.", "На конец, ед."]) {
      const cell = this.#make("th", "", label);
      head.append(cell);
    }
    const thead = this.#make("thead", "", "");
    thead.append(head);
    const body = this.#make("tbody", "", "");
    table.append(thead, body);
    scroll.append(table);
    container.append(heading, values, balances, scroll);
    this.#reportView = { heading, amounts, balanceValues, body, rows: new Map() };
    return this.#reportView;
  }

  #renderReport(report) {
    const view = this.#ensureReport();
    const status = report.incomplete ? "Текущий день ещё не завершён; аренда за него пока не списана." : "Все дни выбранного периода завершены.";
    this.#setText(view.heading, `Дни ${report.fromDay}–${report.toDay}. ${status}`);
    for (const [field, node] of view.amounts) {
      const movement = field === "result" || field === "walletChange";
      const amount = movement ? MoneyFormatter.Change(report[field]) : MoneyFormatter.Amount(report[field]);
      this.#setText(node, amount);
    }
    for (const [field, node] of view.balanceValues) {
      const before = MoneyFormatter.Amount(report.beginning[field]);
      const after = MoneyFormatter.Amount(report.ending[field]);
      this.#setText(node, `${before} → ${after}`);
    }
    const stocks = new Map();
    for (const product of report.beginning.products) stocks.set(product.id, product.stock);
    const nodes = [];
    const keys = new Set();
    for (const product of report.ending.products) {
      keys.add(product.id);
      let item = view.rows.get(product.id);
      if (!item) {
        const row = this.#make("tr", "", "");
        row.dataset.productId = product.id;
        const name = this.#make("td", "", "");
        const before = this.#make("td", "", "");
        const after = this.#make("td", "", "");
        row.append(name, before, after);
        item = { row, name, before, after };
        view.rows.set(product.id, item);
      }
      const beginning = stocks.get(product.id) || 0;
      this.#setText(item.name, product.name);
      this.#setText(item.before, beginning);
      this.#setText(item.after, product.stock);
      nodes.push(item.row);
    }
    this.#syncChildren(view.body, nodes);
    for (const key of view.rows.keys()) {
      if (!keys.has(key)) view.rows.delete(key);
    }
  }

  async #loadReport() {
    if (!this.#active || this.#state === null) return;
    if (this.#syncing) { this.#needsRead.report = true; return; }
    const run = ++this.#runs.report;
    const query = this.#values("report-filter");
    const expected = this.#state.revision;
    const detached = this.#simulationRunning;
    if (!detached) query.expectedRevision = expected;
    this.#needsRead.report = false;
    this.#loading.report = true;
    const message = this.#loaded.report ? "Обновляется… Показан предыдущий отчёт." : "Рассчитываем отчёт по журналу…";
    this.#panelStatus("report", message, true, true);
    try {
      const report = await this.#api.query("/api/report", query);
      if (!this.#active || run !== this.#runs.report) return;
      if (!detached && (report.revision !== expected || this.#state.revision !== expected)) { this.#stale("report"); return; }
      this.#renderReport(report);
      this.#loaded.report = true;
      this.#viewRevisions.report = report.revision;
      const snapshotRevision = BigInt(report.revision);
      const stateRevision = BigInt(this.#state.revision);
      const stale = snapshotRevision < stateRevision;
      this.#panelStatus("report", `Отчёт по снимку № ${report.revision}${stale ? " · есть более новые данные" : ""}.`, false, stale);
    } catch (error) {
      if (this.#active && run === this.#runs.report) this.#readError("report", error);
    } finally {
      if (this.#active && run === this.#runs.report) this.#loading.report = false;
    }
  }

  async #reconcile() {
    if (!this.#active || this.#state === null) return;
    this.#reconcileWanted = true;
    if (this.#syncing) return;
    const expected = this.#state.revision;
    const run = ++this.#runs.reconciliation;
    const detached = this.#simulationRunning;
    const scope = this.#element("reconcile-point");
    const query = detached ? {} : { expectedRevision: expected };
    query.pointId = scope.value;
    const button = this.#element("reconcile");
    button.disabled = true;
    this.#panelStatus("reconciliation", "Восстанавливаем состояние по всей истории…", true, true);
    try {
      const result = await this.#api.query("/api/reconciliation", query);
      if (!this.#active || run !== this.#runs.reconciliation) return;
      if (!detached && (result.revision !== expected || this.#state.revision !== expected)) { this.#stale("reconciliation"); return; }
      this.#reconcileWanted = false;
      this.#viewRevisions.reconciliation = result.revision;
      const snapshotRevision = BigInt(result.revision);
      const stateRevision = BigInt(this.#state.revision);
      const stale = snapshotRevision < stateRevision;
      this.#panelStatus("reconciliation", `Сверка завершена для снимка № ${result.revision}${stale ? " · есть более новые данные" : ""}.`, false, stale);
      const signature = JSON.stringify(result);
      if (signature === this.#reconcileSignature) return;
      this.#reconcileSignature = signature;
      const container = this.#element("reconcile-result");
      container.replaceChildren();
      const message = !result.complete ? `Восстановление остановлено. Итоговые остатки не проверены. Обработано операций: ${result.operations}.` : result.matched ? `Сверка успешна. Проверено операций: ${result.operations}.` : `Найдены расхождения. Проверено операций: ${result.operations}. Данные не изменены.`;
      const heading = this.#make("p", result.matched ? "success-text" : "danger-text", message);
      container.append(heading);
      const labels = { rule_count: "Количество правил", rule_enabled: "Включение правила", rule_threshold: "Порог автозакупки", rule_target: "Цель автозакупки", cash: "Касса", wallet: "Кошелёк", debt: "Долг", stock: "Остаток", revenue: "Выручка", retail_price: "Розничная цена", purchase_price: "Закупочная цена", cash_before: "Касса до", cash_after: "Касса после", debt_before: "Долг до", debt_after: "Долг после", wallet_before: "Кошелёк до", wallet_after: "Кошелёк после", stock_before: "Остаток до", stock_after: "Остаток после", day: "Игровой день", completed_days: "Завершённые дни", historical_price: "Историческая цена", price_before: "Цена до изменения", payment: "Сумма оплаты", rent_amount: "Начисленная аренда", total: "Сумма операции", opening_capital: "Начальный капитал", revision: "Число изменений состояния", order: "Порядок операций", point: "Номер точки", missing_opening: "Наличие начального капитала", duplicate_opening: "Повтор начального капитала", opening: "Открытие игры", closing_order: "Порядок закрытия дня", closing_command: "Связь записей закрытия дня", product: "Наличие товара", trade_arithmetic: "Арифметика товарной операции", unfulfilled_stock: "Причина отказа покупателю", price_floor: "Цена не ниже закупочной", duplicate_rent: "Повтор начисления аренды", payment_order: "Порядок оплаты долга", missing_rent: "Начисление аренды при закрытии дня", missing_payment: "Неоплаченная доступная часть долга", nonnegative_balances: "Допустимые балансы", stock_bounds: "Допустимый остаток товара", capacity: "Вместимость склада", unfinished_day: "Незавершённая цепочка закрытия дня" };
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

  #stale(kind) {
    if (kind !== "reconciliation") this.#needsRead[kind] = true;
    if (this.#simulationRunning) {
      this.#panelStatus(kind, "Данные изменились. Повторите запрос для нового снимка.", false, true);
      return;
    }
    const refreshing = this.#resync();
    const message = refreshing ? "Данные устарели. Обновляем состояние…" : "Данные устарели. Нажмите «Обновить состояние».";
    this.#panelStatus(kind, message, false, true);
  }

  #readError(kind, error) {
    if (error.code === "state_changed") { this.#stale(kind); return; }
    if (kind !== "reconciliation") this.#needsRead[kind] = true;
    this.#panelStatus(kind, `Данные не обновлены: ${error.message}`, false, true);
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

  showSales(day, pointId, productId) {
    const form = this.#element("journal-filter");
    const values = { search: "", type: "sale", productId, fromDay: day, toDay: day, pointId, source: "", sort: "order", direction: "asc" };
    for (const [key, value] of Object.entries(values)) {
      const input = form.elements.namedItem(key);
      input.value = value;
    }
    this.#apply("journal");
    form.scrollIntoView({ block: "start", behavior: "auto" });
    const heading = this.#element("journal-title");
    heading.tabIndex = -1;
    heading.focus({ preventScroll: true });
  }

  setBlocked(blocked) {
    if (this.#blocked === blocked) return;
    this.#blocked = blocked;
    const controls = document.querySelectorAll("[data-mutation]");
    for (const control of controls) {
      if (control.disabled !== blocked) control.disabled = blocked;
    }
    for (const view of this.#productRows.values()) {
      if (view.input.disabled !== blocked) view.input.disabled = blocked;
      if (view.button.disabled !== blocked) view.button.disabled = blocked;
    }
  }

  setSimulationRunning(running) {
    const started = running && !this.#simulationRunning;
    this.#simulationRunning = running;
    if (started) {
      this.#syncing = false;
      if (this.#needsRead.products) this.#loadTable("products");
      if (this.#needsRead.journal) this.#loadTable("journal");
      if (this.#needsRead.report) this.#loadReport();
      if (this.#reconcileWanted) this.#reconcile();
    }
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
    if (this.#simulationRunning) return;
    this.#syncing = true;
    for (const kind of ["products", "journal", "report"]) {
      if (!this.#loading[kind]) continue;
      ++this.#runs[kind];
      this.#loading[kind] = false;
      this.#needsRead[kind] = true;
      this.#panelStatus(kind, "Ожидаем подтверждения состояния…", true, true);
    }
    if (this.#reconcileWanted) {
      ++this.#runs.reconciliation;
      this.#panelStatus("reconciliation", "Ожидаем подтверждения состояния…", true, true);
      const button = this.#element("reconcile");
      button.disabled = false;
    }
  }

  finishFailedRefresh() {
    this.#syncing = false;
    for (const kind of ["products", "journal", "report"]) {
      this.#needsRead[kind] = true;
      this.#panelStatus(kind, "Состояние не подтверждено. Показаны последние полученные данные.", false, true);
      if (kind !== "report") this.#tableControls(kind, false);
    }
    this.#panelStatus("reconciliation", "Актуальность предыдущей сверки не подтверждена.", false, true);
  }

  confirmPrice(productId, amount) {
    const draft = this.#drafts.get(productId);
    if (draft === undefined) return;
    try {
      const parsed = AccountingUi.ParseAmount(draft);
      if (parsed !== amount) return;
    } catch { return; }
    this.#drafts.delete(productId);
    const view = this.#productRows.get(productId);
    if (!view) return;
    for (const product of this.#state.products) {
      if (product.id !== productId) continue;
      view.currentRetail = product.retailPrice;
      const formatted = this.#decimal(product.retailPrice);
      if (view.input.value !== formatted) view.input.value = formatted;
    }
  }

  updateState(state, journalHead) {
    if (!this.#active) return;
    const previous = this.#state;
    const first = previous === null;
    const contextChanged = !first && previous.pointId !== state.pointId;
    if (contextChanged) {
      this.#pointDrafts.set(previous.pointId, this.#drafts);
      const saved = this.#pointDrafts.get(state.pointId);
      this.#drafts = saved || new Map();
      this.#productRows.clear();
      this.#journalRows.clear();
      this.#emptyRows.clear();
      this.#reportView = null;
      this.#reconcileSignature = "";
      this.#needsRead = { products: true, journal: true, report: true };
      this.#loading = { products: false, journal: false, report: false };
      this.#loaded = { products: false, journal: false, report: false };
      this.#pages = { products: 1, journal: 1 };
      for (const key of ["products", "journal", "report", "detail", "reconciliation"]) ++this.#runs[key];
      for (const id of ["products-table", "journal-table", "report-result", "reconcile-result"]) {
        const panel = this.#element(id);
        panel.replaceChildren();
      }
      const dialog = this.#element("operation-dialog");
      if (dialog.open) dialog.close();
    }
    const changed = first || contextChanged || previous.revision !== state.revision;
    const oldProducts = first ? "" : JSON.stringify(previous.products);
    const newProducts = JSON.stringify(state.products);
    const productsChanged = oldProducts !== newProducts;
    const journalChanged = this.#journalHead !== journalHead;
    this.#state = state;
    this.#journalHead = journalHead;
    this.#syncing = false;
    const wallet = MoneyFormatter.Amount(state.wallet);
    this.#text("wallet", wallet);
    const rent = MoneyFormatter.Amount(state.rent);
    const requests = state.requestsPerDay;
    this.#text("completed-days", `Завершённых общих дней: ${state.completedDays}. В выбранной точке: ${requests} запросов, аренда ${rent}.`);
    const to = this.#element("report-to");
    const from = this.#element("report-from");
    if (first) to.value = state.day;
    this.#attribute(to, "max", state.day);
    this.#attribute(from, "max", state.day);
    if (productsChanged) this.#needsRead.products = true;
    if (journalChanged) this.#needsRead.journal = true;
    if (changed && !this.#simulationRunning) {
      this.#needsRead.report = true;
      for (const kind of ["products", "journal"]) {
        if (this.#loading[kind]) this.#needsRead[kind] = true;
      }
      ++this.#runs.reconciliation;
      const button = this.#element("reconcile");
      if (button.disabled) button.disabled = false;
      this.#panelStatus("reconciliation", "Состояние изменилось. Предыдущая сверка не подтверждает текущие данные.", false, true);
    }
    if (changed && this.#simulationRunning) {
      for (const kind of ["products", "journal", "report", "reconciliation"]) {
        const revision = this.#viewRevisions[kind];
        const loading = kind === "reconciliation" ? this.#reconcileWanted : this.#loading[kind];
        const snapshotRevision = revision === null ? null : BigInt(revision);
        const stateRevision = BigInt(state.revision);
        if (snapshotRevision !== null && snapshotRevision < stateRevision && !loading) {
          this.#panelStatus(kind, `Показан снимок № ${revision}. Есть более новые данные; повторите запрос для обновления.`, false, true);
        }
      }
    }
    if (!this.#simulationRunning || first || contextChanged) {
      if (this.#needsRead.products) this.#loadTable("products");
      if (this.#needsRead.journal) this.#loadTable("journal");
      if (this.#needsRead.report) this.#loadReport();
      if (this.#reconcileWanted) this.#reconcile();
    }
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
          this.#needsRead[kind] = true;
          this.#loadTable(kind);
        });
      }
    }
    const reconcileScope = this.#element("reconcile-point");
    reconcileScope.addEventListener("change", () => this.#reconcile());
    const reportScope = this.#element("report-point");
    reportScope.addEventListener("change", () => this.#loadReport());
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
    report.addEventListener("submit", event => { event.preventDefault(); this.#needsRead.report = true; this.#loadReport(); });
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
