"""Real model evaluation. Run from project root; no third-party Python packages required."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import time

parser = argparse.ArgumentParser()
parser.add_argument("executable")
parser.add_argument("--server-pid", type=int)
parser.add_argument("--output", default="examples/results")
args = parser.parse_args()
exe = str(Path(args.executable).resolve())
out = Path(args.output)
out.mkdir(parents=True, exist_ok=True)

def peak_working_set(pid=None, process=None):
    if os.name != "nt":
        return None
    from ctypes import wintypes
    class Counters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in ("PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage",
            "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage")]
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    psapi = ctypes.WinDLL("psapi", use_last_error=True)
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    psapi.GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.POINTER(Counters), wintypes.DWORD]
    handle = process._handle if process is not None else kernel.OpenProcess(0x410, False, pid)
    if not handle:
        raise OSError(ctypes.get_last_error(), "Cannot query process memory")
    try:
        counters = Counters()
        counters.cb = ctypes.sizeof(counters)
        if not psapi.GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb):
            raise OSError(ctypes.get_last_error(), "Cannot read process memory")
        return counters.PeakWorkingSetSize
    finally:
        if process is None:
            kernel.CloseHandle(handle)

def run(*arguments):
    start = time.perf_counter()
    p = subprocess.Popen([exe, *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8")
    stdout, stderr = p.communicate(timeout=150)
    peak = peak_working_set(process=p)
    return {"exit": p.returncode, "stdout": stdout, "stderr": stderr,
            "wall_ms": (time.perf_counter() - start) * 1000, "client_peak_working_set_bytes": peak}

indexed = run("index")
if indexed["exit"]:
    raise RuntimeError(indexed)
cases = json.loads(Path("examples/cases.json").read_text(encoding="utf-8"))
records = []
for case in cases:
    search_result = run("search", case["question"])
    hits = json.loads(search_result["stdout"]) if not search_result["exit"] else []
    found_paths = {h["path"] for h in hits}
    recall = (len(set(case["paths"]) & found_paths) / len(set(case["paths"]))) if case["paths"] else None
    report_file = out / f"case-{case['id']}.json"
    # Never allow an old result from a failed rerun to count as a new answer.
    if report_file.exists():
        report_file.unlink()
    result = run("ask", case["question"], "--out", str(report_file))
    report = json.loads(report_file.read_text(encoding="utf-8")) if result["exit"] == 0 else None
    quote_valid = True
    if report:
        for e in report["evidence"]:
            lines = (Path("examples/documents") / e["path"]).read_text(encoding="utf-8").splitlines()
            piece = "\n".join(lines[e["line_start"] - 1:e["line_end"]])
            quote_valid = quote_valid and e["quote"] in piece
    quotes = "\n".join(e["quote"] for e in report["evidence"]).casefold() if report else ""
    actual_paths = {e["path"] for e in report["evidence"]} if report else set()
    passed = bool(report and report["status"] == case["expected"] and quote_valid and
                  all(x.casefold() in quotes for x in case["contains"]) and set(case["paths"]).issubset(actual_paths))
    records.append({"case": case, "recall_at_k": recall, "passed": passed,
                    "all_citations_verified": quote_valid if report else None, "report": report, **result})
    print(case["id"], "PASS" if passed else "FAIL", f"{result['wall_ms']:.0f} ms", flush=True)
normal = [r for r in records if not r["case"].get("challenge")]
recalls = [r["recall_at_k"] for r in normal if r["recall_at_k"] is not None]
negative = [r for r in normal if r["case"]["expected"] == "not_found"]
generated = [r for r in normal if r["report"] and r["report"]["usage"]]
summary = {
    "run_local_time": time.strftime("%Y-%m-%d %H:%M:%S %z"), "platform": platform.platform(),
    "retrieval": "TF-IDF cosine", "chunking": "paragraphs", "model": "Qwen2.5-0.5B-Instruct Q4_K_M", "server_build": "b11788", "context": 4096, "threads": 4,
    "normal_passed": sum(r["passed"] for r in normal), "normal_total": len(normal),
    "accuracy": sum(r["passed"] for r in normal) / len(normal),
    "mean_recall_at_k": statistics.mean(recalls),
    "correct_refusals": sum(r["passed"] for r in negative), "negative_cases": len(negative),
    "first_case_wall_ms": records[0]["wall_ms"], "median_generated_wall_ms": statistics.median(r["wall_ms"] for r in generated) if generated else None,
    "max_client_peak_working_set_bytes": max((r["client_peak_working_set_bytes"] or 0) for r in records),
    "server_peak_working_set_bytes": peak_working_set(pid=args.server_pid) if args.server_pid else None,
    "memory_method": "Windows GetProcessMemoryInfo PeakWorkingSetSize; client per process, server since startup. Resident high-water mark, not total committed virtual memory.",
    "records": records}
(out / "evaluation.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
rows = ["# Фактические контрольные примеры", "", "| № | Вопрос | Ожидается | Фактически | Итог | мс |", "|---|---|---|---|---|---|"]
for r in records:
    actual = r["report"]["status"] if r["report"] else "error: " + r["stderr"].strip().replace("|", "/")
    rows.append(f"| {r['case']['id']} | {r['case']['question']} | {r['case']['expected']} | {actual} | {'PASS' if r['passed'] else 'FAIL'} | {r['wall_ms']:.0f} |")
rows.extend(["", f"Основные: {summary['normal_passed']}/{summary['normal_total']}. Recall@k: {summary['mean_recall_at_k']:.3f}.",
             "", "13–14 — отдельные трудные случаи, в основной метрике не учитываются. Критерии, цитаты, stderr, usage и память для каждого случая — в evaluation.json."])
(out / "RESULTS.md").write_text("\n".join(rows) + "\n", encoding="utf-8")
print("Saved", out / "evaluation.json", flush=True)
