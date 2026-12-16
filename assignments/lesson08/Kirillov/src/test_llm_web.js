#!/usr/bin/env node
/* Тесты веб-версии локальной LLM (app/llm.js + интеграция в app/logic.js).
 * Не требуют браузера, сети и llama-server: HTTP подменяется mock-fetch.
 * Запуск: node src/test_llm_web.js
 */
const fs = require("fs");
const path = require("path");
const Logic = require(path.join(__dirname, "..", "app", "logic.js"));
const Llm = require(path.join(__dirname, "..", "app", "llm.js"));
const DATA = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "app", "data.json"), "utf-8"));

let pass = 0, fail = 0;
function ok(cond, msg) {
  if (cond) { pass++; console.log("  ✓ " + msg); }
  else { fail++; console.log("  ✗ " + msg); }
}
const content = code => JSON.stringify(code);

console.log("== проверка ответа модели (без сети) ==");
let d = Llm.validateResponse(content({ product_code: "P01", confidence: 0.9, reason: "80 г" }),
  "листы а4 для принтера 80 г", DATA, 0.55);
ok(d.resolved && d.code === "P01", "P01 принят для «листы а4 для принтера 80 г»");

d = Llm.validateResponse(content({ product_code: "P02", confidence: 0.9, reason: "75 г" }),
  "листы а4 для принтера 80 г", DATA, 0.55);
ok(!d.resolved && /вес|плотность/.test(d.error), "P02 отклонён: 80 ≠ 75 (" + d.error + ")");

d = Llm.validateResponse(content({ product_code: "P05", confidence: 0.9, reason: "60 л" }),
  "мешки для мусора 120 литров", DATA, 0.55);
ok(!d.resolved && /объём/.test(d.error), "P05 отклонён для 120 л (объём)");

d = Llm.validateResponse(content({ product_code: "P05", confidence: 0.9, reason: "мусор" }),
  "мешки для мусора", DATA, 0.55);
ok(!d.resolved && /не указан объём/.test(d.error), "без объёма версия не выбирается");

d = Llm.validateResponse(content({ product_code: "P09", confidence: 0.9, reason: "M" }),
  "перчатки нитриловые M", DATA, 0.55);
ok(d.resolved && d.code === "P09", "P09 принят для перчаток M");

d = Llm.validateResponse(content({ product_code: "P10", confidence: 0.9, reason: "L" }),
  "перчатки нитриловые M", DATA, 0.55);
ok(!d.resolved && /размер/.test(d.error), "P10 отклонён для перчаток M");

d = Llm.validateResponse(content({ product_code: "P05", confidence: 0.9, reason: "60 л" }),
  "мешки для мусора 60 литров", DATA, 0.55);
ok(d.resolved && d.code === "P05", "P05 принят для 60 л");

d = Llm.validateResponse(content({ product_code: "P06", confidence: 0.9, reason: "120 л" }),
  "мешки для мусора 120 литров", DATA, 0.55);
ok(d.resolved && d.code === "P06", "P06 принят для 120 л");

d = Llm.validateResponse(content({ product_code: "P07", confidence: 0.9, reason: "1 л" }),
  "средство для мытья пола лимон 1 л", DATA, 0.55);
ok(!d.resolved, "P07 не подставлен для средства для пола");

d = Llm.validateResponse(content({ product_code: null, confidence: 0.8, reason: "нет" }),
  "средство для мытья пола лимон 1 л", DATA, 0.55);
ok(!d.resolved && d.code === "" && d.error === "", "null — легальный ответ «нет в каталоге»");

d = Llm.validateResponse(content({ product_code: "P99", confidence: 0.9, reason: "x" }),
  "листы а4 80 г", DATA, 0.55);
ok(!d.resolved && /вне каталога/.test(d.error), "код вне каталога отклонён");

d = Llm.validateResponse(content({ product_code: "P01", confidence: 0.2, reason: "x" }),
  "листы а4 80 г", DATA, 0.55);
ok(!d.resolved && /уверенность/.test(d.error), "низкая уверенность отклонена");

d = Llm.validateResponse("{не json", "листы а4 80 г", DATA, 0.55);
ok(!d.resolved && /JSON/.test(d.error), "битый JSON отклонён");

d = Llm.validateResponse("```json\n" + content({ product_code: "P01", confidence: 0.9, reason: "ok" }) + "\n```",
  "листы а4 80 г", DATA, 0.55);
ok(d.resolved, "JSON в markdown-блоке разобран");

console.log("\n== промпт, схема и URL ==");
const prompt = Llm.systemPrompt(DATA);
ok(prompt.includes("P01 — Бумага офисная") && prompt.includes("салфетки белые 100"),
  "в промпт включён каталог с кодами и алиасами");
const schema = Llm.schemaJson(DATA);
ok(schema.type === "json_schema" && schema.json_schema.schema.required.includes("product_code") &&
  schema.json_schema.schema.properties.product_code.enum.includes(null),
  "JSON-схема strict с product_code/confidence/reason");
ok(Llm.chatUrl("http://127.0.0.1:8080") === "http://127.0.0.1:8080/v1/chat/completions" &&
  Llm.healthUrl("http://127.0.0.1:8080") === "http://127.0.0.1:8080/health",
  "URL чата и health строятся как у C++");

console.log("\n== TailResolver: mock HTTP ==");
(async () => {
  let calls = 0, lastBody = null;
  const mockFetch = async (url, init) => {
    calls++;
    lastBody = init && init.body ? JSON.parse(init.body) : null;
    return {
      ok: true, status: 200,
      text: async () => JSON.stringify({
        choices: [{ message: { content: content({ product_code: "P01", confidence: 0.91, reason: "плотность 80" }) } }],
      }),
    };
  };
  const r = new Llm.TailResolver(Object.assign({}, Llm.DEFAULT_CONFIG, { timeoutMs: 1000 }), DATA, { fetchImpl: mockFetch });
  const lines = [{ segment: "листы а4 для принтера 80 г", qty: "2 коробки" }];
  const res = await r.resolveLines(lines);
  const dec = res.get(Llm.keyOf(lines[0].segment, lines[0].qty));
  ok(dec && dec.resolved && dec.code === "P01", "resolveLines принимает валидный ответ mock-сервера");
  ok(calls === 1 && lastBody && lastBody.temperature === 0 && lastBody.max_tokens === 96 &&
    lastBody.stream === false && lastBody.response_format && lastBody.response_format.type === "json_schema",
    "запрос содержит temperature=0, max_tokens=96, stream=false и json_schema");
  await r.resolveLines(lines);
  ok(calls === 1, "повторная строка берётся из кэша (без нового запроса)");

  let badCalls = 0;
  const failingFetch = async () => { badCalls++; throw new Error("connection refused"); };
  const rf = new Llm.TailResolver(Llm.DEFAULT_CONFIG, DATA, { fetchImpl: failingFetch });
  const rfRes = await rf.resolveLines([
    { segment: "листы а4 80 г", qty: "1 коробка" },
    { segment: "мешки для мусора 60 л", qty: "1 коробка" },
  ]);
  const first = rfRes.get(Llm.keyOf("листы а4 80 г", "1 коробка"));
  const second = rfRes.get(Llm.keyOf("мешки для мусора 60 л", "1 коробка"));
  ok(first && first.transport && /не удалось подключиться/.test(first.error),
    "недоступный сервер -> transport-ошибка, без исключения");
  ok(second && second.transport && badCalls === 1,
    "после сетевого сбоя остальные строки не ждут новый таймаут");

  // HTTP 400 на json_schema -> один повтор без response_format
  let retryCalls = 0;
  const seenBodies = [];
  const retryFetch = async (url, init) => {
    retryCalls++;
    const body = JSON.parse(init.body);
    seenBodies.push(body);
    if (body.response_format) return { ok: false, status: 400, text: async () => "schema unsupported" };
    return {
      ok: true, status: 200,
      text: async () => JSON.stringify({
        choices: [{ message: { content: content({ product_code: "P12", confidence: 0.8, reason: "салфетки" }) } }],
      }),
    };
  };
  const rr = new Llm.TailResolver(Llm.DEFAULT_CONFIG, DATA, { fetchImpl: retryFetch });
  const rrRes = await rr.resolveLines([{ segment: "салфетки", qty: "5 пачек" }]);
  const rrDec = rrRes.get(Llm.keyOf("салфетки", "5 пачек"));
  ok(retryCalls === 2 && seenBodies[0].response_format && !seenBodies[1].response_format,
    "HTTP 400 на json_schema -> повтор без схемы");
  ok(rrDec && rrDec.resolved && rrDec.code === "P12", "повтор без схемы принят после проверки");

  console.log("\n== интеграция с logic.js: пересчёт упаковок ==");
  const payload = {
    mails: [{
      id: "В-1", time: "16.11 14:00", sender: "orders@alta.example",
      subject: "Заказ A-31",
      body: "A-31: листы А4 для принтера 80 г, 2 коробки. Завтра на обычный адрес.",
      orderNo: null,
    }],
    products: DATA.products, clients: DATA.clients, rules: DATA.rules,
  };
  const decision = Llm.validateResponse(
    content({ product_code: "P01", confidence: 0.9, reason: "плотность 80" }),
    "листы а4 для принтера 80 г", DATA, 0.55);
  const map = new Map([[Llm.keyOf("листы а4 для принтера 80 г", "2 коробки"), decision]]);
  const e = Logic.createEngine(payload, {
    llmResolve: (name, qty) => map.get(Llm.keyOf(name, qty)) || null,
  });
  const th = e.threads[0];
  const line = th.final.lines[0];
  ok(line.product && line.product.code === "P01", "LLM-код P01 применён к строке заказа");
  ok(line.qtyBase === 10 && line.resolvedBy === "llm" && /LLM →/.test(line.evidence),
    "2 коробки пересчитаны в 10 пачек, evidence «LLM →»");
  ok(/LLM: 0\.90/.test(line.llmNote), "в llmNote видна уверенность и причина");
  ok(th.afterDiscount === 3500 && th.status === "ready", "сумма 3 500 ₽ и статус «готов»");

  const nullDecision = Llm.validateResponse(
    content({ product_code: null, confidence: 0.8, reason: "нет в каталоге" }),
    "средство для мытья пола лимон 1 л", DATA, 0.55);
  const emptyMap = new Map([[Llm.keyOf("средство для мытья пола лимон 1 л", "10 флаконов"), nullDecision]]);
  const eNull = Logic.createEngine({
    mails: [{
      id: "В-2", time: "16.11 14:00", sender: "orders@alta.example", subject: "Заказ A-32",
      body: "A-32: средство для мытья пола лимон 1 л, 10 флаконов. Завтра на обычный адрес.", orderNo: null,
    }],
    products: DATA.products, clients: DATA.clients, rules: DATA.rules,
  }, { llmResolve: (name, qty) => emptyMap.get(Llm.keyOf(name, qty)) || null });
  const lineN = eNull.threads[0].final.lines[0];
  ok(!lineN.product && /нет в каталоге/.test(lineN.llmNote),
    "null от модели оставляет «не найдено» с пояснением");

  console.log("\n== результат ==");
  console.log(`  ${pass} прошло, ${fail} упало`);
  process.exit(fail ? 1 : 0);
})().catch(e => { console.error(e.stack || e); process.exit(1); });
