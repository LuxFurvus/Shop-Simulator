import { MoneyFormatter } from "/assets/money.js";

export class SceneEvents {
  #api;
  #pointId = 0;
  #cursor = 0n;
  #requestedDay = 0;
  #shownDay = 0;
  #generation = 0;
  #active = true;
  #queue = [];
  #seen = new Set();
  #timer = null;

  #clear() {
    this.#queue = [];
    if (this.#timer !== null) clearTimeout(this.#timer);
    this.#timer = null;
    const scene = document.getElementById("scene");
    delete scene.dataset.event;
  }

  #play() {
    if (!this.#active || this.#timer !== null || this.#queue.length === 0) return;
    const event = this.#queue.shift();
    const scene = document.getElementById("scene");
    const bounds = scene.getBoundingClientRect();
    void bounds;
    scene.dataset.event = event.type;
    const caption = document.getElementById("scene-caption");
    caption.textContent = event.message;
    const customer = document.querySelector(".customer span");
    customer.textContent = event.type === "unfulfilled" ? "Ушёл без покупки" : "Покупатель";
    const supplier = document.querySelector(".supplier span");
    supplier.textContent = event.type === "supply" ? "Поставка принята" : "Поставщик";
    const finish = () => {
      delete scene.dataset.event;
      this.#timer = null;
      this.#play();
    };
    this.#timer = setTimeout(finish, 1300);
  }

  #enqueue(key, type, message) {
    const seen = this.#seen.has(key);
    if (!this.#active || seen) return;
    this.#seen.add(key);
    if (this.#seen.size > 64) {
      const iterator = this.#seen.values();
      const first = iterator.next();
      this.#seen.delete(first.value);
    }
    if (this.#queue.length >= 4) this.#queue.shift();
    this.#queue.push({ type, message });
    this.#play();
  }

  #operation(operation) {
    if (operation.pointId !== this.#pointId) return;
    const key = `operation:${operation.id}`;
    if (operation.type === "supply") {
      const cost = MoneyFormatter.Amount(operation.total);
      const source = operation.source === "automation" ? "Автозакупка" : "Поставщик";
      this.#enqueue(key, "supply", `${source}: ${operation.productName}, ${operation.quantity} ед. за ${cost}. Товар и оплата сохранены.`);
    } else if (operation.type === "sale") {
      const amount = MoneyFormatter.Amount(operation.total);
      this.#enqueue(key, "sale", `Покупатель приобрёл ${operation.productName}, ${operation.quantity} ед. за ${amount}. Продажа сохранена.`);
    } else if (operation.type === "unfulfilled" && operation.source === "simulation") {
      this.#enqueue(key, "unfulfilled", `Покупатель ушёл без покупки: ${operation.productName}. ${operation.reason}`);
    } else if (operation.type === "auto_supply_rejected") {
      this.#enqueue(key, "notice", `Автозакупка отклонена: ${operation.productName}. ${operation.reason}`);
    }
  }

  async #day(day) {
    const generation = this.#generation;
    const pointId = this.#pointId;
    this.#requestedDay = day;
    try {
      const path = `/api/days/${day}`;
      const summary = await this.#api.query(path, { pointId });
      if (!this.#active || generation !== this.#generation || summary.day <= this.#shownDay) return;
      this.#shownDay = summary.day;
      for (const attempt of summary.automation) this.#operation(attempt);
      const key = `summary:${pointId}:${day}`;
      this.#enqueue(key, "notice", `День ${day} сохранён: ${summary.purchasesCount} покупок, ${summary.unfulfilled} уходов без покупки. Финансы и обучение — в «Итоге дня».`);
    } catch {
      if (generation === this.#generation && this.#requestedDay === day) this.#requestedDay = this.#shownDay;
    }
  }

  constructor(api) { this.#api = api; }

  observe(state, operations) {
    if (!this.#active) return;
    const pointChanged = this.#pointId !== state.pointId;
    const ascending = operations.slice();
    ascending.reverse();
    if (pointChanged) {
      ++this.#generation;
      this.#clear();
      this.#pointId = state.pointId;
      this.#shownDay = state.day - 1;
      this.#requestedDay = this.#shownDay;
      const caption = document.getElementById("scene-caption");
      caption.textContent = state.used === 0 ? `${state.pointName}: полки пусты. Примите поставку.` : `${state.pointName}: показаны сохранённые остатки. Новые события появятся после действий.`;
    }
    for (const operation of ascending) {
      const id = BigInt(operation.id);
      if (!pointChanged && id > this.#cursor) this.#operation(operation);
      if (id > this.#cursor) this.#cursor = id;
    }
    const latestDay = state.day - 1;
    if (latestDay > this.#requestedDay) this.#day(latestDay);
  }

  refused(operationId, message) {
    const key = `operation:${operationId}`;
    this.#enqueue(key, "unfulfilled", message);
  }

  close() {
    this.#active = false;
    ++this.#generation;
    this.#clear();
  }
}
