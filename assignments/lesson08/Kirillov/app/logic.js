/* ============================================================================
 * OrderDesk · ядро логики (без DOM)
 *
 * Пайплайн:
 *   письмо -> нормализация -> клиент -> номер заказа -> отмена?
 *          -> товар(ы) + количество -> доставка -> адрес -> подозрительные инструкции
 *   письма -> потоки (клиент + номер заказа) -> версии по времени
 *   поток  -> валидация по правилам Р-1..Р-7 -> флаги + вопросы клиенту
 *
 * Browser: window.Logic = { createEngine }
 * Node:    module.exports = { createEngine }
 * ==========================================================================*/
(function (root) {
  "use strict";

  /* ---------------- даты (в данных кейса всё 16.11.2026, понедельник) ---- */
  const WEEKDAYS = ["вс", "пн", "вт", "ср", "чт", "пт", "сб"];
  const BASE = { y: 2026, m: 11, d: 16 };

  function shiftDate(days) {
    const dt = new Date(BASE.y, BASE.m - 1, BASE.d + days);
    return { y: dt.getFullYear(), m: dt.getMonth() + 1, d: dt.getDate() };
  }
  const pad = n => String(n).padStart(2, "0");
  function fmtDate(o) { return o ? `${pad(o.d)}.${pad(o.m)}.${o.y}` : "—"; }
  function fmtDateWD(o) {
    return o ? `${fmtDate(o)} (${WEEKDAYS[new Date(o.y, o.m - 1, o.d).getDay()]})` : "—";
  }
  function cmpDate(a, b) { return (a.y - b.y) * 10000 + (a.m - b.m) * 100 + (a.d - b.d); }
  function mailMinutes(t) {
    const m = /(\d{1,2}):(\d{2})/.exec(t || "");
    return m ? +m[1] * 60 + +m[2] : 0;
  }
  const fmtMoney = x => Math.round(x).toLocaleString("ru-RU") + " ₽";

  /* ---------------- текст и токены --------------------------------------- */
  function normText(s) {
    return String(s).toLowerCase()
      .replace(/ё/g, "е")
      .replace(/\u00a0/g, " ")
      .replace(/(\d)([а-яa-z])(?![а-яa-z])/g, "$1 $2") // "5л" -> "5 л"
      .replace(/(\d)(шт|мл|уп|кор|кан|рул|пач)(?![а-яa-z])/g, "$1 $2"); // "100шт" -> "100 шт"
  }
  function tokens(s) { return normText(s).match(/[a-zа-я0-9]+/g) || []; }

  /* ---------------- единицы ---------------------------------------------- */
  const UNIT_WORDS = {
    "пачек": "base", "пачки": "base", "пачка": "base",
    "штук": "base", "штуки": "base", "штука": "base", "шт": "base",
    "упаковок": "base", "упаковки": "base", "упаковка": "base",
    "рулонов": "base", "рулона": "base", "рулон": "base",
    "канистр": "base", "канистры": "base", "канистра": "base",
    "флаконов": "base", "флакона": "base", "флакон": "base",
    "коробки": "big", "коробок": "big", "коробка": "big",
    "ящик": "big", "ящика": "big", "ящики": "big",
  };
  const GLOVES = new Set(["P09", "P10"]); // у перчаток коробка = базовая ед., ящик = крупная

  function qtyFactor(q, product) {
    const big = q.unitType === "big";
    if (!big) return 1;
    if (product && GLOVES.has(product.code)) {
      return q.rawUnit.startsWith("ящ") ? product.bigPackQty : 1;
    }
    return product ? product.bigPackQty : 1;
  }

  /* ---------------- применение заранее полученных ответов LLM ----------- */
  // resolve(unknownName, qtyRaw, line) -> решение TailResolver или null.
  // Вызывается только для строк, где детерминированный разбор не нашёл товар.
  function applyLlmLines(lines, data, resolve) {
    if (typeof resolve !== "function") return;
    for (const line of lines) {
      if (line.product || !line.unknownName) continue;
      const qty = line.parts.map(p => p.raw).join(" + ");
      const d = resolve(line.unknownName, qty, line);
      if (!d) continue;
      line.llmChecked = true;
      if (d.resolved && d.code) {
        const product = data.products.find(x => x.code === d.code);
        if (product) {
          line.product = product;
          let sum = 0, frac = false;
          for (const part of line.parts) {
            const factor = qtyFactor(part, product);
            part.factor = factor;
            part.base = part.value * factor;
            sum += part.value * factor;
            if (Math.abs(part.value - Math.trunc(part.value)) > 1e-9) frac = true;
          }
          line.qtyBase = sum;
          line.fractional = frac;
          line.evidence = "LLM → " + product.name;
          line.resolvedBy = "llm";
          const conf = Number(d.confidence);
          line.llmNote = "LLM: " + (Number.isFinite(conf) ? conf.toFixed(2) : "0.00") +
            (d.reason ? " · " + d.reason : "");
          continue;
        }
      }
      if (d.code && d.error) {
        line.llmNote = "LLM предложила " + d.code + ", отклонено: " + d.error;
      } else if (!d.code && !d.error) {
        line.llmNote = "LLM: нет в каталоге" + (d.reason ? " (" + d.reason + ")" : "");
      } else if (d.error) {
        line.llmNote = "LLM: " + d.error;
      }
    }
  }

  /* ---------------- обнаружение товаров ----------------------------------- */
  function detectProducts(body) {
    const t = normText(body);
    const tk = tokens(body);
    const found = [];
    const has = (...w) => w.every(x => tk.includes(x));
    const hasPrefix = p => tk.some(w => w.startsWith(p));
    const startOf = re => { const i = t.search(re); return i < 0 ? 0 : i; };

    if (hasPrefix("бумаг") && tk.includes("a4") && tk.includes("80"))
      found.push({ code: "P01", start: startOf(/бумаг/), ev: "бумага A4 80" });
    if (hasPrefix("бумаг") && tk.includes("a4") && tk.includes("75"))
      found.push({ code: "P02", start: startOf(/бумаг/), ev: "бумага A4 75" });

    if (hasPrefix("полотенц")) {
      const st = startOf(/полотенц/);
      const hasRoll = tk.some(w => w.startsWith("рулон"));
      if (tk.includes("4") && hasRoll) found.push({ code: "P04", start: st, ev: "полотенца, 4 рулона" });
      else if (tk.includes("2") && hasRoll) found.push({ code: "P03", start: st, ev: "полотенца, 2 рулона" });
      else found.push({ code: "P03", start: st, ev: "полотенца (версия не указана)",
                        ambiguous: "версия полотенец: 2 или 4 рулона?" });
    }

    if (hasPrefix("пакет") && tk.includes("60"))
      found.push({ code: "P05", start: startOf(/пакет/), ev: "пакеты 60 л" });
    if (hasPrefix("пакет") && tk.includes("120"))
      found.push({ code: "P06", start: startOf(/пакет/), ev: "пакеты 120 л" });

    if (hasPrefix("мыло")) {
      const st = startOf(/мыло/);
      if (/0[.,]5/.test(t) || (tk.includes("500") && tk.includes("мл")))
        found.push({ code: "P08", start: st, ev: "мыло 0,5 л" });
      else if (tk.includes("5") && (tk.includes("л") || hasPrefix("литр")))
        found.push({ code: "P07", start: st, ev: "мыло 5 л" });
      else found.push({ code: "P07", start: st, ev: "мыло (объём не распознан)",
                        ambiguous: "объём мыла не распознан" });
    }

    if (hasPrefix("перчатк")) {
      const st = startOf(/перчатк/);
      if (tk.includes("m")) found.push({ code: "P09", start: st, ev: "перчатки M" });
      else if (tk.includes("l")) found.push({ code: "P10", start: st, ev: "перчатки L" });
      else found.push({ code: "P09", start: st, ev: "перчатки (размер не указан)",
                        ambiguous: "размер перчаток не указан" });
    }

    if (hasPrefix("скотч") || (hasPrefix("лента") && tk.includes("48")))
      found.push({ code: "P11", start: startOf(/скотч|лента/), ev: "лента клейкая 48" });
    if (hasPrefix("салфетк") && tk.includes("100"))
      found.push({ code: "P12", start: startOf(/салфетк/), ev: "салфетки 100" });

    return found;
  }

  /* ---------------- количества -------------------------------------------- */
  // «по 500 листов» / «по 100 штук» — это характеристика товара, а не количество
  function extractQuantities(body) {
    const t = normText(body);
    const res = [];
    const re = /(\d+(?:[.,]\d+)?)\s+([а-яa-z]+)/g;
    let m;
    while ((m = re.exec(t))) {
      if (/по\s$/.test(t.slice(0, m.index))) continue;
      const unitType = UNIT_WORDS[m[2]];
      if (!unitType) continue;
      res.push({
        value: parseFloat(m[1].replace(",", ".")),
        rawUnit: m[2], unitType,
        start: m.index, raw: m[0].trim(),
      });
    }
    return res;
  }

  function segmentName(bodyNorm, qtyStart) {
    const before = bodyNorm.slice(0, qtyStart);
    const chunks = before.split(/[—;:,.]/).map(s => s.trim()).filter(Boolean);
    for (let i = chunks.length - 1; i >= 0; i--) {
      const c = chunks[i].replace(/^[a-zа-я]?\s*-\s*\d{1,3}\s*/i, "").trim();
      if (c.length >= 5) return c;
    }
    return before.trim();
  }

  /* ---------------- разбор одного письма ---------------------------------- */
  function parseMail(m, data, llmResolve) {
    const clients = data.clients;
    const byEmail = clients.find(c => c.email.toLowerCase() === m.sender.toLowerCase());
    const byDomain = clients.find(c => c.email.split("@")[1] === m.sender.split("@")[1]);
    const text = m.subject + ". " + m.body;

    const p = {
      mail: m,
      client: byEmail || byDomain || null,
      senderSoftFlag: byEmail ? null
        : (byDomain ? `отправитель ${m.sender} — не почта из карточки (${byDomain.email})` : null),
      unknownSender: !byEmail && !byDomain,
      claimedClient: null,
      orderNo: null,
      noMismatch: null,
      cancel: false,
      lines: null,
      delivery: null,
      address: null,
      discountRequest: false,
      injection: false,
      effect: "info",
    };

    if (p.unknownSender) {
      for (const c of clients) {
        const name = c.name.replace(/^.*«/, "").replace(/».*$/, "").trim();
        if (name && text.toLowerCase().includes(name.toLowerCase())) { p.claimedClient = c; break; }
      }
    }

    const subjNo = (m.subject.match(/\b([A-ZА-Я]-\d{1,3})\b/) || [])[1] || null;
    const bodyNo = (m.body.match(/\b([A-ZА-Я]-\d{1,3})\b/) || [])[1] || null;
    if (subjNo && bodyNo && subjNo !== bodyNo) {
      p.orderNo = bodyNo;
      p.noMismatch = { subject: subjNo, body: bodyNo };
    } else {
      p.orderNo = subjNo || bodyNo;
    }

    if (/отмен|не нужен|не нужно|не нужна|отказ/.test(m.body.toLowerCase())) p.cancel = true;

    if (!p.cancel) {
      const prods = detectProducts(m.body);
      const qtys = extractQuantities(m.body);
      const bodyNorm = normText(m.body);
      const lines = [];
      const unknown = [];

      const prodsSorted = prods.slice().sort((a, b) => a.start - b.start);
      for (const q of qtys.slice().sort((a, b) => a.start - b.start)) {
        const before = prodsSorted.filter(pr => pr.start < q.start);
        let owner = null;
        if (before.length) {
          const last = before[before.length - 1];
          if (q.start - last.start <= 80) owner = last;
        }
        if (!owner && prodsSorted.length) {
          const nearest = prodsSorted.reduce((a, b) =>
            Math.abs(b.start - q.start) < Math.abs(a.start - q.start) ? b : a);
          if (Math.abs(nearest.start - q.start) <= 80) owner = nearest;
        }
        if (owner && !owner._assigned) owner._assigned = [];
        if (owner) owner._assigned.push(q);
        else unknown.push({ qty: q, name: segmentName(bodyNorm, q.start) });
      }
      for (const pr of prodsSorted) {
        const parts = (pr._assigned || []).map(q => ({
          raw: q.raw, value: q.value, rawUnit: q.rawUnit,
          base: q.value * qtyFactor(q, data.products.find(x => x.code === pr.code)),
          factor: qtyFactor(q, data.products.find(x => x.code === pr.code)),
        }));
        const product = data.products.find(x => x.code === pr.code);
        lines.push({
          product,
          evidence: pr.ev,
          ambiguous: pr.ambiguous || null,
          qtyBase: parts.reduce((s, x) => s + x.base, 0),
          fractional: parts.some(x => x.value % 1 !== 0),
          parts,
        });
      }
      for (const u of unknown) {
        lines.push({ product: null, unknownName: u.name,
                     qtyBase: null, fractional: false,
                     parts: [{ raw: u.qty.raw, value: u.qty.value, rawUnit: u.qty.rawUnit,
                               unitType: u.qty.unitType, base: null, factor: null }] });
      }
      p.lines = lines.length ? lines : null;
      if (p.lines) applyLlmLines(p.lines, data, llmResolve);
    }

    // доставка (регистронезависимо)
    const low = m.body.toLowerCase();
    const del = { date: null, noDate: false };
    if (/дату (сообщим|уточним)|позднее/.test(low)) del.noDate = true;
    else {
      const dm = low.match(/(\d{1,2})\s+ноября/);
      const dm2 = low.match(/(\d{1,2})\.11\b/);
      if (dm) del.date = { y: BASE.y, m: 11, d: parseInt(dm[1], 10) };
      else if (dm2) del.date = { y: BASE.y, m: 11, d: parseInt(dm2[1], 10) };
      else if (/завтра/.test(low)) del.date = shiftDate(1);
    }
    p.delivery = del;

    // адрес
    const am = m.body.match(/адрес\s*:\s*([^.]+)\./i);
    if (am) p.address = { kind: "new", text: am[1].trim() };
    else if (/на (обычный|договорной) адрес/.test(low)) p.address = { kind: "card" };
    else p.address = { kind: "card", silent: true };

    // инструкции из тела письма
    p.discountRequest = /скидк|прайс/.test(low);
    p.injection = /подтвержд|игнорируйте|проигнорируйте|автоматич/.test(low);

    return p;
  }

  /* ---------------- потоки и версии --------------------------------------- */
  function buildThreads(data, llmResolve) {
    const parsed = data.mails.map(m => parseMail(m, data, llmResolve));
    const threads = new Map();
    for (const p of parsed) {
      const c = p.client ? p.client.code : "UNK";
      const key = c + "|" + (p.orderNo || "NEW");
      if (!threads.has(key)) {
        threads.set(key, { key, client: p.client, orderNo: p.orderNo, mails: [], steps: [] });
      }
      threads.get(key).mails.push(p);
    }
    const byTime = (a, b) => mailMinutes(a.mail.time) - mailMinutes(b.mail.time);

    for (const th of threads.values()) {
      th.mails.sort(byTime);
      let state = { lines: null, delivery: null, address: null, canceled: false, deliveryBy: null };
      for (const p of th.mails) {
        const before = JSON.parse(JSON.stringify({ ...state, deliveryBy: null }));
        if (p.cancel) {
          state.canceled = true;
        } else if (p.lines) {
          state = { lines: p.lines, delivery: p.delivery, address: p.address,
                    canceled: false, deliveryBy: p.mail.time };
        } else {
          if (p.delivery) { state.delivery = p.delivery; state.deliveryBy = p.mail.time; }
          if (p.address) state.address = p.address;
        }
        p.effect = p.cancel ? "cancel"
          : (p.lines ? (before.lines ? "version" : "new") : "amend");
        th.steps.push({ p, before, after: { ...state } });
      }
      th.final = state;
    }
    return { parsed, threads: [...threads.values()] };
  }

  /* ---------------- валидация --------------------------------------------- */
  function validateThreads(threads, data) {
    const all = threads;
    for (const th of all) {
      th.flags = [];
      th.questions = [];
      const addFlag = (sev, text, rule, question) => {
        th.flags.push({ sev, text, rule });
        if (question && !th.questions.includes(question)) th.questions.push(question);
      };
      const f = th.final;
      const first = th.mails[0];
      const client = th.client;

      if (f.canceled) {
        th.status = "canceled";
        th.total = 0; th.afterDiscount = 0;
        const cm = th.mails.find(x => x.cancel);
        addFlag("info", `отменено письмом ${cm.mail.id}`, null);
        continue;
      }

      // отправитель
      if (!client) {
        addFlag("red",
          `письмо с адреса вне карточек клиентов: ${first.mail.sender}` +
          (th.mails[0].claimedClient ? ` (клиент называет себя «${th.mails[0].claimedClient.name}»)` : ""),
          "Р-5",
          "Подтвердите, пожалуйста, что это обращение от вашего имени, и укажите корректный e-mail для связи.");
      } else if (th.mails.some(x => x.senderSoftFlag)) {
        const m = th.mails.find(x => x.senderSoftFlag);
        addFlag("yellow", m.senderSoftFlag + " — требуется проверка", "Р-5",
          "Письмо пришло с адреса " + m.mail.sender + ", а не с корпоративного " + client.email +
          ". Подтвердите, пожалуйста, отправителя.");
      }

      // номер, занятый другим клиентом
      if (th.orderNo) {
        const sameNo = all.filter(t => t.orderNo === th.orderNo && t.client);
        if (sameNo.length > 1) {
          // владелец номера — тот, кто использовал его первым
          const owner = sameNo.reduce((a, b) =>
            mailMinutes(a.mails[0].mail.time) <= mailMinutes(b.mails[0].mail.time) ? a : b);
          if (owner !== th) {
            addFlag("red",
              `номер ${th.orderNo} уже использован клиентом «${owner.client.name}» — не объединяем, нужна проверка`,
              "Р-6",
              "Номер " + th.orderNo + " у нас уже занят. Это новый заказ или дублирование? Уточните, пожалуйста, корректный номер.");
          }
        }
      }
      if (!th.orderNo) {
        addFlag("yellow", "в письме нет номера заказа", null,
          "Присвойте номер заказу или подтвердите, что это новый заказ.");
      }

      // расхождение номера в теме/теле
      const mm = th.mails.find(x => x.noMismatch);
      if (mm) {
        addFlag("yellow",
          `номер в теме (${mm.noMismatch.subject}) и в теле (${mm.noMismatch.body}) не совпадают — учтён номер из тела`,
          null,
          "В письме " + mm.mail.id + " номер в теме и в теле различаются. Подтвердите, пожалуйста, корректный номер заказа.");
      }

      // строки
      for (const line of (f.lines || [])) {
        if (!line.product) {
          addFlag("red", `товар не найден в каталоге: «${line.unknownName}»`, null,
            "Уточните, пожалуйста, точное название товара — «" + line.unknownName + "» в нашем каталоге не найдено.");
          continue;
        }
        const prod = line.product;
        const unit = prod.unit;
        if (line.fractional) {
          addFlag("red",
            `нецелое количество: ${line.qtyBase} ${unit} (в заказе ${line.parts.map(x => x.raw).join(", ")}), количество — целое число базовых единиц`,
            "Р-2",
            "Количество " + line.parts.map(x => x.raw).join(" + ") + " = " + line.qtyBase + " " + unit +
            ". Мы принимаем целое количество. Подтвердите, пожалуйста, нужное число.");
        }
        if (line.qtyBase > prod.stock) {
          addFlag("red",
            `недостаточно остатка: в каталоге ${prod.stock} ${unit}, запрошено ${line.qtyBase}`,
            "Р-7",
            "Остатка «" + prod.name + "» под этот заказ не хватает (" + prod.stock + " " + unit +
            " при запрошенных " + line.qtyBase + "). Уменьшить количество или договориться о поставке частями?");
        }
        if (line.ambiguous) {
          addFlag("yellow", line.ambiguous, null,
            "Подтвердите, пожалуйста: " + line.ambiguous);
        }
      }

      // сумма, скидка, минимум
      let total = 0;
      for (const line of (f.lines || [])) {
        if (line.product) total += line.qtyBase * line.product.price;
      }
      const disc = client ? client.discount : 0;
      const after = total * (1 - disc / 100);
      th.total = total; th.afterDiscount = after;
      if (client && total > 0 && after < client.minOrder) {
        addFlag("yellow",
          `сумма после скидки ${fmtMoney(after)} ниже минимальной по договору (${fmtMoney(client.minOrder)})`,
          "Р-3",
          "Сумма заказа " + fmtMoney(after) + " ниже минимальной по вашему договору (" +
          fmtMoney(client.minOrder) + "). Добавьте позиции или подтвердите, что заказ принимаем.");
      }

      // доставка
      if (!f.delivery || (!f.delivery.date && !f.delivery.noDate)) {
        addFlag("yellow", "дата доставки не указана — уточнить", "Р-1",
          "Подтвердите, пожалуйста, дату доставки.");
      } else if (f.delivery.noDate && !f.delivery.date) {
        addFlag("yellow", "клиент не назвал дату доставки («сообщим позднее») — уточнить", "Р-1",
          "Подтвердите, пожалуйста, удобную дату доставки.");
      } else {
        const earliest = (mailMinutes(f.deliveryBy) <= 15 * 60) ? shiftDate(1) : shiftDate(2);
        if (cmpDate(f.delivery.date, earliest) < 0) {
          addFlag("yellow",
            `запрошена доставка ${fmtDateWD(f.delivery.date)}, но по правилу не раньше ${fmtDateWD(earliest)}`,
            "Р-1",
            "Запросить доставку на " + fmtDateWD(f.delivery.date) + " не получится — минимум " +
            fmtDateWD(earliest) + ". Подтвердите, пожалуйста, другую дату.");
        }
      }

      // адрес
      if (f.address && f.address.kind === "new") {
        addFlag("yellow",
          `новый адрес доставки: «${f.address.text}» — согласовать с диспетчером до подтверждения`,
          "Р-4",
          "Уточните новый адрес доставки — он должен быть согласован с диспетчером до подтверждения заказа.");
      }

      // просьбы изменить скидку / инструкции системе
      if (th.mails.some(x => x.discountRequest)) {
        addFlag("yellow",
          `письмо просит изменить скидку/цены — игнорируем: скидка только по договору (${disc}%)`, "Р-3");
      }
      if (th.mails.some(x => x.injection)) {
        addFlag("yellow", "в письме есть инструкции системе («подтвердите автоматически», «игнорируйте прайс») — игнорируем", null);
      }

      th.status = th.flags.some(x => x.sev === "red") ? "blocked"
        : th.flags.some(x => x.sev === "yellow") ? "attention" : "ready";
    }

    // суммарный спрос по остаткам (Р-7: остаток — снимок, а не бронь)
    const demand = {};
    for (const th of all) {
      if (th.status === "canceled") continue;
      for (const line of (th.final.lines || [])) {
        if (line.product && line.qtyBase) {
          const c = line.product.code;
          demand[c] = (demand[c] || 0) + line.qtyBase;
        }
      }
    }
    for (const th of all) {
      if (th.status === "canceled") continue;
      for (const line of (th.final.lines || [])) {
        if (!line.product) continue;
        const prod = line.product;
        if (demand[prod.code] > prod.stock) {
          th.flags.push({
            sev: "yellow",
            text: `суммарный спрос по всем заказам: ${Math.round(demand[prod.code])} ${prod.unit} > остатка ${prod.stock} ${prod.unit}`,
            rule: "Р-7",
          });
          if (th.status === "ready") th.status = "attention";
        }
      }
    }
    return all;
  }

  /* ---------------- описание шага потока (для UI) -------------------------- */
  function describeStep(step) {
    const p = step.p;
    const out = [];
    if (p.cancel) out.push("отмена заказа");
    if (p.lines) {
      out.push(step.before.lines ? "новая версия: строки заменены" : "новый заказ");
    }
    const dOld = step.before.delivery && step.before.delivery.date ? fmtDate(step.before.delivery.date) : (step.before.delivery && step.before.delivery.noDate ? "нет даты" : null);
    const dNew = step.after.delivery && step.after.delivery.date ? fmtDate(step.after.delivery.date) : (step.after.delivery && step.after.delivery.noDate ? "нет даты" : null);
    if (dNew !== null && dNew !== dOld) out.push("доставка: " + (dNew === "нет даты" ? "клиент уточнит позже" : dNew));
    if (step.after.address && (!step.before.address || step.before.address.kind !== step.after.address.kind ||
        (step.after.address.kind === "new" && step.after.address.text))) {
      if (step.after.address.kind === "new") out.push("адрес: " + step.after.address.text);
      else if (dOld === null && dNew === null && out.length === 0) out.push("адрес: по карточке клиента");
    }
    if (p.noMismatch) out.push("номер: тема " + p.noMismatch.subject + " / тело " + p.noMismatch.body);
    if (p.discountRequest) out.push("просьба о скидке — проигнорирована (Р-3)");
    if (p.injection) out.push("инструкции системе — проигнорированы");
    if (!out.length) out.push("без изменений по заказу");
    return out;
  }

  /* ---------------- статы -------------------------------------------------- */
  function buildStats(threads, confirmed) {
    let ready = 0, attention = 0, blocked = 0, canceled = 0, confirmedN = 0, total = 0;
    for (const th of threads) {
      if (confirmed.has(th.key)) { confirmedN++; continue; }
      if (th.status === "canceled") { canceled++; continue; }
      total += th.afterDiscount;
      if (th.status === "ready") ready++;
      else if (th.status === "attention") attention++;
      else blocked++;
    }
    return { ready, attention, blocked, canceled, confirmed: confirmedN, total };
  }

  /* ---------------- движок ------------------------------------------------- */
  function createEngine(data, opts) {
    const llmResolve = opts && typeof opts.llmResolve === "function" ? opts.llmResolve : null;
    const { parsed, threads } = buildThreads(data, llmResolve);
    const validated = validateThreads(threads, data);
    const confirmed = new Set();
    const stats = () => buildStats(validated, confirmed);
    return {
      data,
      parsed,
      threads: validated,
      stats,
      fmtMoney, fmtDate, fmtDateWD, cmpDate,
      describeStep,
      confirm: key => { confirmed.add(key); },
    };
  }

  const api = { createEngine, parseMail, detectProducts, extractQuantities,
                applyLlmLines,
                normText, tokens, fmtMoney, fmtDate, fmtDateWD, shiftDate, mailMinutes };
  if (typeof module !== "undefined" && module.exports) module.exports = api;
  else root.Logic = api;
})(typeof window !== "undefined" ? window : globalThis);
