/* ============================================================================
 * OrderDesk · локальная LLM как «хвостовой парсер» товаров (браузер/Node)
 *
 * Повторяет cpp/llm.cpp: только строка без product идёт в llama-server,
 * модель возвращает { product_code, confidence, reason }, а проверку делает
 * этот код: схема, каталог, порог уверенности, параметры товара и правило
 * семейства. При любой ошибке остаётся детерминированное «не найдено».
 *
 * Browser: window.Llm = { TailResolver, DEFAULT_CONFIG, ... }
 * Node:    module.exports = ...
 * ==========================================================================*/
(function (root) {
  "use strict";

  const DEFAULT_CONFIG = {
    enabled: true,
    baseUrl: "http://127.0.0.1:8080",
    model: "qwen2.5-1.5b-instruct-q4_k_m",
    timeoutMs: 45000,
    maxTokens: 96,
    minConfidence: 0.55,
  };

  const STRONG_TYPES = new Set(["volume", "weight", "rolls", "layers", "size", "lengthMm"]);

  const TYPE_NAME = {
    volume: "объём",
    weight: "вес/плотность",
    rolls: "число рулонов",
    layers: "число слоёв",
    size: "размер",
    lengthMm: "размер в мм",
    pieces: "фасовка",
  };

  function normText(s) {
    return String(s ?? "").toLowerCase()
      .replace(/ё/g, "е")
      .replace(/\u00a0/g, " ")
      .replace(/(\d)([а-яa-z])(?![а-яa-z])/g, "$1 $2")
      .replace(/(\d)(шт|мл|уп|кор|кан|рул|пач)(?![а-яa-z])/g, "$1 $2");
  }

  function tokens(s) {
    return normText(s).match(/[a-zа-я0-9]+/g) || [];
  }

  function familyOf(p) {
    const t = tokens(p.name);
    return t.length ? t[0] : String(p.name || "").toLowerCase();
  }

  function addFeature(out, unit, value) {
    if (["л", "литр", "литра", "литров", "литре"].includes(unit)) out.volume = value * 1000;
    else if (["мл", "миллилитр", "миллилитра", "миллилитров"].includes(unit)) out.volume = value;
    else if (["г", "гр", "грамм", "грамма", "граммов"].includes(unit)) out.weight = value;
    else if (["мм", "миллиметр", "миллиметра", "миллиметров"].includes(unit)) out.lengthMm = value;
    else if (unit === "рул" || unit.startsWith("рулон")) out.rolls = value;
    else if (unit.startsWith("сло")) out.layers = value;
    else if (unit === "шт" || unit.startsWith("штук")) out.pieces = value;
  }

  function extractFeatures(text) {
    const out = {};
    const s = normText(text);
    const re = /\d+(?:[.,]\d+)?/g;
    let m;
    while ((m = re.exec(s))) {
      const value = parseFloat(m[0].replace(",", "."));
      if (!Number.isFinite(value)) continue;
      let k = m.index + m[0].length;
      while (k < s.length && (/\s/.test(s[k]) || s[k] === ".")) k++;
      let w = k;
      while (w < s.length && /[a-zа-я]/.test(s[w])) w++;
      const unit = s.slice(k, w);
      if (unit) addFeature(out, unit, value);
    }
    // размер перчаток: отдельный латинский токен m/l
    for (const t of tokens(text)) {
      if (t === "m") out.size = 1;
      else if (t === "l") out.size = 2;
    }
    return out;
  }

  function productFeatures(p) {
    const f = extractFeatures(p.name);
    for (const a of (p.aliases || [])) {
      const af = extractFeatures(a);
      for (const k of Object.keys(af)) if (!(k in f)) f[k] = af[k];
    }
    return f;
  }

  function sameNum(a, b) {
    return Math.abs(a - b) <= 1e-6 * Math.max(1, Math.abs(a));
  }

  function checkConsistent(segment, p, data) {
    const tf = extractFeatures(segment);
    const pf = productFeatures(p);
    const fam = familyOf(p);

    // 1. Ключевой параметр позиции не должен противоречить товару.
    for (const type of Object.keys(tf)) {
      if (!STRONG_TYPES.has(type)) continue;
      if (!(type in pf)) {
        return { ok: false, why: "в позиции указан " + TYPE_NAME[type] + ", а у товара его нет" };
      }
      if (!sameNum(tf[type], pf[type])) {
        return { ok: false, why: "не совпадает " + TYPE_NAME[type] };
      }
    }
    if ("pieces" in tf && "pieces" in pf && !sameNum(tf.pieces, pf.pieces)) {
      return { ok: false, why: "не совпадает фасовка" };
    }

    // 2. Если в семействе несколько товаров, позиция должна содержать
    //    различающий параметр (иначе выбор версии — угадывание).
    const required = new Set();
    for (const peer of (data.products || [])) {
      if (peer.code === p.code || familyOf(peer) !== fam) continue;
      const qf = productFeatures(peer);
      const types = new Set([...Object.keys(pf), ...Object.keys(qf)]);
      for (const type of types) {
        if (!STRONG_TYPES.has(type)) continue;
        const a = (type in pf) ? pf[type] : 1e300;
        const b = (type in qf) ? qf[type] : 1e300;
        if (a !== b) required.add(type);
      }
    }
    for (const type of required) {
      if (!(type in tf)) {
        return { ok: false, why: "не указан " + TYPE_NAME[type] + " — нельзя выбрать версию" };
      }
    }
    return { ok: true, why: "" };
  }

  function consistent(segment, p, data, whyOut) {
    const r = checkConsistent(segment, p, data);
    if (!r.ok && typeof whyOut === "function") whyOut(r.why);
    return r.ok;
  }

  function keyOf(segment, qty) {
    return String(segment ?? "") + "\x1f" + String(qty ?? "");
  }

  function stripFences(s) {
    const a = s.indexOf("{");
    const b = s.lastIndexOf("}");
    if (a < 0 || b < a) return s;
    return s.slice(a, b + 1);
  }

  function validateResponse(content, segment, data, minConfidence) {
    const d = {
      responded: true, resolved: false, transport: false,
      code: "", confidence: 0, reason: "", error: "",
    };
    let rootObj;
    try {
      rootObj = JSON.parse(stripFences(typeof content === "string" ? content : ""));
    } catch (e) {
      d.error = "неверный JSON: " + (e && e.message ? e.message : String(e));
      return d;
    }
    if (!rootObj || typeof rootObj !== "object" || Array.isArray(rootObj)) {
      d.error = "ответ не объект JSON";
      return d;
    }
    if (!Object.prototype.hasOwnProperty.call(rootObj, "product_code")) {
      d.error = "нет product_code";
      return d;
    }
    if (typeof rootObj.confidence === "number" && Number.isFinite(rootObj.confidence)) {
      d.confidence = rootObj.confidence;
    }
    if (typeof rootObj.reason === "string") d.reason = rootObj.reason;

    const code = rootObj.product_code;
    if (code === null) {
      d.code = "";
      return d;
    }
    if (typeof code !== "string") {
      d.error = "product_code не строка/null";
      return d;
    }
    const p = (data.products || []).find(x => x.code === code);
    if (!p) {
      d.error = "код вне каталога: " + code;
      return d;
    }
    if (d.confidence < minConfidence) {
      d.reason = "низкая уверенность модели";
      d.error = d.reason;
      return d;
    }
    const chk = checkConsistent(segment, p, data);
    if (!chk.ok) {
      d.error = "проверка не пройдена: " + chk.why;
      d.reason = chk.why;
      return d;
    }
    d.code = p.code;
    d.resolved = true;
    return d;
  }

  function systemPrompt(data) {
    let s = "Ты — классификатор товаров оптового поставщика. Выбери из каталога товар, " +
      "который лучше всего соответствует позиции заказа.\n" +
      "Правила:\n" +
      "1. Сопоставляй по категории и ключевому параметру. Синонимы: «мешки для мусора» " +
      "= «пакеты мусорные», «скотч» = «лента клейкая», «листы А4» = «бумага A4», " +
      "«бумажные полотенца» = «полотенца бумажные».\n" +
      "2. Если в позиции указан ключевой параметр (объём, размер, вес, число рулонов, " +
      "фасовка), он должен совпадать с товаром. При противоречии верни null.\n" +
      "3. Если категория товара есть в каталоге, верни лучший код, даже если " +
      "формулировка отличается.\n" +
      "4. null — только если ни один товар каталога не относится к этой категории.\n" +
      "5. confidence — от 0 до 1; reason — кратко по-русски.\n" +
      "Верни только JSON по схеме.\n\n" +
      "Примеры:\n" +
      "«мешки для мусора 60 литров» → P05\n" +
      "«мешки для мусора 120 литров» → P06\n" +
      "«бумажные полотенца 4 рулона» → P04\n" +
      "«листы А4 80 г» → P01\n" +
      "«скотч 48 мм» → P11\n" +
      "«мыло 0,5 литра» → P08\n" +
      "«салфетки» → P12\n" +
      "«средство для мытья пола Лимон 1 л» → null\n\n" +
      "Каталог:\n";
    for (const p of (data.products || [])) {
      s += p.code + " — " + p.name + " (" + p.unit;
      if (p.aliases && p.aliases.length) s += "; " + p.aliases.join(", ");
      s += ")\n";
    }
    return s;
  }

  function schemaJson(data) {
    const codes = (data.products || []).map(p => p.code);
    return {
      type: "json_schema",
      json_schema: {
        name: "orderdesk_tail",
        strict: true,
        schema: {
          type: "object",
          properties: {
            product_code: { type: ["string", "null"], enum: codes.concat([null]) },
            confidence: { type: "number" },
            reason: { type: "string" },
          },
          required: ["product_code", "confidence", "reason"],
          additionalProperties: false,
        },
      },
    };
  }

  function trimUrl(u) {
    return String(u || "").trim().replace(/\/+$/, "");
  }

  function chatUrl(baseUrl) {
    const b = trimUrl(baseUrl);
    if (/\/chat\/completions$/.test(b)) return b;
    if (/\/v1$/.test(b)) return b + "/chat/completions";
    return b + "/v1/chat/completions";
  }

  function healthUrl(baseUrl) {
    let b = trimUrl(baseUrl);
    if (/\/v1\/chat\/completions$/.test(b)) b = b.replace(/\/v1\/chat\/completions$/, "");
    else if (/\/v1$/.test(b)) b = b.replace(/\/v1$/, "");
    return b + "/health";
  }

  class TailResolver {
    constructor(config, data, options) {
      const opts = options || {};
      this.cfg = Object.assign({}, DEFAULT_CONFIG, config || {});
      this.data = data;
      const f = opts.fetchImpl || (typeof root.fetch === "function" ? root.fetch.bind(root) : null);
      this.fetchImpl = f;
      this.system_ = systemPrompt(data);
      this.cache_ = new Map();
      this.calls_ = 0;
      this.resolved_ = 0;
      this.rejected_ = 0;
      this.transportDown_ = false;
    }

    _timeoutSignal() {
      const AC = (typeof root.AbortController !== "undefined") ? root.AbortController
        : (typeof AbortController !== "undefined" ? AbortController : null);
      if (!AC || !this.cfg.timeoutMs) return { signal: undefined, cancel: () => {} };
      const ctrl = new AC();
      const timer = setTimeout(() => ctrl.abort(), this.cfg.timeoutMs);
      return { signal: ctrl.signal, cancel: () => clearTimeout(timer) };
    }

    async health() {
      if (!this.fetchImpl) return { ok: false, error: "fetch недоступен в этом окружении" };
      const t = this._timeoutSignal();
      try {
        const res = await this.fetchImpl(healthUrl(this.cfg.baseUrl), {
          method: "GET", signal: t.signal, cache: "no-store",
        });
        return res && res.ok ? { ok: true } : { ok: false, error: "сервер ответил HTTP " + (res ? res.status : 0) };
      } catch (e) {
        return { ok: false, error: "не удалось подключиться к локальной модели: " + (e && e.message ? e.message : String(e)) };
      } finally {
        t.cancel();
      }
    }

    async _httpContent(user, withSchema) {
      if (!this.fetchImpl) return { ok: false, error: "fetch недоступен в этом окружении" };
      const u = withSchema ? user : user + "\nВерни только JSON без пояснений и без markdown.";
      const body = {
        model: this.cfg.model,
        temperature: 0,
        max_tokens: this.cfg.maxTokens,
        stream: false,
        messages: [
          { role: "system", content: this.system_ },
          { role: "user", content: u },
        ],
      };
      if (withSchema) body.response_format = schemaJson(this.data);

      const t = this._timeoutSignal();
      let text = "";
      try {
        const res = await this.fetchImpl(chatUrl(this.cfg.baseUrl), {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(body),
          signal: t.signal,
        });
        text = await res.text();
        if (!res.ok) {
          if (res.status === 400 && withSchema) return this._httpContent(user, false);
          return { ok: false, error: "HTTP " + res.status + ": " + text.slice(0, 300) };
        }
      } catch (e) {
        const msg = (e && e.name === "AbortError")
          ? "таймаут ответа модели"
          : "не удалось подключиться к " + this.cfg.baseUrl + ": " + (e && e.message ? e.message : String(e));
        return { ok: false, error: msg };
      } finally {
        t.cancel();
      }

      let parsed;
      try { parsed = JSON.parse(text); }
      catch (e) { return { ok: false, error: "ответ сервера не JSON: " + (e && e.message ? e.message : String(e)) }; }
      const choices = parsed && parsed.choices;
      const msg = choices && choices[0] && choices[0].message;
      const content = msg && msg.content;
      if (typeof content !== "string") {
        let err = "в ответе нет choices[0].message.content";
        if (parsed && parsed.error) {
          const pe = parsed.error;
          err = "ошибка сервера: " + (typeof pe === "object" && pe.message ? pe.message : String(pe));
        }
        return { ok: false, error: err };
      }
      return { ok: true, content };
    }

    async classify(segment, qty) {
      let user = "Позиция: «" + segment + "»";
      if (qty) user += "\nКоличество: " + qty;
      const r = await this._httpContent(user, true);
      if (!r.ok) {
        return {
          responded: false, resolved: false, transport: true,
          code: "", confidence: 0, reason: "", error: r.error || "нет ответа локальной модели",
        };
      }
      this.calls_++;
      const d = validateResponse(r.content, segment, this.data, this.cfg.minConfidence);
      if (!d.responded && !d.error) d.error = "не удалось разобрать ответ модели";
      if (d.resolved) this.resolved_++;
      else if (d.error && d.code) this.rejected_++;
      return d;
    }

    // lines: [{ segment, qty, key? }] -> Map(key -> decision)
    async resolveLines(lines) {
      const out = new Map();
      if (!this.cfg.enabled) return out;
      this.transportDown_ = false;
      for (const item of (lines || [])) {
        const key = item.key || keyOf(item.segment, item.qty);
        let d = this.cache_.get(key);
        if (!d) {
          if (this.transportDown_) {
            d = {
              responded: false, resolved: false, transport: true,
              code: "", confidence: 0, reason: "",
              error: "локальная модель недоступна",
            };
          } else {
            d = await this.classify(item.segment, item.qty);
            if (!d.responded && d.transport) this.transportDown_ = true;
            else this.cache_.set(key, d);
          }
        }
        out.set(key, d);
      }
      return out;
    }
  }

  const api = {
    DEFAULT_CONFIG,
    TailResolver,
    validateResponse,
    consistent,
    checkConsistent,
    extractFeatures,
    systemPrompt,
    schemaJson,
    keyOf,
    chatUrl,
    healthUrl,
    normText,
  };
  if (typeof module !== "undefined" && module.exports) module.exports = api;
  else root.Llm = api;
})(typeof window !== "undefined" ? window : globalThis);
