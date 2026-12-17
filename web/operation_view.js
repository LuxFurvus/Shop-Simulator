import { MoneyFormatter } from "/assets/money.js";

export class OperationView {
  static Source(source) {
    const labels = { manual: "Вручную", system: "Система", automation: "Автозакупка", simulation: "Покупатели" };
    return labels[source] || source;
  }

  static Rule(rule) {
    const status = rule.enabled ? "включено" : "выключено";
    return `${status}, порог ${rule.threshold}, цель ${rule.target}`;
  }

  static Details(operation) {
    if (operation.type === "automation_rule_changed") {
      const before = OperationView.Rule(operation.ruleBefore);
      const after = OperationView.Rule(operation.ruleAfter);
      return `${before} → ${after}`;
    }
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
    const labels = { opening: "Начальный капитал", supply: "Стоимость поставки", sale: "Выручка", withdrawal: "Изъято", rent_accrued: "Начислено аренды", debt_payment: "Историческая оплата долга", day_closed: "Списана аренда", auto_supply_rejected: "Списано за заказ" };
    return labels[type] || "";
  }
}
