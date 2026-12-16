#!/usr/bin/env python3
"""Минимальный читатель XLSX без внешних зависимостей (zipfile + xml).

Использование:
    python3 src/xlsx_reader.py data/case03.xlsx
"""
import sys
import zipfile
import re
import xml.etree.ElementTree as ET

NS = {'m': 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'}


def _col_to_idx(col: str) -> int:
    idx = 0
    for ch in col:
        idx = idx * 26 + (ord(ch) - ord('A') + 1)
    return idx - 1


def read_xlsx(path: str):
    """Возвращает {имя листа: [[ячейка, ...], ...]} (ячейки — str или None)."""
    with zipfile.ZipFile(path) as z:
        # 1. общие строки
        shared = []
        if 'xl/sharedStrings.xml' in z.namelist():
            root = ET.fromstring(z.read('xl/sharedStrings.xml'))
            for si in root.findall('m:si', NS):
                text = ''.join(t.text or '' for t in si.iter(
                    '{http://schemas.openxmlformats.org/spreadsheetml/2006/main}t'))
                shared.append(text)

        # 2. имена листов
        wb = ET.fromstring(z.read('xl/workbook.xml'))
        rels = ET.fromstring(z.read('xl/_rels/workbook.xml.rels'))
        rel_map = {r.get('Id'): r.get('Target') for r in rels}
        sheets = []
        for sh in wb.find('m:sheets', NS):
            rid = sh.get('{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id')
            target = rel_map[rid].lstrip('/')
            if not target.startswith('xl/'):
                target = 'xl/' + target
            sheets.append((sh.get('name'), target))

        result = {}
        for name, target in sheets:
            root = ET.fromstring(z.read(target))
            rows = []
            for row in root.iter('{http://schemas.openxmlformats.org/spreadsheetml/2006/main}row'):
                row_cells = {}
                for c in row:
                    ref = c.get('r') or ''
                    m = re.match(r'([A-Z]+)', ref)
                    if not m:
                        continue
                    col = _col_to_idx(m.group(1))
                    t = c.get('t')
                    v = c.find('m:v', NS)
                    val = None
                    if t == 's' and v is not None:
                        val = shared[int(v.text)]
                    elif t == 'inlineStr':
                        is_el = c.find('m:is', NS)
                        if is_el is not None:
                            val = ''.join(x.text or '' for x in is_el.iter(
                                '{http://schemas.openxmlformats.org/spreadsheetml/2006/main}t'))
                    elif v is not None:
                        val = v.text
                    row_cells[col] = val
                if row_cells:
                    width = max(row_cells) + 1
                    rows.append([row_cells.get(i) for i in range(width)])
            result[name] = rows
    return result


def print_sheet(name, rows):
    print(f"\n===== ЛИСТ: {name} ({len(rows)} строк) =====")
    for i, r in enumerate(rows):
        print(f"[{i}]", ' | '.join('' if x is None else str(x) for x in r))


if __name__ == '__main__':
    path = sys.argv[1] if len(sys.argv) > 1 else 'data/case03.xlsx'
    sheets = read_xlsx(path)
    for name, rows in sheets.items():
        print_sheet(name, rows)
