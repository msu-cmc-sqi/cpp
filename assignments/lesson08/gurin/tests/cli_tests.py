"""Проверяет настоящий C++ CLI и разбор реальных диагностик GCC 13."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--examples"):
    raise SystemExit("Использование: python3 tests/cli_tests.py build/cpp-explain [--examples]")
binary = str(Path(sys.argv[1]).resolve())
save_examples = len(sys.argv) == 3
root = Path(__file__).resolve().parents[1]


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def run(*args, expected=0):
    result = subprocess.run([binary, *map(str, args)], capture_output=True, text=True, timeout=10)
    require(result.returncode == expected, f"CLI exit {result.returncode}, expected {expected}: {result.stderr}")
    return result


def check_references(report):
    ids = set()
    contexts = {entry["id"]: entry for entry in report["contexts"]}
    for group in report["groups"]:
        for item in [group["primary"], *group["notes"]]:
            require(item["id"] not in ids, "Повторный идентификатор диагностики")
            ids.add(item["id"])
            require(1 <= item["log_line"] <= len(report["log_lines"]), "Неверная ссылка на лог")
        require(all(item in contexts for item in group["context_ids"]), "Неизвестный контекст")
    for item in report["contexts"] + report["unparsed"]:
        require(report["log_lines"][item["log_line"] - 1] == item["text"], "Потеряна исходная строка")


with tempfile.TemporaryDirectory(prefix="cpp-explain-cli-") as temporary:
    folder = Path(temporary)
    log_path = folder / "input log.txt"
    log_path.write_text("a.cpp:3:4: error: first\na.cpp:1:2: note: declared here\n")
    require("--log" in run("--help").stdout, "Нет справки")
    require("Групп диагностик: 1" in run("analyze", "--log", log_path).stdout, "Нет текстового вывода")
    for args in [("analyze",), ("other",), ("analyze", "--log"),
                 ("analyze", "--log", log_path, "--format", "xml"),
                 ("analyze", "--log", log_path, "--log", log_path),
                 ("analyze", "--log", log_path, "--config", ""),
                 ("analyze", "--log", log_path, "--unknown", folder)]:
        require(run(*args, expected=1).stderr, "Нет пояснения ошибки параметров")
    run("analyze", "--log", folder / "absent", expected=1)
    run("analyze", "--log", folder, expected=1)
    config_path = folder / "config.json"
    for data in ["[]", "not JSON", '{"max_log_bytes":false}', '{"max_line_bytes":0}',
                 '{"max_log_bytes":-1}', '{"max_log_bytes":1.5}', '{"extra":1}',
                 '{"max_log_bytes":18446744073709551615}']:
        config_path.write_text(data)
        run("analyze", "--log", log_path, "--config", config_path, expected=1)
    config_path.write_text('{"max_log_bytes":16}')
    run("analyze", "--log", log_path, "--config", config_path, expected=1)
    config_path.write_text('{"max_line_bytes":8}')
    run("analyze", "--log", log_path, "--config", config_path, expected=1)
    config_path.write_text('{}')
    run("analyze", "--log", log_path, "--config", config_path)
    log_path.write_bytes(b"a\x00b")
    run("analyze", "--log", log_path, expected=1)
    log_path.write_text("")
    empty = json.loads(run("analyze", "--log", log_path, "--format", "json").stdout)
    require(empty["status"] == "empty", "Пустой лог не распознан")
    log_path.write_text("unknown format\n")
    unknown = json.loads(run("analyze", "--log", log_path, "--format", "json", expected=2).stdout)
    require(unknown["status"] == "unrecognized" and len(unknown["unparsed"]) == 1, "Неверный формат потерян")
    log_path.write_text("unknown format\na.cpp:1:2: error: bad\n")
    partial_result = run("analyze", "--log", log_path, "--format", "json")
    require(json.loads(partial_result.stdout)["status"] == "partial" and partial_result.stderr,
            "Нет предупреждения о частичном разборе")
    print("OK: CLI, конфигурация, ограничения, пустой, неверный и частичный ввод")

    version = subprocess.run(["g++", "-dumpfullversion"], capture_output=True, text=True, check=True, timeout=10).stdout.strip()
    require(version.split(".")[0] == "13", f"Для контрольных логов нужен GCC 13, найден {version}")
    unusual = folder / "пример: test.cpp"
    unusual.write_text('int main(){\tint n="ёж";return n;}\n')
    colored = subprocess.run(
        ["g++", "-std=c++20", "-fsyntax-only", "-fdiagnostics-color=always",
         "-fdiagnostics-urls=always", "-fdiagnostics-column-unit=byte", unusual.name],
        cwd=folder, env=dict(os.environ, LC_ALL="C", GCC_URLS="st"),
        capture_output=True, text=True, timeout=30,
    )
    require(colored.returncode == 1 and "\x1b" in colored.stderr, "Не получен цветной лог")
    log_path.write_text(colored.stderr)
    report = json.loads(run("analyze", "--log", log_path, "--format", "json").stdout)
    require(report["status"] == "parsed" and len(report["groups"]) == 1, "Неверно разобран цветной лог")
    require(report["groups"][0]["primary"]["location"]["file"] == unusual.name, "Повреждён путь UTF-8")
    require(all("\x1b" not in line for line in report["log_lines"]), "Не снято оформление терминала")
    check_references(report)
    print("OK: настоящий цветной GCC-лог, UTF-8, табуляция и путь с пробелами и двоеточием")
    cases = json.loads((root / "tests/cases.json").read_text())
    for case in cases:
        case_dir = (root / "build/examples" if save_examples else folder) / case["id"]
        case_dir.mkdir(parents=True, exist_ok=True)
        source = case_dir / "sample.cpp"
        source.write_text("\n".join(case["code"]) + "\n")
        compiled = subprocess.run(
            ["g++", "-std=c++20", "-Wall", "-Wextra", "-Wpedantic", "-fsyntax-only",
             "-fdiagnostics-plain-output", "-fdiagnostics-column-unit=byte", "-fmessage-length=0", "sample.cpp"],
            cwd=case_dir, env=dict(os.environ, LC_ALL="C"), capture_output=True, text=True, timeout=30,
        )
        require(compiled.returncode == case["exit_code"], "Изменился входной пример: " + case["id"])
        for fragment in case["log_contains"]:
            require(fragment in compiled.stderr, "Нет в логе " + case["id"] + ": " + fragment)
        if save_examples:
            log_path = case_dir / "diagnostics.txt"
        log_path.write_text(compiled.stderr)
        report = json.loads(run("analyze", "--log", log_path, "--root", case_dir, "--format", "json").stdout)
        snippets = report["selection"]["snippets"]
        target = case["diagnostics"][0]["line"] if case["diagnostics"] else 7
        require(snippets and snippets[0]["line"] == target, "Неверная строка: " + case["id"])
        for snippet in snippets:
            require(snippet["file"] == "sample.cpp", "Чужой файл")
            require(any(line["number"] == snippet["line"] for line in snippet["lines"]), "Нет строки")
            for line in snippet["lines"]:
                require(line["text"] == case["code"][line["number"]-1], "Подмена кода")
        if case["id"] in ("return_local_address", "return_local_reference"):
            require("тип возврата" in report["selection"]["check"], "Нет подсказки для времени жизни")
        if case["id"] == "template_instantiation":
            require(any(s["line"] == 9 for s in snippets), "Нет места вызова")
        require(report["status"] == "parsed", "Неполный разбор: " + case["id"] + str(report["unparsed"]))
        require(report["groups"], "Нет диагностик: " + case["id"])
        check_references(report)
        messages = [item for group in report["groups"] for item in [group["primary"], *group["notes"]]]
        for expected in case["diagnostics"]:
            require(any(
                item["kind"] == expected["kind"] and item["location"] is not None
                and item["location"]["file"] == "sample.cpp"
                and item["location"]["line"] == expected["line"]
                and expected["contains"] in item["message"] for item in messages
            ), "Неверная диагностика: " + case["id"])
        if case["id"] == "independent_errors":
            require(len(report["groups"]) == 2, "Независимые ошибки объединены")
        if case["id"] in ["wrong_argument", "return_local_reference", "return_local_address"]:
            require(any(group["notes"] for group in report["groups"]), "Примечание не связано с диагностикой")
        if case["id"] in ["template_instantiation", "standard_library_template"]:
            line = 9 if case["id"] == "template_instantiation" else 7
            require(any(
                item["location"] and item["location"]["file"] == "sample.cpp"
                and item["location"]["line"] == line and "required from" in item["text"]
                for item in report["contexts"]
            ), "Потерян кадр пользовательского кода: " + case["id"])
        print("OK: C++ разбор " + case["id"])
