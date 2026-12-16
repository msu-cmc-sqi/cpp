"""Замер готового CLI на контрольных примерах с собственным локальным сервером."""

import json
from pathlib import Path
import socket
import subprocess
import sys
import time
import urllib.request


def main():
    root = Path(__file__).resolve().parents[1]
    build = root / "build"
    output = build / "evaluation"
    output.mkdir(exist_ok=True)
    subprocess.run([sys.executable, root / "tests/cli_tests.py", build / "cpp-explain", "--examples"], check=True)
    model = build / "models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf"
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    config = output / "config.json"
    config.write_text(json.dumps({"port": port}))
    command = [build / "llama/llama-server", "-m", model, "--alias", "cpp-explain",
               "--host", "127.0.0.1", "--port", str(port), "-c", "8192", "-t", "8",
               "-tb", "16", "-ngl", "0", "-np", "1", "--no-webui", "--jinja"]
    results = []
    with (output / "server.log").open("w") as log:
        start = time.monotonic()
        server = subprocess.Popen(command, stdout=log, stderr=log)
        try:
            client = urllib.request.build_opener(urllib.request.ProxyHandler({}))
            while time.monotonic() - start < 90 and server.poll() is None:
                try:
                    with client.open(f"http://127.0.0.1:{port}/health", timeout=2) as response:
                        if json.load(response)["status"] == "ok":
                            break
                except OSError:
                    pass
                time.sleep(0.2)
            else:
                raise RuntimeError("Проверьте build/evaluation/server.log")
            startup = round(time.monotonic() - start, 3)
            for case in json.loads((root / "tests/cases.json").read_text()):
                folder = build / "examples" / case["id"]
                groups = ["G1", "G2"] if case["id"] == "independent_errors" else ["G1"]
                for group in groups:
                    memory = output / "client.txt"
                    start = time.monotonic()
                    run = subprocess.run([
                        "/usr/bin/time", "-f", "%M", "-o", memory, build / "cpp-explain", "analyze",
                        "--log", folder / "diagnostics.txt", "--root", folder, "--group", group,
                        "--config", config, "--explain", "--format", "json",
                    ], capture_output=True, text=True, timeout=100)
                    seconds = round(time.monotonic() - start, 3)
                    selected = json.loads(run.stdout)["selection"]
                    lines = [item["line"] for item in selected["snippets"]]
                    target = case["diagnostics"][int(group[1:])-1]["line"] if case["diagnostics"] else 7
                    results.append({"id": case["id"], "group": group, "exit": run.returncode,
                                    "target": target, "lines": lines, "seconds": seconds,
                                    "cli_peak_kib": int(memory.read_text().splitlines()[-1]),
                                    "model_ms": round(selected.get("model_ms", 0)),
                                    "answer": selected.get("answer", selected.get("error"))})
                    print(case["id"], group, seconds, run.returncode, flush=True)
                    status = Path(f"/proc/{server.pid}/status").read_text()
                    peak = int(status.split("VmHWM:")[1].split()[0])
                    report = {"model": model.name, "startup_s": startup,
                              "server_peak_kib": peak, "results": results}
                    (output / "results.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
        finally:
            server.terminate()
            try:
                server.wait(timeout=15)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()
    return int(any(r["exit"] or r["lines"][:1] != [r["target"]] for r in results))


if __name__ == "__main__":
    sys.exit(main())
