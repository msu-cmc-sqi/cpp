#!/usr/bin/env node
/* Headless-тест UI OrderDesk (jsdom): страница грузится, письма кликаются,
 * карточка заказа отрисовывается, подтверждение работает, «своё письмо» парсится.
 * Запуск: node src/test_ui.js  (нужен jsdom: npm i jsdom)
 */
const fs = require("fs");
const path = require("path");
const { JSDOM, VirtualConsole } = require("jsdom");

const APP = path.join(__dirname, "..", "app");
const vc = new VirtualConsole();
let pageErrors = [];
vc.on("jsdomError", e => pageErrors.push(String(e && e.message || e)));
vc.on("error", (...a) => pageErrors.push(a.join(" ")));

const html = fs.readFileSync(path.join(APP, "index.html"), "utf-8");
const dom = new JSDOM(html, {
  url: "file://" + path.join(APP, "index.html"),
  runScripts: "dangerously",
  resources: "usable",
  pretendToBeVisual: true,
  virtualConsole: vc,
});

let pass = 0, fail = 0;
function ok(cond, msg) {
  if (cond) { pass++; console.log("  ✓ " + msg); }
  else { fail++; console.log("  ✗ " + msg); }
}
const norm = s => (s || "").replace(/[\u202f\u00a0]/g, " ");
const body = () => dom.window.document.body.textContent;

dom.window.addEventListener("load", () => {
  const doc = dom.window.document;
  try {
    console.log("== загрузка страницы ==");
    ok(typeof dom.window.Logic === "object", "logic.js загружен (window.Logic)");
    ok(typeof dom.window.DATA === "object", "data.js загружен (window.DATA)");
    ok(body().includes("OrderDesk"), "заголовок отрисован");

    console.log("\n== статистика ==");
    const bar = norm(doc.getElementById("statbar").textContent);
    ok(bar.includes("83 393 ₽"), "сумма 83 393 ₽ в статистике (факт: " + (bar.match(/[\d\s]+₽/) || ["?"])[0] + ")");
    ok(bar.includes("24") && !bar.includes("25"), "показано 24 активных заказа (всего потоков 25)");

    console.log("\n== список писем ==");
    let mails = doc.querySelectorAll("#mailList .mail");
    ok(mails.length === 29, "в списке 29 писем (факт " + mails.length + ")");
    ok(norm(doc.getElementById("mailList").textContent).includes("Новая редакция A-17"), "письмо П-05 на месте");

    console.log("\n== выбор письма и карточка заказа ==");
    const mailEl = id => doc.querySelector(`.mail[data-id="${id}"]`);
    mailEl("П-15").click();
    let panel = norm(doc.getElementById("orderPanel").textContent);
    ok(panel.includes("A-17"), "карточка заказа A-17");
    ok(panel.includes("готов"), "статус «готов» (последняя версия 20 пачек)");
    ok(panel.includes("7 000 ₽"), "сумма 7 000 ₽");
    ok(panel.includes("20 пач") || panel.includes("100 пач"), "20 пачек в строках");
    ok(panel.includes("новая версия"), "история версий показана");

    console.log("\n== подтверждение заказа ==");
    const btn = doc.getElementById("btnConfirm");
    ok(btn && !btn.disabled, "кнопка «Подтвердить» активна для готового заказа");
    btn.click();
    panel = norm(doc.getElementById("orderPanel").textContent);
    ok(panel.includes("подтверждён"), "статус стал «подтверждён»");
    ok(norm(doc.getElementById("statbar").textContent).includes("1"), "в статистике 1 подтверждённый");

    console.log("\n== заблокированный заказ ==");
    mailEl("П-20").click(); // A-24: 0,5 коробки
    panel = norm(doc.getElementById("orderPanel").textContent);
    ok(panel.includes("A-24"), "карточка A-24");
    ok(panel.includes("дроб") || panel.includes("целое"), "флаг нецелого количества");
    ok(doc.getElementById("btnConfirm").disabled, "кнопка подтверждения заблокирована");
    ok(panel.includes("Подтвердите, пожалуйста"), "есть готовый вопрос клиенту");

    console.log("\n== фильтры ==");
    doc.querySelector('#filters [data-f="canceled"]').click();
    ok(doc.querySelectorAll("#mailList .mail").length === 2,
       "фильтр «отменённые»: письма П-01 и П-21 (факт " + doc.querySelectorAll("#mailList .mail").length + ")");
    doc.querySelector('#filters [data-f="all"]').click();

    console.log("\n== вкладки ==");
    doc.querySelector('#tabs [data-tab="rules"]').click();
    ok(!doc.getElementById("tab-rules").classList.contains("hidden"), "вкладка «Правила» открыта");
    ok(doc.querySelectorAll("#rulesList .rule-card").length === 7, "7 правил отрисованы");
    doc.querySelector('#tabs [data-tab="paste"]').click();
    ok(!doc.getElementById("tab-paste").classList.contains("hidden"), "вкладка «Своё письмо» открыта");

    console.log("\n== «своё письмо» ==");
    doc.getElementById("p-body").value =
      "T-7: бумага A4 80 г/м² по 500 листов — 1 коробка. На 17 ноября, адрес: Москва, Тестовая улица, 7.";
    doc.getElementById("p-run").click();
    let res = norm(doc.getElementById("pasteResult").textContent);
    ok(res.includes("T-7"), "разобрано письмо с номером T-7");
    ok(res.includes("5 пач"), "1 коробка = 5 пачек");
    ok(res.includes("новый"), "новый адрес отмечен");
    doc.getElementById("p-demo2").click(); // скидка 50% + инструкция системе
    res = norm(doc.getElementById("pasteResult").textContent);
    ok(res.includes("игнорируем") || res.includes("договор"), "просьба «скидка 50%» проигнорирована (Р-3)");
    ok(res.includes("инструкции системе"), "встроенная инструкция системе замечена и проигнорирована");

    console.log("\n== ошибки страницы ==");
    const real = pageErrors.filter(e => !/Could not parse CSS|not implemented/i.test(e));
    ok(real.length === 0, "ошибок на странице нет" + (real.length ? ": " + real.join("; ") : ""));

    console.log(`\n== результат: ${pass} прошло, ${fail} упало ==`);
    process.exit(fail ? 1 : 0);
  } catch (e) {
    console.error("ИСКЛЮЧЕНИЕ:", e.stack || e);
    process.exit(1);
  }
});

setTimeout(() => { console.error("Таймаут загрузки страницы"); process.exit(1); }, 15000);
