#!/usr/bin/env python3
"""Извлекает данные кейса 03 из XLSX в app/data.json.

    python3 src/extract_data.py
"""
import json
import os
import re

from xlsx_reader import read_xlsx

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
XLSX = os.path.join(ROOT, 'data', 'case03.xlsx')
OUT = os.path.join(ROOT, 'app', 'data.json')

# Номер письма (П-01..), номер заказа (A-17, B-89, V-20, G-1, X-1)
RE_MAIL = re.compile(r'П-(\d+)')
RE_ORDER_NO = re.compile(r'\b([A-Z]-\d{1,3})\b')


def num(s):
    if s is None:
        return None
    s = str(s).strip().replace(',', '.')
    try:
        f = float(s)
        return int(f) if f == int(f) else f
    except ValueError:
        return s


def extract():
    sheets = read_xlsx(XLSX)

    # ---------- Письма ----------
    rows = sheets['Письма']
    mails = []
    for r in rows[3:]:
        if not r or not r[0]:
            continue
        m = RE_MAIL.match(str(r[0]).strip())
        mails.append({
            'id': m.group(0) if m else str(r[0]),
            'time': str(r[1]).strip() if r[1] else '',
            'sender': str(r[2]).strip() if r[2] else '',
            'subject': str(r[3]).strip() if r[3] else '',
            'body': str(r[4]).strip() if r[4] else '',
            'orderNo': (RE_ORDER_NO.search(str(r[3]) + ' ' + str(r[4])) or [None])[0]
                       if (RE_ORDER_NO.search(str(r[3]) + ' ' + str(r[4]))) else None,
        })

    # ---------- Товары ----------
    rows = sheets['Товары']
    products = []
    for r in rows[2:]:
        if not r or not r[0]:
            continue
        products.append({
            'code': str(r[0]).strip(),
            'name': str(r[1]).strip(),
            'unit': str(r[2]).strip(),
            'aliases': [a.strip() for a in str(r[3] or '').split(';') if a.strip()],
            'price': num(r[4]),
            'stock': num(r[5]),
            'bigPack': str(r[6]).strip() if r[6] else None,
            'bigPackQty': num(r[7]),
        })

    # ---------- Клиенты ----------
    rows = sheets['Клиенты']
    clients = []
    for r in rows[2:]:
        if not r or not r[0]:
            continue
        accepted = []
        if len(r) > 7 and r[7]:
            # строка вида: "A-17: бумага ... 10 пачек. Подтверждён 16.11 в 08:20"
            for part in str(r[7]).split(';'):
                part = part.strip()
                if not part:
                    continue
                accepted.append(part)
        clients.append({
            'code': str(r[0]).strip(),
            'name': str(r[1]).strip(),
            'email': str(r[2]).strip(),
            'address': str(r[3]).strip(),
            'minOrder': num(r[4]),
            'discount': num(r[5]),
            'accepted': accepted,
        })

    # ---------- Правила ----------
    rows = sheets['Правила']
    rules = []
    for r in rows[2:]:
        if not r or not r[0]:
            continue
        rules.append({'id': str(r[0]).strip(), 'topic': str(r[1]).strip(), 'text': str(r[2]).strip()})

    return {'mails': mails, 'products': products, 'clients': clients, 'rules': rules}


if __name__ == '__main__':
    data = extract()
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8') as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
    js_path = os.path.join(ROOT, 'app', 'data.js')
    with open(js_path, 'w', encoding='utf-8') as f:
        f.write('// Сгенерировано из data/case03.xlsx скриптом src/extract_data.py\n')
        f.write('window.DATA = ')
        json.dump(data, f, ensure_ascii=False, indent=2)
        f.write(';\n')
    print(f"OK: {OUT}")
    print(f"OK: {js_path}")
    print(f"  писем: {len(data['mails'])}, товаров: {len(data['products'])}, "
          f"клиентов: {len(data['clients'])}, правил: {len(data['rules'])}")
