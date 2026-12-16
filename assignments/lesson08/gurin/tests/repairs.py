"""Повторная сборка вручную подготовленных вариантов из docs/evaluation.json."""

import json
import os
from pathlib import Path
import subprocess
import tempfile


# Это фиксированные тестовые варианты. Текст ответа модели никогда не исполняется.
changes = {
    "string_to_int": [('"12"', "12")],
    "wrong_argument": [('accept("hello")', "accept(0)")],
    "const_assignment": [("    limit = 20;", "    int new_limit = 20;")],
    "unique_ptr_copy": [("auto other = owner;", "auto other = std::move(owner);")],
    "missing_semicolon": [("}\n\nint main", "};\n\nint main")],
    "undeclared_name": [("return total;", "int total;\n    return total;")],
    "independent_errors": [("int main()", "void missing_first() {}\nvoid missing_second() {}\nint main()")],
    "return_local_reference": [("return local;", "return 8;")],
    "return_local_address": [("int *value", "int value"), ("return &local;", "return local;")],
    "template_deduction": [("int main()", "double choose(int a, double b) { return a < b ? b : a; }\nint main()")],
    "template_instantiation": [("display(12);", "struct Value { void print() {} };\n    display(Value{});")],
    "standard_library_template": [("auto copy = owners;", "auto copy = std::move(owners);")],
}
expected_errors = {
    "const_assignment": "unused variable",
    "undeclared_name": "uninitialized",
    "return_local_reference": "returning reference to temporary",
}

cases = json.loads(Path(__file__).with_name("cases.json").read_text())
passed = 0
with tempfile.TemporaryDirectory() as folder:
    for case in cases:
        name = case["id"]
        text = "\n".join(case["code"]) + "\n"
        for before, after in changes[name]:
            if text.count(before) != 1:
                raise RuntimeError("Изменился исходный пример " + name)
            text = text.replace(before, after)
        if "std::move" in text:
            text = "#include <utility>\n" + text
        result = subprocess.run(
            ["g++", "-std=c++20", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
             "-c", "-x", "c++", "-", "-o", "sample.o"],
            cwd=folder, env=dict(os.environ, LC_ALL="C"), input=text,
            capture_output=True, text=True, timeout=30,
        )
        expected = expected_errors.get(name)
        if expected:
            if result.returncode != 1 or expected not in result.stderr:
                raise RuntimeError(name + result.stderr)
            print(name, expected)
        else:
            if result.returncode:
                raise RuntimeError(name + result.stderr)
            print(name, "OK")
            passed += 1
print(f"Собрано без предупреждений: {passed}/{len(cases)}")
