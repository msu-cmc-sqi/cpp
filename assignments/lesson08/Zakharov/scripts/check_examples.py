"""Reproduce the CLI control cases. Standard Python library only."""
import argparse
import contextlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import time


# __file__ — путь скрипта. parents[0] — scripts, parents[1] — папка проекта.
ROOT = Path(__file__).resolve().parents[1]
BIND = "01-bind.txt"

# В каждом примере задаём имя, лог, аргументы, статус отчёта, строки хронологии и эталонные ссылки.
CASES = [
    ("bind", BIND, [], "cause stated", [1, 3, 5, 6, 7], [6, 7]),
    ("cache", "02-cache.txt", [], "hypothesis only", [1, 2, 3], [3]),
    ("storage-filter", "03-storage.txt",
     ["--min-level", "ERROR", "--to", "2026-12-01T11:00:02Z"],
     "cause stated", [2, 3], [2, 3]),
    ("warn-repeats", "04-queue.txt", ["--min-level", "WARN"],
     "hypothesis only", [4], [4]),
    ("midnight", "05-midnight.txt", [], "cause stated", [3, 2, 4, 1], [1, 2]),
    ("two-components", "06-two-components.txt", [], "hypothesis only", [1, 2, 3, 4], [2, 3]),
    ("cause-is-anchor", "07-explicit.txt", [], "cause stated", [1, 2], [2]),
    ("healthy", "08-healthy.txt", [], "no incident", [], []),
    ("old-cause", "10-separate-incidents.txt", [], "hypothesis only", [3, 4], [4]),
    ("empty-filter", BIND, ["--from", "2026-12-01T11:00:00Z"], "no incident", [], []),
]


# Декоратор превращает функцию с yield в блок with: запускаем заглушку, отдаём порт, затем выключаем.
@contextlib.contextmanager
def test_server(behavior):
    # Заглушка на том же компьютере позволяет вызвать конкретную ошибку без запуска модели.
    # Наследуем готовую обработку HTTP и определяем реакцию на POST.
    class Handler(BaseHTTPRequestHandler):
        # self — обработчик конкретного запроса. Сервер вызывает этот метод автоматически.
        def do_POST(self):
            # Читаем тело запроса, затем воспроизводим выбранный сценарий.
            self.rfile.read(int(self.headers["Content-Length"]))
            # Для проверки тайм-аута намеренно ждём 2 секунды и выходим, не отправляя ответ.
            if behavior == "slow":
                time.sleep(2)
                return
            # Префикс b создаёт байты для записи в HTTP-поток. По умолчанию имитируем битый JSON.
            body = b"this is not JSON"
            # Здесь структура JSON корректна, но цитируем строку, которой не было в выборке.
            if behavior == "wrong-line":
                answer = {"summary": "Startup failed", "first_check": "Check port",
                          "evidence_lines": [9999]}
                body = json.dumps({"choices": [{"finish_reason": "stop",
                                  "message": {"content": json.dumps(answer)}}]}).encode()
            # Условное выражение выбирает 503 для ошибки сервера и 200 для остальных сценариев.
            self.send_response(503 if behavior == "http" else 200)
            self.send_header("Content-Length", str(len(body)))
            # Отправляем заголовки целиком, затем пишем тело ответа в wfile.
            self.end_headers()
            self.wfile.write(body)

        # * собирает все дополнительные аргументы, имя _ показывает, что они не используются.
        # Пустой метод (pass) отключает служебный вывод заглушки в терминал.
        def log_message(self, *_):
            pass

    # Порт 0 просит ОС выбрать свободный порт. Сервер работает параллельно с CLI.
    with HTTPServer(("127.0.0.1", 0), Handler) as server:
        # Передаём сам метод без скобок. Поток вызовет его, когда запустится.
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            # with получает этот порт и запускает проверку. После выхода отработает finally.
            yield server.server_port
        finally:
            # Выключаем заглушку, даже если проверка завершилась исключением.
            server.shutdown()
            # join ждёт, пока фоновый поток действительно завершится.
            thread.join()


# Разбираем аргументы, запускаем CLI на примерах, пишем результаты и отдаём код успеха или ошибки.
def main():
    # argparse разбирает опции и строит --help. __doc__ — строка описания в начале файла.
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--config", type=Path, default=Path("config.example.json"))
    parser.add_argument("--results", type=Path, required=True, help="directory for reports and results.json")
    parser.add_argument("--model-only", action="store_true", help="skip the local mock error cases")
    args = parser.parse_args()
    # resolve превращает три полученных пути в абсолютные. Присваиваем их в том же порядке.
    exe, config, results = args.exe.resolve(), args.config.resolve(), args.results.resolve()
    # parents=True создаёт недостающие родительские папки. exist_ok допускает готовый каталог.
    results.mkdir(parents=True, exist_ok=True)
    entries = []

    # Запускаем один сценарий. Возвращаем объект с выводом процесса и путь его отчёта.
    def run(name, file, options, config_path):
        report = results / (name + ".md")
        # Старый отчёт нельзя принять за результат нового запуска.
        if report.exists():
            raise RuntimeError(f"use a new results directory, {report} exists")
        # Каждый аргумент — отдельный элемент списка. *options распаковывает дополнительные опции.
        cmd = [str(exe), str(file), str(report), "--config", str(config_path), *options]
        # stdout и stderr сохраняются для проверок. timeout не даёт зависшему процессу ждать бесконечно.
        result = subprocess.run(cmd, capture_output=True, encoding="utf-8", errors="replace", timeout=140)
        return result, report

    # Для успешного кейса проверяем код 0, статус, хронологию и нужную пометку о повторах.
    def success(name, file, options, status, timeline, citations):
        result, report = run(name, file, options, config)
        # Условное выражение читает файл только при его наличии. Иначе используем пустой текст.
        text = report.read_text(encoding="utf-8") if report.exists() else ""
        # Строки хронологии сравниваем с ожиданием. Цитаты модели записываем для анализа качества.
        # partition делит текст на три части. Индекс 2 берёт всё после заголовка хронологии.
        timeline_text = text.partition("## Selected timeline (UTC)")[2]
        # findall извлекает цифры из ссылок вида #L7). Списковое выражение превращает их в числа.
        found = [int(n) for n in re.findall(r"#L(\d+)\)", timeline_text)]
        # next берёт первую строку с цитатами. Второй аргумент — запасное значение, если строка отсутствует.
        cited_text = next((line for line in text.splitlines() if line.startswith("**Evidence cited")), "")
        cited = [int(n) for n in re.findall(r"#L(\d+)\)", cited_text)]
        # Сохраняем миллисекунды из стандартного вывода, если программа вывела это поле.
        match = re.search(r"model_ms=(\d+)", result.stdout)
        grouping_ok = name != "warn-repeats" or "(x3;" in timeline_text
        entry = dict(case=name, input=file.name, exit_code=result.returncode, expected=status,
                     timeline_expected=timeline, timeline=found, target_citations=citations, cited=cited,
                     model_ms=int(match[1]) if match else None, error=result.stderr.strip(),
                     passed=result.returncode == 0 and f"Status: {status}" in text and
                     found == timeline and grouping_ok)
        # Добавляем словарь результатов. Позже весь список попадёт в results.json.
        entries.append(entry)

    # Для ошибочного кейса expected — фрагмент сообщения, который должен быть в stderr.
    def error(name, file, options, config_path, expected):
        result, report = run(name, file, options, config_path)
        # У ошибки три признака: код 1, ожидаемая диагностика и отсутствие отчёта.
        entries.append(dict(case=name, input=file.name, exit_code=result.returncode,
                            expected=expected, error=result.stderr.strip(), report_created=report.exists(),
                            passed=result.returncode == 1 and expected in result.stderr and not report.exists()))

    # Перебираем таблицу примеров и распаковываем шесть значений из каждой строки.
    for name, file, options, status, timeline, citations in CASES:
        success(name, ROOT / "examples" / file, options, status, timeline, citations)

    # Временные конфиги для тестов автоматически очищаются после выхода из этого блока.
    with tempfile.TemporaryDirectory() as temp_dir:
        temp = Path(temp_dir)
        # Сдвигаем номера строк известного инцидента, добавляя 2500 записей шума.
        bind = ROOT / "examples" / BIND
        noisy = results / "generated-noisy.txt"
        with noisy.open("x", encoding="utf-8") as file:
            file.write("2026-12-01T09:00:00Z DEBUG metrics Tick\n" * 2500)
            file.write(bind.read_text(encoding="utf-8"))
        success("noisy", noisy, [], "cause stated", [2501, 2503, 2505, 2506, 2507], [2506, 2507])

        # --model-only пропускает отдельные проверки с заранее заданными ошибками.
        if not args.model_only:
            error("bad-date", ROOT / "examples/09-bad-date.txt", [], config, "log line 2")
            error("backwards-range", bind,
                  ["--from", "2026-12-01T11:00:00Z", "--to", "2026-12-01T10:00:00Z"],
                  config, "--from must not be later")
            invalid = temp / "invalid.json"
            invalid.write_text('{"port": 4294967297, "model": "demo", "timeout_seconds": 1}', encoding="utf-8")
            error("bad-config", bind, [], invalid, "port must be an integer")
            mock = temp / "mock.json"
            for name, behavior, expected in [
                ("bad-json", "json", "invalid model response"),
                ("bad-citation", "wrong-line", "unknown evidence line"),
                ("http-503", "http", "HTTP 503"),
                ("timeout", "slow", "timed out"),
            ]:
                # В конфиг подставляем порт конкретной заглушки. После with она уже выключена.
                with test_server(behavior) as port:
                    mock.write_text(json.dumps({"port": port, "model": "mock", "timeout_seconds": 1}),
                                    encoding="utf-8")
                    error(name, bind, [], mock, expected)
            # Последний конфиг ещё указывает на порт выключенной заглушки. Так проверяем отказ соединения.
            error("offline-server", bind, [], mock, "local model unavailable")
            # Занимаем выходное имя заранее и сравниваем байты файла после отказа.
            published = results / "no-overwrite.md"
            original = b"# Existing report\n"
            with published.open("xb") as file:
                file.write(original)
            existing = subprocess.run(
                [str(exe), str(bind), str(published), "--config", str(config)],
                capture_output=True, encoding="utf-8", errors="replace", timeout=5)
            unchanged = published.read_bytes() == original
            entries.append(dict(case="no-overwrite", input=bind.name, exit_code=existing.returncode,
                                expected="reject occupied output and preserve bytes",
                                output_unchanged=unchanged, error=existing.stderr.strip(),
                                passed=existing.returncode == 1 and unchanged and
                                "output must be a new" in existing.stderr))

    # Режим x создаёт новый файл результатов и отклоняет повторное использование имени.
    with (results / "results.json").open("x", encoding="utf-8") as file:
        # dump пишет JSON сразу в файл. Отступы делают его читаемым, Unicode остаётся текстом.
        json.dump(entries, file, indent=2, ensure_ascii=False)
    for entry in entries:
        print(f"{entry['case']}: {'PASS' if entry['passed'] else 'FAIL'}")
    # all даёт True, если прошли все собранные проверки. Код 1 означает хотя бы один провал.
    return 0 if all(entry["passed"] for entry in entries) else 1


# При прямом запуске вызываем main. При импорте файла тесты сами не стартуют.
if __name__ == "__main__":
    # SystemExit превращает число из main в код завершения процесса.
    raise SystemExit(main())
