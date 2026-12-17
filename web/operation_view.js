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
    if (operation.type === "network_day_closed") return `День ${operation.day} → ${operation.nextDay}`;
    if (operation.type === "day_closed") return operation.modelVersion >= 5 ? `Точка № ${operation.pointId}: аренда и итог дня ${operation.day}` : `День ${operation.day} → ${operation.nextDay}`;
    if (operation.type === "transfer_out" || operation.type === "transfer_in") return `Связанная точка № ${operation.relatedPointId} · перевод ${operation.transferId}`;
    if (operation.type === "point_upgraded") {
      const before = MoneyFormatter.Amount(operation.rentBefore);
      const after = MoneyFormatter.Amount(operation.rentAfter);
      return `Вместимость ${operation.capacityBefore} → ${operation.capacityAfter}; аренда ${before} → ${after}`;
    }
    if (operation.type === "point_opened") return `Пустой склад; источник открытия № ${operation.relatedPointId}`;
    if (operation.type === "network_stage_changed") return "10 товаров доступны во всех точках";
    if (operation.quantity > 0) {
      const price = MoneyFormatter.Amount(operation.price);
      return `${operation.quantity} ед. × ${price}; остаток ${operation.stockBefore} → ${operation.stockAfter}`;
    }
    return operation.reason || "";
  }

  static TotalLabel(type) {
    const labels = { point_upgraded: "Расход на улучшение", expansion_expense: "Расход на открытие", transfer_out: "Переведено", transfer_in: "Получено", opening: "Начальный капитал", supply: "Стоимость поставки", sale: "Выручка", withdrawal: "Изъято", rent_accrued: "Начислено аренды", debt_payment: "Историческая оплата долга", day_closed: "Списана аренда", auto_supply_rejected: "Списано за заказ" };
    return labels[type] || "";
  }
}
