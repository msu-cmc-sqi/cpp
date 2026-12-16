"""Проверки исходников, экспорта и ошибок локальной модели без GGUF."""

from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

binary = Path(sys.argv[1]).resolve()
answer = {"explanation": "Причина", "suggestion": "Проверить", "missing_context": "Нет",
          "evidence_ids": ["S1"]}


class Server(BaseHTTPRequestHandler):
    def do_POST(self):
        self.server.request_body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        self.send_response(self.server.code)
        self.end_headers()
        if self.server.delay:
            time.sleep(1.3)
            return
        self.wfile.write(self.server.body)

    def log_message(self, *args):
        pass


def response(data, finish="stop"):
    content = json.dumps(data) if isinstance(data, dict) else data
    return json.dumps({"choices": [{"message": {"content": content}, "finish_reason": finish}]}).encode()


def run(*args, expected=0):
    process = subprocess.run([binary, "analyze", "--log", log, "--config", config, "--format", "json",
                              "--root", root, *args], text=True, capture_output=True, timeout=6)
    if process.returncode != expected:
        raise RuntimeError(f"{args}: {process.returncode}, {process.stdout} {process.stderr}")
    if expected != 1:
        return json.loads(process.stdout)["selection"]


with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    root = tmp / "src"
    root.mkdir()
    build = tmp / "build"
    build.mkdir()
    log = tmp / "log"
    config = tmp / "config.json"
    config.write_text("{}")
    source = root / "тест.cpp"
    original = "// test\r\nint число;\r\n// end"
    source.write_text(original)
    log.write_text("bad.cpp:1: warning: unrelated\n../src/тест.cpp:2:1: error: issue\n")
    selected = run("--build-dir", build)
    assert selected["group"] == "G2"
    assert selected["snippets"][0]["lines"][1] == {"number": 2, "text": "int число;"}
    assert run("--group", "G1")["skipped"]
    run("--group", "G3", expected=1)
    run("--build-dir", source, expected=1)
    outside = tmp / "src-other"
    outside.mkdir()
    secret = outside / "other.cpp"
    secret.write_text("DO NOT INCLUDE")
    (root / "link.cpp").symlink_to(secret)
    (root / "binary.cpp").write_bytes(b"\xff")
    (root / "big.cpp").write_bytes(b"x" * (1024*1024+1))
    (root / ".env").write_text("DO NOT INCLUDE")
    for path in [secret, "../src-other/other.cpp", "link.cpp", ".env", "binary.cpp", "big.cpp",
                 "absent.cpp", "<built-in>", "тест.cpp"]:
        line = 4 if path == "тест.cpp" else 1
        log.write_text(f"{path}:{line}: error: issue\n")
        result = run("--explain", expected=3)
        assert not result["snippets"] and result["skipped"] and "model_ms" not in result
        assert "DO NOT INCLUDE" not in str(result)
    log.write_text(f"{source}:2: error: issue\nother.cpp:1: error: unrelated\n")
    with HTTPServer(("127.0.0.1", 0), Server) as server:
        config.write_text(json.dumps({"port": server.server_port, "timeout_seconds": 1}))
        server.code = 200
        server.delay = False
        server.body = response(answer)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        output = tmp / "report"
        assert run("--explain", "--out", output)["answer"] == answer
        assert "unrelated" not in str(server.request_body)
        assert "int число;" in str(server.request_body)
        assert json.loads((output / "report.json").read_text())["selection"]["answer"] == answer
        assert "Причина" in (output / "report.md").read_text()
        run("--out", output, expected=1)
        for body in [b"oops", b"x"*270000, response("invalid"), response(answer, "length"),
                     response('{"explanation":"other",' + json.dumps(answer)[1:]), response({}), response(dict(answer, extra=1)), response(dict(answer, suggestion=" ")),
                     response(dict(answer, explanation=None)), response(dict(answer, explanation="\x1b")),
                     response(dict(answer, evidence_ids=[])), response(dict(answer, evidence_ids=["S2"])),
                     response(dict(answer, evidence_ids=["S1", "S1"]))]:
            server.body = body
            result = run("--explain", expected=3)
            assert result["error"] and "answer" not in result
        server.code = 503
        assert "503" in run("--explain", expected=3)["error"]
        server.code = 200
        server.delay = True
        assert run("--explain", expected=3)["model_ms"] >= 900
        server.shutdown()
    partial = tmp / "partial"
    assert run("--explain", "--out", partial, expected=3)["error"]
    assert "issue" in (partial / "report.md").read_text()
    assert source.read_bytes() == original.encode()
    print("OK: границы каталога, выбор группы, запрос, проверка ответа, ошибки и экспорт")
