import { ApiClient } from "/assets/api.js";
import { AccountingUi } from "/assets/accounting.js";
import { MoneyFormatter } from "/assets/money.js";
import { OperationView } from "/assets/operation_view.js";
import { SimulationUi } from "/assets/simulation.js";
import { NetworkUi } from "/assets/network.js";
import { AdaptationUi } from "/assets/adaptation.js";
import { SceneEvents } from "/assets/scene.js";

class UiController {
  #api;
  #network;
  #selectedPoint = 1;
  #accounting;
  #simulation;
  #adaptation;
  #scene;
  #simulationActive = false;
  #state = null;
  #pending = null;
  #busy = false;
  #refreshing = false;
  #lifecycle = "running";
  #lastAnimated = 0n;
  #productViews = new Map();
  #stageViews = new Map();
  #operationRows = new Map();
  #blockedFocus = null;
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
    const value = String(text);
    if (element.textContent !== value) element.textContent = value;
  }

  #notice(message, tone) {
    const element = this.#element("notice");
    this.#text("notice", message);
    if (element.dataset.tone !== tone) element.dataset.tone = tone;
  }

  #controls() {
    const running = this.#lifecycle === "running";
    const closing = this.#lifecycle === "closing";
    const working = closing || (running && (this.#busy || this.#refreshing));
    if (document.body.dataset.lifecycle !== this.#lifecycle) document.body.dataset.lifecycle = this.#lifecycle;
    const busyValue = working ? "true" : "false";
    if (document.body.dataset.busy !== busyValue) document.body.dataset.busy = busyValue;
    const pointMismatch = this.#state !== null && this.#state.pointId !== this.#selectedPoint;
    const blocked = this.#busy || this.#refreshing || this.#simulationActive || !running || this.#pending !== null || this.#state === null || pointMismatch;
    const controls = document.querySelectorAll("#supply-form input, #supply-form select, #supply-form button, #sale-form input, #sale-form select, #sale-form button");
    if (blocked && this.#blockedFocus === null) {
      const focused = document.activeElement;
      const mutation = focused.matches("#supply-form input, #supply-form select, #supply-form button, #sale-form input, #sale-form select, #sale-form button, [data-mutation]");
      if (mutation) this.#blockedFocus = { node: focused, start: focused.selectionStart, end: focused.selectionEnd };
    }
    for (const control of controls) {
      if (control.disabled !== blocked) control.disabled = blocked;
    }
    this.#accounting.setBlocked(blocked);
    this.#accounting.setActive(running);
    this.#simulation.setBlocked(blocked);
    this.#adaptation.setBlocked(blocked);
    const switchBlocked = this.#busy || this.#refreshing || !running || this.#pending !== null || this.#state === null;
    this.#network.setBlocked(blocked, switchBlocked);
    const exit = this.#element("exit");
    const exitDisabled = this.#busy || !running;
    if (exit.disabled !== exitDisabled) exit.disabled = exitDisabled;
    if (exit.hidden !== !running) exit.hidden = !running;
    const retry = this.#element("retry");
    const retryAvailable = this.#pending !== null && !this.#busy && !this.#refreshing && running;
    if (retry.hidden !== !running) retry.hidden = !running;
    const retryVisibility = retryAvailable ? "visible" : "hidden";
    if (retry.style.visibility !== retryVisibility) retry.style.visibility = retryVisibility;
    const retryHidden = retryAvailable ? "false" : "true";
    if (retry.getAttribute("aria-hidden") !== retryHidden) retry.setAttribute("aria-hidden", retryHidden);
    const retryDisabled = !retryAvailable || this.#busy || this.#refreshing;
    if (retry.disabled !== retryDisabled) retry.disabled = retryDisabled;
    const refresh = this.#element("refresh");
    const refreshDisabled = this.#busy || !running || this.#refreshing;
    if (refresh.disabled !== refreshDisabled) refresh.disabled = refreshDisabled;
    const gameScreen = this.#element("game-screen");
    if (gameScreen.hidden !== !running) gameScreen.hidden = !running;
    const exitScreen = this.#element("exit-screen");
    if (exitScreen.hidden !== running) exitScreen.hidden = running;
    const retryExit = this.#element("retry-exit");
    const retryExitHidden = this.#lifecycle !== "unconfirmed";
    if (retryExit.hidden !== retryExitHidden) retryExit.hidden = retryExitHidden;
    if (retryExit.disabled !== this.#busy) retryExit.disabled = this.#busy;
    const homeLink = this.#element("home-link");
    if (running) {
      if (homeLink.getAttribute("href") !== "/") homeLink.setAttribute("href", "/");
      const disabled = homeLink.hasAttribute("aria-disabled");
      if (disabled) homeLink.removeAttribute("aria-disabled");
    } else {
      const linked = homeLink.hasAttribute("href");
      if (linked) homeLink.removeAttribute("href");
      if (homeLink.getAttribute("aria-disabled") !== "true") homeLink.setAttribute("aria-disabled", "true");
    }
    if (!blocked && this.#blockedFocus !== null) {
      const saved = this.#blockedFocus;
      this.#blockedFocus = null;
      const current = document.activeElement;
      if (saved.node.isConnected && (current === document.body || current === saved.node)) {
        saved.node.focus({ preventScroll: true });
        if (typeof saved.start === "number") saved.node.setSelectionRange(saved.start, saved.end);
      }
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
    const known = productId === "bread" || productId === "milk" || productId === "water";
    const icon = known ? productId : "water";
    use.setAttribute("href", `#${icon}-icon`);
    svg.append(use);
    return svg;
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

  #setText(node, text) {
    const value = String(text);
    if (node.textContent !== value) node.textContent = value;
  }

  #productView(product) {
    let view = this.#productViews.get(product.id);
    if (view) return view;
    const card = this.#make("article", "stock-card", "");
    card.dataset.productId = product.id;
    const heading = this.#make("h3", "", "");
    const name = this.#make("span", "", product.name);
    const empty = this.#make("span", "empty-label", "Нет в наличии");
    heading.append(name, empty);
    const stock = this.#make("p", "stock", "");
    const quantity = this.#make("span", "", "");
    const unit = this.#make("small", "", " ед.");
    stock.append(quantity, unit);
    const prices = this.#make("div", "prices", "");
    const purchase = this.#make("div", "", "");
    const retail = this.#make("div", "", "");
    prices.append(purchase, retail);
    card.append(heading, stock, prices);
    const shelf = this.#make("div", "", "");
    shelf.dataset.productId = product.id;
    const icon = this.#icon(product.id);
    const label = this.#make("span", "shelf-label", product.name);
    shelf.append(icon, label);
    const options = {};
    for (const kind of ["supply", "sale"]) {
      const option = this.#make("option", "", product.name);
      option.value = product.id;
      options[kind] = option;
    }
    view = { card, name, empty, quantity, purchase, retail, shelf, label, options };
    this.#productViews.set(product.id, view);
    return view;
  }

  #renderProducts() {
    const cards = this.#element("stock-cards");
    const shelf = this.#element("shelf-products");
    const cardNodes = [];
    const shelfNodes = [];
    const options = { supply: [], sale: [] };
    for (const product of this.#state.products) {
      const view = this.#productView(product);
      this.#setText(view.name, product.name);
      this.#setText(view.label, product.name);
      this.#setText(view.quantity, product.stock);
      const purchase = MoneyFormatter.Amount(product.purchasePrice);
      const retail = MoneyFormatter.Amount(product.retailPrice);
      this.#setText(view.purchase, `Закупка ${purchase}`);
      this.#setText(view.retail, `Продажа ${retail}`);
      const empty = product.stock === 0;
      if (view.empty.hidden !== !empty) view.empty.hidden = !empty;
      const wasEmpty = view.shelf.classList.contains("empty");
      if (wasEmpty !== empty) view.shelf.classList.toggle("empty", empty);
      cardNodes.push(view.card);
      shelfNodes.push(view.shelf);
      for (const kind of ["supply", "sale"]) {
        this.#setText(view.options[kind], product.name);
        options[kind].push(view.options[kind]);
      }
    }
    this.#syncChildren(cards, cardNodes);
    this.#syncChildren(shelf, shelfNodes);
    for (const kind of ["supply", "sale"]) {
      const select = this.#element(`${kind}-product`);
      this.#syncChildren(select, options[kind]);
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
      if (revision === previous && state.pointId === this.#state.pointId) return true;
    }
    if (state.pointId !== this.#selectedPoint) return false;
    const previousState = this.#state;
    this.#state = state;
    const cash = MoneyFormatter.Amount(state.cash);
    const revenue = MoneyFormatter.Amount(state.revenue);
    this.#text("cash", cash);
    const negative = BigInt(state.cash) < 0n;
    const cashElement = this.#element("cash");
    const wasNegative = cashElement.classList.contains("danger-text");
    if (wasNegative !== negative) cashElement.classList.toggle("danger-text", negative);
    const cashCaption = negative ? "Отрицательный остаток кассы означает задолженность" : "Обновляется после сохранения";
    this.#text("cash-caption", cashCaption);
    this.#text("revenue", revenue);
    this.#text("capacity", `${state.used} / ${state.capacity} ед.`);
    this.#text("day", `День ${state.day}`);
    const bar = this.#element("capacity-bar");
    if (bar.max !== state.capacity) bar.max = state.capacity;
    if (bar.value !== state.used) bar.value = state.used;
    const oldProducts = previousState === null ? "" : JSON.stringify(previousState.products);
    const newProducts = JSON.stringify(state.products);
    if (oldProducts !== newProducts) this.#renderProducts();
    const caption = state.used === 0 ? "Полки пока пусты. Начните с небольшой поставки." : "Точка открыта. На полках — ваши товары, у прилавка — новые возможности.";
    if (previousState === null || (previousState.used === 0) !== (state.used === 0)) this.#text("scene-caption", caption);
    this.#network.updateState(state, this.#simulationActive);
    this.#text("scene-title", state.pointName);
    document.title = `${state.pointName} · Shop Simulator`;
    const stages = ["Ларёк", "Магазин", "Сеть"];
    this.#text("scene-stage", stages[state.stage]);
    const scene = this.#element("scene");
    scene.dataset.stage = state.stage;
    const sign = document.querySelector(".store-sign span");
    sign.textContent = `${state.products.length} товаров · ${state.pointName}`;
    return true;
  }

  #renderOperations(operations) {
    const table = this.#element("operations");
    const nodes = [];
    const keys = new Set();
    const names = { opening: "Начальный капитал", supply: "Поставка", sale: "Продажа", unfulfilled: "Нет товара", withdrawal: "Изъятие", price_change: "Изменение цены", rent_accrued: "Аренда начислена", day_closed: "Аренда и завершение дня", auto_supply_rejected: "Автозакупка отклонена", automation_rule_changed: "Изменение автозакупки", point_upgraded: "Улучшение магазина", expansion_expense: "Расход на открытие", point_opened: "Создание точки", transfer_out: "Исходящий перевод", transfer_in: "Входящий перевод", network_stage_changed: "Переход к сети", network_day_closed: "Общий день завершён" };
    for (const operation of operations) {
      keys.add(operation.id);
      const existing = this.#operationRows.get(operation.id);
      if (existing) { nodes.push(existing); continue; }
      const row = this.#make("tr", "", "");
      const number = this.#make("td", "", `№ ${operation.id}`);
      const day = this.#make("span", "operation-sub", `День ${operation.day} · точка № ${operation.pointId}`);
      number.append(day);
      const kindCell = this.#make("td", "", "");
      const kind = this.#make("span", "operation-kind", names[operation.type]);
      kind.dataset.kind = operation.type;
      const source = OperationView.Source(operation.source);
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
      row.dataset.operationId = operation.id;
      this.#operationRows.set(operation.id, row);
      nodes.push(row);
    }
    this.#syncChildren(table, nodes);
    for (const key of this.#operationRows.keys()) {
      if (!keys.has(key)) this.#operationRows.delete(key);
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

  #validPending(pending) {
    if (pending === null || typeof pending !== "object" || typeof pending.path !== "string") return false;
    const command = pending.command;
    if (command === null || typeof command !== "object") return false;
    const definitions = {
      "/api/supply": ["id", "pointId", "productId", "quantity"],
      "/api/sale": ["id", "pointId", "productId", "quantity"],
      "/api/withdraw": ["id", "pointId", "amount"],
      "/api/price": ["id", "pointId", "productId", "retailPrice"],
      "/api/end-day": ["id", "expectedDay"],
      "/api/simulation": ["id", "expectedDay", "days"],
      "/api/automation": ["id", "pointId", "productId", "enabled", "threshold", "target"],
      "/api/development/upgrade": ["id", "pointId"],
      "/api/development/open-point": ["id", "pointId"],
      "/api/transfer": ["id", "pointId", "targetPointId", "amount"],
      "/api/adaptation": ["id", "pointId", "enabled"],
      "/api/adaptation/reset": ["id", "pointId"]
    };
    const known = Object.hasOwn(definitions, pending.path);
    if (!known) return false;
    const expected = definitions[pending.path];
    const keys = Object.keys(command);
    if (keys.length !== expected.length || typeof command.id !== "string") return false;
    const validId = /^[a-zA-Z0-9-]{16,80}$/.test(command.id);
    if (!validId) return false;
    for (const field of expected) {
      const present = Object.hasOwn(command, field);
      if (!present) return false;
      const value = command[field];
      if (field === "id") continue;
      if (field === "productId") {
        if (typeof value !== "string" || value.length === 0) return false;
      } else if (field === "enabled") {
        if (typeof value !== "boolean") return false;
      } else if (field === "amount" || field === "retailPrice") {
        if (typeof value !== "string") return false;
        const decimal = /^[0-9]{1,19}$/.test(value);
        if (!decimal) return false;
        const amount = BigInt(value);
        if (amount <= 0n || amount > 9223372036854775807n) return false;
      } else {
        const integer = Number.isSafeInteger(value);
        const minimum = field === "threshold" || field === "target" ? 0 : 1;
        if (!integer || value < minimum) return false;
        if (field === "quantity" && value > 2147483647) return false;
        if (field === "days" && value > 365) return false;
      }
    }
    return true;
  }

  #restorePending() {
    try {
      const text = sessionStorage.getItem("shop-pending-command");
      if (!text) return;
      const pending = JSON.parse(text);
      const valid = this.#validPending(pending);
      if (!valid) {
        sessionStorage.removeItem("shop-pending-command");
        return;
      }
      const global = pending.path === "/api/end-day" || pending.path === "/api/simulation";
      if (!global) {
        this.#selectedPoint = pending.command.pointId;
        this.#api.setPointId(this.#selectedPoint);
      }
      this.#pending = pending;
    } catch {
      this.#pending = null;
    }
  }

  #applySnapshot(state, operations) {
    const applied = this.#renderState(state);
    if (!applied) return false;
    this.#renderOperations(operations);
    const head = operations.length === 0 ? "0" : operations[0].id;
    this.#accounting.updateState(state, head);
    this.#simulation.updateState(state);
    this.#adaptation.updateState(state);
    this.#scene.observe(state, operations);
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
    if (this.#refreshing || this.#busy || this.#lifecycle !== "running") return false;
    if (allowRetry) this.#newSyncCycle();
    this.#refreshing = true;
    if (!this.#simulationActive) this.#accounting.beginRefresh();
    this.#controls();
    try {
      const state = await this.#api.state();
      if (this.#busy || this.#lifecycle !== "running") return false;
      const applied = this.#applySnapshot(state, state.journalEntries);
      if (!applied) return false;
      const message = this.#pending === null ? "Сохранение загружено. Все подтверждённые действия записаны в базу." : "Остался запрос без подтверждения. Нажмите «Повторить тот же запрос», чтобы безопасно уточнить его результат.";
      this.#notice(message, this.#pending === null ? "neutral" : "error");
      return true;
    } catch (error) {
      if (!this.#busy && this.#lifecycle === "running") {
        this.#notice(error.message, "error");
        if (this.#state !== null) this.#accounting.finishFailedRefresh();
      }
      return false;
    } finally {
      this.#refreshing = false;
      this.#controls();
      this.#drainResync();
    }
  }

  async #submit(kind, event) {
    event.preventDefault();
    if (this.#busy || this.#lifecycle !== "running" || this.#pending !== null || this.#refreshing || this.#state === null || this.#state.pointId !== this.#selectedPoint) return;
    const input = this.#element(`${kind}-quantity`);
    const quantity = Number(input.value);
    const integer = Number.isInteger(quantity);
    if (!integer || quantity <= 0 || quantity > 2147483647) {
      this.#notice("Введите целое количество от 1 до 2 147 483 647.", "error");
      return;
    }
    const product = this.#element(`${kind}-product`);
    const id = crypto.randomUUID();
    this.#pending = { path: `/api/${kind}`, command: { id, pointId: this.#selectedPoint, productId: product.value, quantity } };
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
      if (response.job) {
        this.#pending = null;
        this.#savePending();
        this.#simulation.applyJob(response.job, true);
        this.#notice("Расчёт дней принят. Прогресс и остановка доступны в блоке симуляции.", "success");
        return;
      }
      const operationId = BigInt(response.operationId);
      const animate = operationId > this.#lastAnimated;
      this.#pending = null;
      this.#savePending();
      if (response.accepted && pending.path === "/api/automation") this.#simulation.confirmRule(pending.command.productId);
      if (response.state.pointId !== this.#selectedPoint) {
        this.#selectedPoint = response.state.pointId;
        this.#api.setPointId(this.#selectedPoint);
      }
      const applied = this.#applySnapshot(response.state, response.journalEntries);
      if (applied && response.accepted && pending.path === "/api/price") {
        this.#accounting.confirmPrice(pending.command.productId, pending.command.retailPrice);
      }
      const trade = pending.path === "/api/supply" || pending.path === "/api/sale";
      let message = response.message;
      if (trade && response.accepted) {
        for (const operation of response.operations) {
          if (operation.id !== response.operationId) continue;
          const amount = MoneyFormatter.Amount(operation.total);
          message = `${response.message} ${operation.productName}: ${operation.quantity} ед., ${amount}.`;
        }
      }
      this.#notice(message, response.accepted ? "success" : "error");
      if (applied && animate && trade && !response.accepted && pending.path === "/api/sale") {
        this.#scene.refused(response.operationId, response.message);
      }
    } catch (error) {
      if (error.definite) {
        this.#pending = null;
        this.#savePending();
      }
      this.#notice(error.message, "error");
      if (this.#state !== null) this.#accounting.finishFailedRefresh();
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
    this.#simulation.close();
    this.#adaptation.close();
    this.#scene.close();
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
    if (this.#busy || this.#refreshing || this.#lifecycle !== "running" || this.#pending !== null || this.#state === null || this.#state.pointId !== this.#selectedPoint) return;
    const id = crypto.randomUUID();
    const global = path === "/api/end-day" || path === "/api/simulation";
    const scoped = global ? fields : { pointId: this.#selectedPoint, ...fields };
    this.#pending = { path, command: { id, ...scoped } };
    this.#savePending();
    await this.#sendPending();
  }
  async #switchPoint(point) {
    if (this.#busy || this.#refreshing || this.#pending !== null || this.#lifecycle !== "running") return;
    this.#selectedPoint = point;
    this.#api.setPointId(point);
    this.#blockedFocus = null;
    for (const kind of ["supply", "sale"]) {
      const input = this.#element(`${kind}-quantity`);
      input.value = kind === "supply" ? 10 : 3;
    }
    const withdrawal = this.#element("withdraw-amount");
    withdrawal.value = "";
    await this.#refresh(true);
  }

  #simulationActivity(active) {
    this.#simulationActive = active;
    this.#accounting.setSimulationRunning(active);
    this.#controls();
  }

  constructor() {
    const meta = document.querySelector('meta[name="session-token"]');
    this.#api = new ApiClient(meta.content);
    this.#scene = new SceneEvents(this.#api);
    this.#network = new NetworkUi(this.#api, (path, command) => this.#queue(path, command), point => this.#switchPoint(point));
    this.#accounting = new AccountingUi(this.#api, (path, command) => this.#queue(path, command), () => this.#requestResync());
    this.#adaptation = new AdaptationUi(this.#api, (path, command) => this.#queue(path, command));
    const showSales = (day, pointId, productId) => this.#accounting.showSales(day, pointId, productId);
    const showOperation = id => this.#accounting.showJournal(id);
    this.#simulation = new SimulationUi(this.#api, (path, command) => this.#queue(path, command), active => this.#simulationActivity(active), () => this.#refresh(false), showSales, showOperation);
  }




  start() {
    this.#accounting.start();
    this.#network.start();
    this.#adaptation.start();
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
    this.#simulation.start();
  }

  static Boot() {
    const controller = new UiController();
    controller.start();
  }
}

UiController.Boot();
