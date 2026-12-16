"""Run CLI cases and save drafts for semantic review."""

import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter


def run_cases(binary, config, output):
    examples = Path(__file__).resolve().parents[1] / "examples"
    cases = json.loads((examples / "control_cases.json").read_text(encoding="utf-8"))
    report = []
    with TemporaryDirectory() as temporary:
        for case in cases:
            if "file" in case:
                transcript = examples / case["file"]
            else:
                transcript = Path(temporary) / f'{case["name"]}.txt'
                transcript.write_text("\n".join(case["turns"]), encoding="utf-8")
            start = perf_counter()
            result = subprocess.run(
                [str(binary.resolve()), "extract", str(transcript), "--config", str(config)],
                capture_output=True, text=True, encoding="utf-8", check=False,
            )
            row = {
                "case": case["name"],
                "seconds": round(perf_counter() - start, 2),
                "exit": result.returncode,
                "expected": case.get("expected", case.get("expected_error")),
            }
            if "expected_error" in case:
                passed = (
                    result.returncode != 0 and not result.stdout
                    and case["expected_error"] in result.stderr
                )
                row.update(result="pass" if passed else "fail", diagnostic=result.stderr.strip())
            elif result.returncode == 0:
                row.update(result="review", draft=json.loads(result.stdout))
            else:
                row.update(result="fail", diagnostic=result.stderr.strip())
            report.append(row)
            print(row["case"], row["result"], row["seconds"], flush=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(any(row["result"] == "fail" for row in report))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=Path("build/minutes"))
    parser.add_argument("--config", type=Path, default=Path("config.example.json"))
    parser.add_argument("--output", type=Path, default=Path("build/control-results.json"))
    args = parser.parse_args()
    raise SystemExit(run_cases(args.binary, args.config, args.output))
