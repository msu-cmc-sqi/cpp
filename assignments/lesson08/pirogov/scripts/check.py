"""Runs the CLI in a temporary directory. Python is only needed for these checks."""
import argparse
import http.server
import json
from pathlib import Path
import subprocess
import tempfile
import threading
import time


args_parser = argparse.ArgumentParser()
args_parser.add_argument("app", type=Path)
args_parser.add_argument("--model-port", type=int)
args = args_parser.parse_args()
app = args.app.resolve()
examples = Path(__file__).resolve().parents[1] / "examples"


class FakeModel(http.server.BaseHTTPRequestHandler):
    reply = ""
    delay = 0

    def log_message(self, *_):
        pass

    def do_POST(self):
        self.rfile.read(int(self.headers["Content-Length"]))
        time.sleep(self.delay)
        body = json.dumps({"choices": [{"finish_reason": "stop",
                            "message": {"content": self.reply}}]}).encode()
        try:
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except ConnectionError:
            pass


def run(config, command, *params, user_input=""):
    return subprocess.run([app, config, command, *params], input=user_input,
                          encoding="utf-8", capture_output=True, timeout=100)


def expect(condition, label):
    if not condition:
        raise RuntimeError(label)
    print("PASS", label)


def check_errors(config, deck):
    note = examples / "04-one.txt"
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), FakeModel) as server:
        port = server.server_port
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        config.write_text(json.dumps({"port": port, "deck": "deck.json",
                                      "model": "note-cards", "timeout_seconds": 1}))
        try:
            original = deck.read_bytes()
            for label, reply in [
                ("bad JSON", "{no"),
                ("line outside note", '{"cards":[{"line":2,"question":"Q?"}]}'),
                ("wrong field type", '{"cards":[{"line":1,"question":5}]}'),
            ]:
                FakeModel.reply = reply
                result = run(config, "import", note)
                expect(result.returncode == 1 and original == deck.read_bytes(), label)
            FakeModel.delay = 2
            result = run(config, "import", note)
            expect(result.returncode == 1 and original == deck.read_bytes()
                   and "Нет ответа от локальной модели" in result.stderr, "read timeout")
        finally:
            server.shutdown()
            worker.join()
    result = run(config, "import", note)
    expect(result.returncode == 1 and original == deck.read_bytes(), "server unavailable")


def check_cli(folder):
    config = folder / "config.json"
    deck = folder / "deck.json"
    note = examples / "04-one.txt"
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), FakeModel) as server:
        config.write_text(json.dumps({"port": server.server_port, "deck": "deck.json",
                                      "model": "note-cards", "timeout_seconds": 1}))
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            FakeModel.reply = '{"cards":[{"line":1,"question":"Q?"},{"line":1,"question":"Q2?"}]}'
            result = run(config, "import", note, user_input="\n\n")
            expect(result.returncode == 0 and not deck.exists(), "reject suggestions")
            result = run(config, "import", note, user_input="2\nMinutes?\n90\n\n")
            expect(result.returncode == 0 and not deck.exists(), "reject unsupported answer edit")
            result = run(config, "import", note, user_input="2\nMinutes?\n60\n1\n1\n")
            if result.returncode != 0:
                raise RuntimeError(result.stderr)
            cards = json.loads(deck.read_text(encoding="utf-8"))["cards"]
            expect(len(cards) == 1 and cards[0]["answer"] == "60"
                   and cards[0]["question"] == "Minutes?", "edit and deduplicate")
        finally:
            server.shutdown()
            worker.join()
    result = run(config, "study", user_input="\n3\n")
    updated = json.loads(deck.read_text(encoding="utf-8"))["cards"][0]
    expect(result.returncode == 0 and updated["reviews"] == 1
           and updated["due"] - cards[0]["due"] == 7, "save review and next day")
    result = run(config, "list")
    expect(result.returncode == 0 and "повторений: 1" in result.stdout, "reload after restart")
    result = run(config, "study", user_input="\n1\n")
    expect("Оценено карточек: 0" in result.stdout, "skip future reviews")
    output = folder / "cards.txt"
    result = run(config, "export", output)
    expect(result.returncode == 0 and "Ответ: 60" in output.read_text(encoding="utf-8"), "export")
    result = run(config, "export", output)
    expect(result.returncode == 1, "reject overwrite")
    result = run(config, "import", examples / "07-empty.md")
    expect(result.returncode == 1 and "В конспекте нет текста" in result.stderr, "empty note")
    result = run(config, "import", folder / "missing.txt")
    expect(result.returncode == 1 and "Не удалось открыть" in result.stderr, "missing note")
    bad_config = folder / "bad.json"
    bad_config.write_text('{"port": -1,"deck":"deck.json","model":"note-cards","timeout_seconds":1}')
    expect(run(bad_config, "list").returncode == 1, "invalid config")
    check_errors(config, deck)
    deck.write_text("{bad")
    expect(run(config, "list").returncode == 1 and deck.read_text() == "{bad", "damaged deck")


def measure_model(folder, port):
    for note in sorted(examples.iterdir()):
        config = folder / "config.json"
        deck = folder / (note.stem + ".json")
        config.write_text(json.dumps({"port": port, "deck": deck.name,
                                      "model": "note-cards", "timeout_seconds": 90}))
        result = run(config, "import", note, user_input="1\n" * 3)
        print(f"\n--- {note.name}, exit={result.returncode} ---")
        print(result.stdout.strip())
        print(result.stderr.strip())


with tempfile.TemporaryDirectory(prefix="note-cards-") as directory:
    if args.model_port is None:
        check_cli(Path(directory))
    else:
        measure_model(Path(directory), args.model_port)
