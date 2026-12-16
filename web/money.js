export class MoneyFormatter {
  static Amount(value) {
    const amount = BigInt(value);
    const absolute = amount < 0n ? -amount : amount;
    const whole = absolute / 100n;
    const fraction = absolute % 100n;
    const wholeText = whole.toLocaleString("ru-RU");
    const fractionText = String(fraction);
    const padded = fractionText.padStart(2, "0");
    return `${amount < 0n ? "−" : ""}${wholeText},${padded} ₽`;
  }

  static Change(value) {
    const amount = BigInt(value);
    if (amount === 0n) return "—";
    const formatted = MoneyFormatter.Amount(amount);
    return amount > 0n ? `+${formatted}` : formatted;
  }
}
