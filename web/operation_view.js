import { MoneyFormatter } from "/assets/money.js";

export class OperationView {
  static Details(operation) {
    if (operation.type === "price_change") {
      const before = MoneyFormatter.Amount(operation.priceBefore);
      const after = MoneyFormatter.Amount(operation.priceAfter);
      return `Цена: ${before} → ${after}`;
    }
    if (operation.type === "day_closed") return `День ${operation.day} → ${operation.nextDay}`;
    if (operation.quantity > 0) {
      const price = MoneyFormatter.Amount(operation.price);
      return `${operation.quantity} ед. × ${price}; остаток ${operation.stockBefore} → ${operation.stockAfter}`;
    }
    return operation.reason || "";
  }

  static TotalLabel(type) {
    const labels = { opening: "Начальный капитал", supply: "Стоимость поставки", sale: "Выручка", withdrawal: "Изъято", rent_accrued: "Начислено аренды", debt_payment: "Историческая оплата долга", day_closed: "Списана аренда" };
    return labels[type] || "";
  }
}
