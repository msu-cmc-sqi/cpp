"""Deterministic CLI/HTTP boundary tests. The HTTP server here is a mock, not a real LLM."""
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

exe = str(Path(sys.argv[1]).resolve())
mode = "ok"
calls = []

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        calls.append(self.path)
        if mode == "timeout":
            time.sleep(2)
        status, body = 200, {"input_tokens": 100}
        if mode == "http_error":
            status, body = 503, {"error": "loading"}
        elif mode == "bad_count":
            body = {"input_tokens": -1}
        elif mode == "huge_count":
            body = {"input_tokens": 99999}
        elif not self.path.endswith("input_tokens"):
            sources = json.loads(request["messages"][-1]["content"])["sources"]
            selected = sources[0]
            evidence = {"evidence": [{"source_id": selected["source_id"], "quote": "Run CTest tests."}]}
            if mode == "forged_quote":
                evidence["evidence"][0]["quote"] = "Invented unsupported text"
            if mode == "forged_id":
                evidence["evidence"][0]["source_id"] = 999
            if mode == "refusal":
                evidence["evidence"] = []
            content = json.dumps(evidence)
            if mode == "bad_json":
                content = "{not json"
            body = {"choices": [{"finish_reason": "stop", "message": {"content": content}}],
                    "usage": {"prompt_tokens": 100, "completion_tokens": 20, "total_tokens": 120}}
            if mode == "missing_usage":
                del body["usage"]
            if mode == "truncated":
                body["choices"][0]["finish_reason"] = "length"
        data = json.dumps(body).encode()
        try:
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass

server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start()

try:
    with tempfile.TemporaryDirectory(prefix="folderqa-integration-", dir=Path.cwd()) as tmp:
        root = Path(tmp)
        (root / "documents").mkdir()
        (root / "documents/guide.md").write_text("Run CTest tests.\nBuild with CMake.\n", encoding="utf-8")
        (root / "documents/инструкция.md").write_text("Тесты запускаются командой ctest.\n", encoding="utf-8")
        cfg = {"documents": "documents", "index": "data/index.json", "server_url": f"http://127.0.0.1:{server.server_port}",
               "model": "mock", "context_size": 4096, "max_tokens": 256, "timeout_seconds": 1, "top_k": 4,
               "max_chunk_bytes": 2400, "max_file_bytes": 1048576, "max_total_bytes": 10485760}
        (root / "config.json").write_text(json.dumps(cfg), encoding="utf-8")

        def run(*args, expected=0):
            p = subprocess.run([exe, "--config", str(root / "config.json"), *args], cwd=root,
                               capture_output=True, text=True, encoding="utf-8", timeout=12)
            assert p.returncode == expected, (args, p.returncode, p.stdout, p.stderr)
            return p

        run("index")
        unicode_hits = json.loads(run("search", "ТЕСТЫ").stdout)
        assert unicode_hits[0]["path"] == "инструкция.md"
        run("ask", "CTest tests", "--out", "answer.json")
        answer = json.loads((root / "answer.json").read_text(encoding="utf-8"))
        assert answer["status"] == "answered" and answer["evidence"][0]["line_start"] == 1
        run("export", "answer.json", "--out", "answer.md")
        assert "guide.md:1" in (root / "answer.md").read_text(encoding="utf-8")
        saved = (root / "answer.json").read_bytes()
        for mode in ("bad_count", "huge_count", "http_error", "bad_json", "forged_id", "forged_quote", "missing_usage", "truncated", "timeout"):
            calls.clear()
            run("ask", "CTest tests", "--out", "answer.json", expected=1)
            assert (root / "answer.json").read_bytes() == saved, mode
            if mode in ("bad_count", "huge_count", "http_error"):
                assert all(path.endswith("input_tokens") for path in calls), calls
            print("PASS", mode, "preserves old report")
        mode = "refusal"
        run("ask", "CTest tests", "--out", "refusal.json")
        assert json.loads((root / "refusal.json").read_text())["status"] == "not_found"
        mode = "ok"
        calls.clear()
        run("ask", "quasars unicorns", "--out", "absent.json")
        assert calls == [], "No lexical matches should not call the server"
        run("ask", "", "--out", "bad.json", expected=1)
        run("ask", "CTest", "--out", "documents/guide.md", expected=1)
        if sys.platform == "win32":
            run("ask", "CTest", "--out", "DOCUMENTS/guide.md", expected=1)
        run("ask", "CTest", "--out", "data/index.json", expected=1)
        changed = json.loads((root / "answer.json").read_text())
        changed["evidence"][0]["line_start"] = 50
        (root / "forged.json").write_text(json.dumps(changed))
        run("export", "forged.json", "--out", "forged.md", expected=1)
        (root / "documents/guide.md").write_text("Run different tests.\n", encoding="utf-8")
        run("search", "tests", expected=1)
        run("index")
        run("search", "different")
        run("export", "answer.json", "--out", "old.md", expected=1)
        # A source link must never escape the selected corpus.
        outside = root / "outside.txt"
        outside.write_text("outside")
        link = root / "documents/link.md"
        try:
            link.symlink_to(outside)
        except OSError:
            print("SKIP symlink creation: platform/user privilege")
        else:
            run("index", expected=1)
            link.unlink()
        cfg["server_url"] = "http://127.0.0.1:1"
        (root / "config.json").write_text(json.dumps(cfg))
        run("ask", "different tests", "--out", "unavailable.json", expected=1)
        assert not (root / "unavailable.json").exists()
        print("PASS persistence, export, refusal, stale index, update, protected output, unavailable server")
finally:
    server.shutdown()
    server.server_close()
