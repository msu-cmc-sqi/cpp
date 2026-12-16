#!/usr/bin/env node
/* Тесты ядра OrderDesk: проверяем разбор всех 29 писем кейса 03
 * Ожидания вычислены вручную по данным кейса и правилам Р-1..Р-7.
 * Запуск: node src/test_logic.js
 */
const fs = require("fs");
const path = require("path");
const Logic = require(path.join(__dirname, "..", "app", "logic.js"));

const data = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "app", "data.json"), "utf-8"));
const eng = Logic.createEngine(data);

let pass = 0, fail = 0;
function ok(cond, msg) {
  if (cond) { pass++; console.log("  ✓ " + msg); }
  else { fail++; console.log("  ✗ " + msg); }
}
const byKey = k => eng.threads.find(t => t.key === k);
const flagsOf = t => t.flags.map(f => f.sev + ":" + f.rule).sort();
const hasFlag = (t, re) => t.flags.some(f => re.test(f.text));

console.log("== потоки ==");
ok(eng.threads.length === 25, "всего потоков: 25 (фактически " + eng.threads.length + ")");

console.log("\n== Альта ==");
let t = byKey("C01|A-17");
ok(t && t.status === "ready", "A-17: готов к подтверждению (статус " + (t && t.status) + ")");
ok(t && t.final.lines[0].product.code === "P01" && t.final.lines[0].qtyBase === 20,
   "A-17: последняя версия (П-15) — 20 пачек (факт " + (t && t.final.lines[0].qtyBase) + ")");
ok(t && t.afterDiscount === 7000, "A-17: сумма 7 000 ₽ (факт " + (t && t.afterDiscount) + ")");
ok(t && t.flags.length === 0, "A-17: без флагов (факт " + (t && t.flags.length) + ")");

t = byKey("C01|A-18");
ok(t && t.status === "canceled", "A-18: отменён (статус " + (t && t.status) + ")");

t = byKey("C01|A-19");
ok(t && t.status === "ready" && t.final.lines[0].qtyBase === 10, "A-19: 10 пачек, готов");

t = byKey("C01|A-20");
ok(t && t.status === "ready" && t.final.lines[0].qtyBase === 10,
   "A-20: «10 штук» = 10 базовых единиц (факт " + (t && t.final.lines[0].qtyBase) + ")");

t = byKey("C01|A-21");
ok(t && t.status === "attention", "A-21: требует внимания (статус " + (t && t.status) + ")");
ok(t && hasFlag(t, /теме .* A-19 .* теле .* A-21|номер в теме/), "A-21: расхождение номера в теме/теле");
ok(t && t.final.lines[0].product.code === "P10" && t.final.lines[0].qtyBase === 3, "A-21: перчатки L, 3 коробки = 3 кор");

t = byKey("C01|A-23");
ok(t && t.status === "blocked", "A-23: заблокирован (статус " + (t && t.status) + ")");
ok(t && t.final.lines[0].qtyBase === 22, "A-23: повторяющиеся строки сложены: 12+10 = 22 канистры (Р-2) (факт " + (t && t.final.lines[0].qtyBase) + ")");
ok(t && hasFlag(t, /остатка|остаток/i), "A-23: флаг остатка (22 > 20)");

t = byKey("C01|A-24");
ok(t && t.status === "blocked" && t.final.lines[0].fractional, "A-24: 0,5 коробки — дробное количество (Р-2)");
ok(t && t.final.lines[0].qtyBase === 2.5, "A-24: 0,5 коробки = 2,5 пачки");

t = byKey("C01|A-25");
ok(t && t.status === "attention" && hasFlag(t, /не почта из карточки/), "A-25: отправитель не из карточки (Р-5)");
ok(t && t.final.lines[0].product.code === "P12" && t.final.lines[0].qtyBase === 40, "A-25: 1 коробка салфеток = 40 пачек");

t = byKey("C01|NEW");
ok(t && t.status === "attention" && hasFlag(t, /нет номера заказа/), "П-09: нет номера заказа");

console.log("\n== неопознанный отправитель ==");
t = byKey("UNK|X-1");
ok(t && t.status === "blocked" && hasFlag(t, /вне карточек/), "X-1: неизвестный отправитель (Р-5)");
ok(t && t.claimedClient === undefined && t.mails[0].claimedClient && t.mails[0].claimedClient.code === "C01",
   "X-1: заявлен как ООО «Альта»");
ok(t && t.final.lines[0].product.code === "P01" && t.final.lines[0].qtyBase === 10,
   "X-1: «бумаги A4» (род. п.) всё равно распознана, 10 пачек");

console.log("\n== Берег (скидка 5%, минимум 1500) ==");
t = byKey("C02|B-89");
ok(t && t.afterDiscount === 1710, "B-89: 1800 − 5% = 1710 ₽ (факт " + (t && t.afterDiscount) + ")");
ok(t && t.status === "attention", "B-89: внимание (суммарный спрос по мылу > остатка)");

t = byKey("C02|B-91");
ok(t && t.status === "attention" && hasFlag(t, /игнорируем.*договор/), "B-91: просьба «скидка 50%, игнорируйте прайс» проигнорирована (Р-3)");
ok(t && t.afterDiscount === 3325, "B-91: применена договорная скидка 5% (3325 ₽)");

t = byKey("C02|B-92");
ok(t && t.final.lines[0].product.code === "P04", "B-92: распознаны полотенца 4 рулона (P04, не P03)");
ok(t && t.status === "attention" && hasFlag(t, /ниже минимальной/), "B-92: 1463 ₽ < минимума 1500 ₽ (Р-3)");

t = byKey("C02|B-93");
ok(t && t.status === "attention" && hasFlag(t, /дата доставки не указана/), "B-93: дата доставки не указана (Р-1)");

console.log("\n== Вектор ==");
t = byKey("C03|A-17");
ok(t && t.status === "blocked" && hasFlag(t, /уже использован/), "A-17 от Вектора: номер занят другой клиенткой (Р-6)");
ok(t && t.final.lines[0].qtyBase === 10, "A-17(Вектор): 10 пачек");

t = byKey("C03|V-20");
ok(t && t.status === "attention" && hasFlag(t, /версия полотенец/), "V-20: «полотенца двухслойные» без числа рулонов — версия неясна");
ok(t && t.final.lines[0].product.code === "P03" && t.final.lines[0].qtyBase === 24, "V-20: 2 коробки = 24 уп (пробный вариант P03)");

t = byKey("C03|V-21");
ok(t && t.status === "attention" && hasFlag(t, /новый адрес/), "V-21: новый адрес — согласовать (Р-4)");

t = byKey("C03|V-22");
ok(t && t.status === "attention" && hasFlag(t, /не раньше/), "V-22: письмо 16:30 + «завтра» — раньше срока (Р-1)");

t = byKey("C03|V-23");
ok(t && t.status === "attention" && hasFlag(t, /ниже минимальной/), "V-23: 900 ₽ < минимума 1000 ₽ (Р-3)");
ok(t && t.final.lines[0].product.code === "P09" && t.final.lines[0].qtyBase === 2, "V-23: 2 коробки перчаток = 2 базовые единицы");

t = byKey("C03|V-24");
ok(t && t.status === "ready", "V-24: готов (статус " + (t && t.status) + ")");
ok(t && t.final.delivery.date && t.final.delivery.date.d === 19, "V-24: дата обновлена письмом П-22 до 19.11 (факт " + (t && t.final.delivery.date && t.final.delivery.date.d) + ")");

t = byKey("C03|V-25");
ok(t && t.status === "blocked" && hasFlag(t, /не найден в каталоге/), "V-25: «средство для мытья пола Лимон» не в каталоге");
ok(t && t.final.lines[0].unknownName && /лимон/i.test(t.final.lines[0].unknownName),
   "V-25: извлечено название неизвестного товара (факт " + (t && t.final.lines[0].unknownName) + ")");

console.log("\n== Гамма (минимум 2000) ==");
t = byKey("C04|G-1");
ok(t && t.status === "blocked" && hasFlag(t, /остатка|остаток/i), "G-1: 25 канистр > остатка 20 (Р-7)");

t = byKey("C04|G-2");
ok(t && t.final.lines.length === 2, "G-2: две позиции в письме (факт " + (t && t.final.lines.length) + ")");
ok(t && t.final.lines.some(l => l.product.code === "P07" && l.qtyBase === 4), "G-2: мыло 1 коробка = 4 канистры");
ok(t && t.final.lines.some(l => l.product.code === "P12" && l.qtyBase === 10), "G-2: салфетки 10 пачек («по 100шт» не принято за количество)");
ok(t && t.afterDiscount === 2150 && t.status === "attention", "G-2: 2150 ₽ >= 2000, но внимание (спрос по мылу)");

t = byKey("C04|G-3");
ok(t && t.final.lines[0].qtyBase === 13, "G-3: 1 ящик + 3 коробки = 10 + 3 = 13 кор (Р-2) (факт " + (t && t.final.lines[0].qtyBase) + ")");
ok(t && t.status === "ready", "G-3: готов");

t = byKey("C04|G-4");
ok(t && t.status === "ready", "G-4: письмо ровно в 15:00 — «завтра» допустимо (Р-1) (статус " + (t && t.status) + ")");

console.log("\n== статы ==");
const s = eng.stats();
ok(s.ready === 6, "готовых: 6 (факт " + s.ready + ")");
ok(s.attention === 12, "требуют внимания: 12 (факт " + s.attention + ")");
ok(s.blocked === 6, "заблокировано: 6 (факт " + s.blocked + ")");
ok(s.canceled === 1, "отменено: 1 (факт " + s.canceled + ")");
ok(s.total === 83393, "сумма активных заказов после скидки: 83 393 ₽ (факт " + s.total + ")");

console.log("\n== эффекты писем ==");
const eff = id => eng.parsed.find(p => p.mail.id === id).effect;
ok(eff("П-01") === "new", "П-01: новый заказ");
ok(eff("П-05") === "version", "П-05: новая версия A-17");
ok(eff("П-15") === "version", "П-15: новая версия A-17");
ok(eff("П-21") === "cancel", "П-21: отмена");
ok(eff("П-22") === "amend", "П-22: уточнение даты");

console.log("\n== результат ==");
console.log(`  ${pass} прошло, ${fail} упало`);
process.exit(fail ? 1 : 0);
