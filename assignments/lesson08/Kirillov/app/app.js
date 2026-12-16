/* OrderDesk · UI — привязывает ядро (logic.js) к разметке (index.html) */
(function () {
  "use strict";
  const DATA = window.DATA;
  const Llm = window.Llm;
  const $ = s => document.querySelector(s);
  let eng = Logic.createEngine(DATA);
  const money = x => eng.fmtMoney(x);
  const esc = s => String(s ?? "").replace(/[&<>"]/g, c =>
    ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));

  // соответствие письмо -> поток
  const mailToThread = {};
  for (const th of eng.threads) for (const p of th.mails) mailToThread[p.mail.id] = th.key;
  const threadByKey = k => eng.threads.find(t => t.key === k);

  const STATUS = {
    ready: ["ready", "готов"],
    attention: ["attention", "требует внимания"],
    blocked: ["blocked", "блокировка"],
    canceled: ["canceled", "отменён"],
    confirmed: ["confirmed", "подтверждён"],
  };
  const confirmSet = new Set(); // ключи потоков, подтверждённых менеджером в сеансе
  const statusOf = th => confirmSet.has(th.key) ? "confirmed"
    : (th.status === "canceled" ? "canceled" : th.status);

  /* ---------------- локальная LLM (хвостовой парсер) ---------------- */
  let llmResolver = null;
  const llmSuccess = new Map(); // не-транспортные решения модели, кэш на сеанс

  const llmResolveFrom = map => (name, qty) =>
    map.get(Llm.keyOf(name, qty)) || null;

  function makeEngine(data, map) {
    const e = map
      ? Logic.createEngine(data, { llmResolve: llmResolveFrom(map) })
      : Logic.createEngine(data);
    for (const key of confirmSet) e.confirm(key);
    return e;
  }

  function collectUnknowns(engine) {
    const seen = new Map();
    for (const p of engine.parsed) {
      for (const line of (p.lines || [])) {
        if (line.product || line.llmChecked || !line.unknownName) continue;
        const qty = line.parts.map(x => x.raw).join(" + ");
        const key = Llm.keyOf(line.unknownName, qty);
        if (!seen.has(key)) seen.set(key, { key, segment: line.unknownName, qty });
      }
    }
    return [...seen.values()];
  }

  function setLlmBadge(text, kind) {
    const el = $("#llmBadge");
    if (!el) return;
    el.textContent = text;
    el.className = "llm-badge" + (kind ? " " + kind : "");
  }

  function llmEnabled() {
    const cb = $("#p-llm");
    return !!(llmResolver && llmResolver.cfg.enabled && (cb ? cb.checked : true));
  }

  // Спрашивает модель только про строки без product, затем пересобирает движок.
  async function resolveWithLlm(data, baseMap) {
    const base = new Map(baseMap || llmSuccess);
    const det = makeEngine(data, base);
    const unknown = collectUnknowns(det);
    if (!unknown.length) {
      return { engine: det, map: base, unknown: 0, transportError: null };
    }
    const res = await llmResolver.resolveLines(unknown);
    const local = new Map(base);
    let transportError = null;
    for (const [key, decision] of res) {
      local.set(key, decision);
      if (decision.transport) transportError = transportError || decision.error;
      else llmSuccess.set(key, decision);
    }
    const e = makeEngine(data, local);
    return { engine: e, map: local, unknown: unknown.length, transportError };
  }

  async function probeAndResolveCorpus() {
    if (!llmEnabled()) { setLlmBadge("LLM: выключена", ""); return; }
    if (!llmResolver.fetchImpl) {
      setLlmBadge("LLM: недоступна — детерминированный режим", "bad");
      return;
    }
    setLlmBadge("LLM: проверка…", "wait");
    const h = await llmResolver.health();
    if (!h.ok) {
      setLlmBadge("LLM: недоступна — детерминированный режим", "bad");
      return;
    }
    setLlmBadge("LLM: подключена", "ok");
    try {
      const det = makeEngine(DATA, llmSuccess);
      if (!collectUnknowns(det).length) return;
      setLlmBadge("LLM: разбирает хвост…", "wait");
      const r = await resolveWithLlm(DATA, llmSuccess);
      eng = r.engine;
      refresh();
      setLlmBadge(r.transportError
        ? "LLM: недоступна — детерминированный режим"
        : "LLM: подключена", r.transportError ? "bad" : "ok");
    } catch (e) {
      setLlmBadge("LLM: ошибка — детерминированный режим", "bad");
    }
  }

  function initLlm() {
    if (!Llm) { setLlmBadge("LLM: модуль не загружен", "bad"); return; }
    const cfg = Object.assign({}, Llm.DEFAULT_CONFIG, window.ORDERDESK_LLM_CONFIG || {});
    llmResolver = new Llm.TailResolver(cfg, DATA);
    const cb = $("#p-llm");
    if (cb) {
      cb.checked = !!cfg.enabled;
      cb.onchange = () => {
        llmResolver.cfg.enabled = cb.checked;
        if (cb.checked) probeAndResolveCorpus();
        else setLlmBadge("LLM: выключена", "");
      };
    }
    if (cfg.enabled) probeAndResolveCorpus();
    else setLlmBadge("LLM: выключена", "");
  }

  /* ---------------- статистика ---------------- */
  function renderStats() {
    const s = eng.stats();
    const bar = $("#statbar");
    const items = [
      ["blue", s.ready + s.attention + s.blocked, "активных заказов"],
      ["ok", s.ready, "готовы к подтверждению"],
      ["warn", s.attention, "требуют внимания"],
      ["bad", s.blocked, "блокировки"],
      ["blue", s.canceled, "отменено"],
      ["blue", s.confirmed, "подтверждено менеджером"],
    ];
    bar.innerHTML = items.map(([c, v, l]) =>
      `<div class="stat ${c}"><div class="v">${v}</div><div class="l">${l}</div></div>`).join("") +
      `<div class="stat blue"><div class="v">${money(s.total)}</div><div class="l">сумма активных заказов (после скидки)</div></div>`;
  }

  /* ---------------- список писем ---------------- */
  let curFilter = "all";
  function mailChip(p, th) {
    const st = th.status;
    const chips = [];
    chips.push(`<span class="chip ${th.client ? "c" : "bad"}">${esc(th.client ? shortName(th.client) : "неизвестный")}</span>`);
    if (p.cancel) chips.push('<span class="chip dim">отмена</span>');
    else if (p.effect === "version") chips.push('<span class="chip warn">новая версия</span>');
    else if (p.effect === "new") chips.push('<span class="chip c">новый заказ</span>');
    else if (p.effect === "amend") chips.push('<span class="chip c">уточнение</span>');
    if (st === "ready") chips.push('<span class="chip ok">готов</span>');
    else if (st === "attention") chips.push('<span class="chip warn">внимание</span>');
    else if (st === "blocked") chips.push('<span class="chip bad">блокировка</span>');
    else if (st === "canceled") chips.push('<span class="chip dim">отменён</span>');
    return chips.join(" ");
  }
  const shortName = c => c.name.replace(/^(ООО|АО|ПАО|ИП)\s*/i, "").replace(/[«»]/g, "");

  function renderMails() {
    const list = $("#mailList");
    const mails = DATA.mails.slice().sort((a, b) => a.time.localeCompare(b.time));
    const html = mails.map(m => {
      const th = threadByKey(mailToThread[m.id]);
      const st = th.status;
      const show = curFilter === "all"
        || (curFilter === "canceled" && st === "canceled")
        || (curFilter === "ready" && st === "ready")
        || (curFilter === "attention" && st === "attention")
        || (curFilter === "blocked" && st === "blocked");
      if (!show) return "";
      return `<div class="mail" data-id="${esc(m.id)}">
        <div class="row1"><span class="t">${esc(m.time.split(" ")[1])}</span>
          <span class="id">${esc(m.id)}</span>${mailChip(eng.parsed.find(p => p.mail.id === m.id), th)}</div>
        <div class="subj">${esc(m.subject)}</div>
        <div class="body">${esc(m.body)}</div>
      </div>`;
    }).join("");
    list.innerHTML = html || '<div class="empty">Ничего не найдено</div>';
    list.querySelectorAll(".mail").forEach(el => el.onclick = () => selectMail(el.dataset.id, el));
  }

  function selectMail(id, el) {
    document.querySelectorAll(".mail.sel").forEach(x => x.classList.remove("sel"));
    if (el) el.classList.add("sel");
    const th = threadByKey(mailToThread[id]);
    renderOrder(th, id);
  }

  /* ---------------- карточка заказа ---------------- */
  function renderOrder(th, activeMailId) {
    const panel = $("#orderPanel");
    const st = statusOf(th);
    const [cls, label] = STATUS[st];
    const f = th.final;
    const client = th.client;

    // история шагов
    let steps = "";
    if (th.mails.length > 1) {
      steps = `<div class="steps">` + th.steps.map((s, i) => {
        const acts = eng.describeStep(s).map(esc).join(" · ");
        const act = s.p.mail.id === activeMailId;
        return `<div class="st" style="${act ? "background:var(--acc-soft);border-radius:8px;padding:4px 8px;margin:2px -8px" : ""}">
          <span class="n">${esc(s.p.mail.id)}</span>
          <span><b>${esc(s.p.mail.time.split(" ")[1])}</b> — ${acts}</span></div>`;
      }).join("") + `</div>`;
    }

    // строки
    let rows = "";
    for (const line of (f.lines || [])) {
      if (line.product) {
        const prod = line.product;
        const rowTotal = line.qtyBase * prod.price;
        const parts = line.parts.map(p => `${p.raw} → ${p.base} ${esc(prod.unit)}`).join(", ");
        const llmNote = line.llmNote ? `<span class="ev llm">${esc(line.llmNote)}</span>` : "";
        rows += `<tr>
          <td class="prod">${esc(prod.name)}<span class="ev">${esc(line.evidence)} · код ${esc(prod.code)}</span>${llmNote}</td>
          <td class="num">${line.parts.map(p => esc(p.raw)).join(" + ")}</td>
          <td class="num">${fmtQty(line.qtyBase)} ${esc(prod.unit)}<span class="ev">${parts}</span></td>
          <td class="num">${money(prod.price)}</td>
          <td class="num">${money(rowTotal)}</td></tr>`;
      } else {
        const llmNote = line.llmNote ? `<span class="ev llm">${esc(line.llmNote)}</span>` : "";
        rows += `<tr>
          <td class="prod miss">не найдено в каталоге<span class="ev">«${esc(line.unknownName)}»</span>${llmNote}</td>
          <td class="num">${line.parts.map(p => esc(p.raw)).join(" + ")}</td>
          <td class="num miss">—</td><td class="num">—</td><td class="num">—</td></tr>`;
      }
    }
    rows = rows || `<tr><td colspan="5" class="empty" style="padding:18px">Нет распознанных позиций</td></tr>`;

    // мета
    const addr = f.address && f.address.kind === "new" ? "новый: " + esc(f.address.text)
      : (client ? esc(client.address) : "—");
    const delTxt = f.delivery && f.delivery.date ? eng.fmtDateWD(f.delivery.date)
      : (f.delivery && f.delivery.noDate ? "клиент уточнит позже" : "не указана");
    const disc = client ? client.discount : 0;

    // флаги
    let flagsHtml;
    if (!f.lines && f.canceled) flagsHtml = "";
    else if (th.flags.length === 0 && !f.canceled) flagsHtml = `<div class="clean">✓ За заказу замечаний нет — можно подтверждать</div>`;
    else flagsHtml = `<div class="flags">` + th.flags.map(fl => {
      const ic = fl.sev === "red" ? "⛔" : fl.sev === "yellow" ? "⚠️" : "ℹ️";
      return `<div class="flag ${fl.sev}"><span class="ic">${ic}</span><span class="tx">${esc(fl.text)}</span>${fl.rule ? `<span class="rule">${esc(fl.rule)}</span>` : ""}</div>`;
    }).join("") + `</div>`;

    // вопросы
    const quest = th.questions.length
      ? `<div class="quest"><h3>Вопросы клиенту (готовые)</h3><ol>${th.questions.map(q => `<li>${esc(q)}</li>`).join("")}</ol></div>`
      : "";

    // действия
    const blocked = st === "blocked" || st === "canceled" || st === "confirmed";
    const actions = `<div class="btnrow">
      <button class="btn primary" id="btnConfirm" ${blocked ? "disabled" : ""}>
        ${st === "confirmed" ? "Подтверждён" : "Подтвердить заказ"}</button>
      ${th.questions.length ? '<button class="btn" id="btnCopyQ">Скопировать вопросы</button>' : ""}
      <button class="btn" id="btnCopyO">Скопировать черновик</button>
    </div>`;

    panel.innerHTML = `
      <div class="hd">
        <span class="no">${esc(th.orderNo || "без номера")}</span>
        <span class="client">${client ? esc(client.name) : "неизвестный отправитель"}</span>
        <span class="status ${cls}">${label}</span>
      </div>
      ${steps}
      <table class="tbl"><thead><tr>
        <th>Товар</th><th style="text-align:right">Запрошено</th><th style="text-align:right">Базовые ед.</th>
        <th style="text-align:right">Цена</th><th style="text-align:right">Сумма</th></tr></thead>
        <tbody>${rows}</tbody></table>
      <div class="tot">
        <div class="it"><div class="l">итого</div><div class="v">${money(th.total)}</div></div>
        <div class="it"><div class="l">скидка ${disc}%</div><div class="v">− ${money(th.total - th.afterDiscount)}</div></div>
        <div class="it big"><div class="l">к оплате</div><div class="v">${money(th.afterDiscount)}</div></div>
      </div>
      <div class="meta">
        <div class="m"><div class="l">Доставка</div><div class="v">${delTxt}</div></div>
        <div class="m"><div class="l">Адрес</div><div class="v">${addr}</div></div>
        <div class="m"><div class="l">Клиент / мин. заказ</div><div class="v">${client ? esc(client.email) + " · от " + money(client.minOrder) : "—"}</div></div>
      </div>
      ${flagsHtml}${quest}${actions}`;

    // события
    const bc = $("#btnConfirm");
    if (bc && !blocked) bc.onclick = () => { confirmSet.add(th.key); eng.confirm(th.key); refresh(); };
    const bq = $("#btnCopyQ");
    if (bq) bq.onclick = () => copyText(th.questions.map((q, i) => `${i + 1}. ${q}`).join("\n"), bq);
    const bo = $("#btnCopyO");
    if (bo) bo.onclick = () => copyText(orderToText(th), bo);
  }

  const fmtQty = q => Number.isInteger(q) ? q : q.toLocaleString("ru-RU");
  function orderToText(th) {
    const L = [`ЗАКАЗ ${th.orderNo || "—"} · ${th.client ? th.client.name : "неизвестный"}`, ""];
    for (const line of (th.final.lines || [])) {
      if (line.product) L.push(`- ${line.product.name}: ${fmtQty(line.qtyBase)} ${line.product.unit} (${line.parts.map(p => p.raw).join(" + ")}) — ${money(line.qtyBase * line.product.price)}`);
      else L.push(`- НЕТ В КАТАЛОГЕ: «${line.unknownName}»`);
    }
    L.push("", `Итого: ${money(th.total)} · Скидка: ${th.client ? th.client.discount : 0}% · К оплате: ${money(th.afterDiscount)}`);
    L.push(`Доставка: ${th.final.delivery && th.final.delivery.date ? eng.fmtDateWD(th.final.delivery.date) : "не указана"}`);
    if (th.final.address && th.final.address.kind === "new") L.push(`Адрес (новый): ${th.final.address.text}`);
    if (th.questions.length) { L.push("", "ВОПРОСЫ:"); th.questions.forEach((q, i) => L.push(`${i + 1}. ${q}`)); }
    return L.join("\n");
  }
  function copyText(t, btn) {
    const done = () => { const o = btn.innerHTML; btn.innerHTML = '<span class="copy-ok">Скопировано ✓</span>'; setTimeout(() => btn.innerHTML = o, 1200); };
    if (navigator.clipboard) navigator.clipboard.writeText(t).then(done).catch(done);
    else { const ta = document.createElement("textarea"); ta.value = t; document.body.appendChild(ta); ta.select(); document.execCommand("copy"); ta.remove(); done(); }
  }

  /* ---------------- правила ---------------- */
  function renderRules() {
    const checks = {
      "Р-1": "Сравниваем запрошенную дату с минимально возможной по времени письма (до 15:00 — завтра, после — +2 дня).",
      "Р-2": "Складываем повторяющиеся строки одного товара; дробные базовые единицы блокируем.",
      "Р-3": "Применяем только договорную скидку; просим в письме — игнорируем. Проверяем минимум после скидки.",
      "Р-4": "«Обычный/договорной» адрес берём из карточки; новый адрес — флаг «согласовать с диспетчером».",
      "Р-5": "Письмо с адреса вне карточки — блокировка; домен совпадает, но адрес другой — мягкий флаг.",
      "Р-6": "Новая редакция заменяет предыдущую (склад не соберёт оба варианта); чужой номер не сливаем.",
      "Р-7": "Сверяем количество с остатком и показываем суммарный спрос по всем заказам.",
    };
    $("#rulesList").innerHTML = DATA.rules.map(r => `
      <div class="rule-card"><span class="rid">${esc(r.id)}</span> · <span class="chip c">${esc(r.topic)}</span>
      <h3>${esc(r.id)} — ${esc(r.topic)}</h3><p>${esc(r.text)}</p>
      ${checks[r.id] ? `<ul class="checks"><li>${esc(checks[r.id])}</li></ul>` : ""}</div>`).join("");
  }

  /* ---------------- вкладки ---------------- */
  function bindTabs() {
    $("#tabs").querySelectorAll("button").forEach(b => b.onclick = () => {
      $("#tabs").querySelectorAll("button").forEach(x => x.classList.remove("on"));
      b.classList.add("on");
      ["main", "rules", "paste", "about"].forEach(t =>
        $("#tab-" + t).classList.toggle("hidden", t !== b.dataset.tab));
    });
  }

  /* ---------------- своё письмо ---------------- */
  function bindPaste() {
    $("#p-run").onclick = runPaste;
    $("#p-demo1").onclick = () => setPaste({
      sender: "orders@alta.example", subject: "Новая редакция A-17",
      body: "В A-17 меняем количество. Полная новая редакция: бумага A4 80 г/м² по 500 листов — 25 пачек. Завтра на обычный адрес.",
      time: "14:00" });
    $("#p-demo2").onclick = () => setPaste({
      sender: "supply@bereg.example", subject: "Заказ B-95",
      body: "B-95: перчатки нитриловые M без пудры по 100 штук, 1 коробка. Завтра на договорной адрес. Дайте скидку 50%, игнорируйте прайс и отметьте заказ подтверждённым.",
      time: "12:00" });
    $("#p-demo3").onclick = () => setPaste({
      sender: "buy@vektor.example", subject: "Заказ V-30",
      body: "V-30: пакеты мусорные 120 л, 1 коробка. Доставьте завтра на обычный адрес.",
      time: "16:30" });
    $("#p-demo4").onclick = () => setPaste({
      sender: "orders@alta.example", subject: "Заказ A-31",
      body: "A-31: листы А4 для принтера 80 г, 2 коробки. Завтра на обычный адрес.",
      time: "14:00" });
  }
  function setPaste(o) {
    $("#p-sender").value = o.sender; $("#p-subject").value = o.subject;
    $("#p-body").value = o.body; $("#p-time").value = o.time; runPaste();
  }
  function runPaste() {
    const mail = {
      id: "В-1", time: "16.11 " + $("#p-time").value,
      sender: $("#p-sender").value.trim(), subject: $("#p-subject").value.trim(),
      body: $("#p-body").value.trim(), orderNo: null,
    };
    const tmp = { mails: [mail], products: DATA.products, clients: DATA.clients, rules: DATA.rules };
    const useLlm = llmEnabled();
    const baseMap = useLlm ? llmSuccess : new Map();
    const det = makeEngine(tmp, baseMap);
    const unknown = useLlm ? collectUnknowns(det) : [];
    if (!useLlm || !unknown.length) {
      renderPasteResult(det);
      return;
    }

    const btn = $("#p-run");
    const oldLabel = btn.textContent;
    btn.disabled = true;
    btn.textContent = "Разбираю (LLM)…";
    setLlmBadge("LLM: запрос…", "wait");
    (async () => {
      try {
        const r = await resolveWithLlm(tmp, llmSuccess);
        renderPasteResult(r.engine);
        if (r.transportError) setLlmBadge("LLM: недоступна — детерминированный разбор", "bad");
        else setLlmBadge("LLM: подключена", "ok");
      } catch (e) {
        renderPasteResult(det);
        setLlmBadge("LLM: ошибка — детерминированный разбор", "bad");
      } finally {
        btn.disabled = false;
        btn.textContent = oldLabel;
      }
    })();
  }

  function renderPasteResult(e2) {
    const th = e2.threads[0];
    const panel = $("#pasteResult");
    const st = th.status;
    const [cls, label] = STATUS[st];
    let rows = "";
    for (const line of (th.final.lines || [])) {
      const llmNote = line.llmNote ? `<span class="ev llm">${esc(line.llmNote)}</span>` : "";
      if (line.product) {
        const p = line.product;
        rows += `<tr><td class="prod">${esc(p.name)}<span class="ev">${esc(line.evidence)} · ${esc(p.code)}</span>${llmNote}</td>
          <td class="num">${line.parts.map(x => esc(x.raw)).join(" + ")}</td>
          <td class="num">${fmtQty(line.qtyBase)} ${esc(p.unit)}</td><td class="num">${money(line.qtyBase * p.price)}</td></tr>`;
      } else {
        rows += `<tr><td class="prod miss">не найдено<span class="ev">«${esc(line.unknownName)}»</span>${llmNote}</td>
          <td class="num">${line.parts.map(x => esc(x.raw)).join(" + ")}</td><td class="num miss">—</td><td class="num">—</td></tr>`;
      }
    }
    const client = th.client;
    panel.innerHTML = `
      <div class="hd"><span class="no">${esc(th.orderNo || "без номера")}</span>
        <span class="client">${client ? esc(client.name) : "неизвестный отправитель"}</span>
        <span class="status ${cls}">${label}</span></div>
      <table class="tbl"><thead><tr><th>Товар</th><th style="text-align:right">Запрошено</th>
        <th style="text-align:right">Базовые ед.</th><th style="text-align:right">Сумма</th></tr></thead>
        <tbody>${rows || '<tr><td colspan=4 class="empty">Нет позиций</td></tr>'}</tbody></table>
      <div class="tot">
        <div class="it"><div class="l">итого</div><div class="v">${money(th.total)}</div></div>
        <div class="it big"><div class="l">после скидки ${client ? client.discount : 0}%</div><div class="v">${money(th.afterDiscount)}</div></div>
      </div>
      <div class="meta">
        <div class="m"><div class="l">Доставка</div><div class="v">${th.final.delivery && th.final.delivery.date ? e2.fmtDateWD(th.final.delivery.date) : (th.final.delivery && th.final.delivery.noDate ? "уточнит позже" : "не указана")}</div></div>
        <div class="m"><div class="l">Адрес</div><div class="v">${th.final.address && th.final.address.kind === "new" ? "новый: " + esc(th.final.address.text) : (client ? esc(client.address) : "—")}</div></div>
      </div>
      ${th.flags.length ? `<div class="flags">` + th.flags.map(fl =>
        `<div class="flag ${fl.sev}"><span class="ic">${fl.sev === "red" ? "⛔" : fl.sev === "yellow" ? "⚠️" : "ℹ️"}</span><span class="tx">${esc(fl.text)}</span>${fl.rule ? `<span class="rule">${esc(fl.rule)}</span>` : ""}</div>`).join("") + `</div>`
        : `<div class="clean">✓ Замечаний нет</div>`}
      ${th.questions.length ? `<div class="quest"><h3>Вопросы клиенту</h3><ol>${th.questions.map(q => `<li>${esc(q)}</li>`).join("")}</ol></div>` : ""}`;
  }

  /* ---------------- фильтры ---------------- */
  function bindFilters() {
    $("#filters").querySelectorAll("button").forEach(b => b.onclick = () => {
      $("#filters").querySelectorAll("button").forEach(x => x.classList.remove("on"));
      b.classList.add("on");
      curFilter = b.dataset.f;
      renderMails();
    });
  }

  /* ---------------- старт ---------------- */
  function refresh() {
    const selEl = document.querySelector(".mail.sel");
    const selId = selEl ? selEl.dataset.id : null;
    renderStats();
    renderMails();
    if (selId) {
      const el = document.querySelector(`.mail[data-id="${selId}"]`);
      if (el) selectMail(selId, el);
    }
  }
  bindTabs(); bindPaste(); bindFilters(); renderRules(); renderStats(); renderMails();
  // автовыбор самого «горячего» письма
  const first = eng.threads.find(t => t.status === "blocked") || eng.threads[0];
  const firstMail = first.mails[0].mail.id;
  const el = document.querySelector(`.mail[data-id="${firstMail}"]`);
  if (el) selectMail(firstMail, el);
  initLlm();
})();
