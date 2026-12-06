"""Competition score table: Score = alpha*Q - beta*T - gamma*M - delta*R.

Runs chronos_nexus on each dataset with each planner and prints one Markdown
row per run with Q, T (seconds), M (peak MiB), R (operational cost and risk
index, 0-100) and the score for the given weights. Use it to see how the score
is formed and to compare planners (or two versions of the program) under the
same weights and the same budget.

    python tools/Score-Table.py --weights 1,0.1,0.01,0.1 \
        --planners greedy,auto work/datasets/Small work/datasets/Medium

A higher score is better. Runs use the launcher settings; --full adds the
forecast, events and construction options of the full-content experiments.
"""
import argparse
import csv
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / ("chronos_nexus.exe" if sys.platform == "win32" else "chronos_nexus")
LAUNCHER = ["--until-hours", "240", "--max-search-nodes", "16000000", "--max-candidates", "800000",
            "--planner-ms", "20000", "--search-ms", "5000", "--search-evaluations", "12"]
FULL = ["--react-to-events", "--forecast-days", "5", "--construction-budget", "2000"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("datasets", nargs="+", help="dataset directories")
    parser.add_argument("--weights", default="1,0,0,0", help="alpha,beta,gamma,delta (default 1,0,0,0: Score = Q)")
    parser.add_argument("--planners", default="auto", help="comma-separated planners, e.g. greedy,auto")
    parser.add_argument("--full", action="store_true", help="add forecast, events and construction options")
    parser.add_argument("--exe", default=str(EXE), help="program to run (to compare two builds)")
    args = parser.parse_args()
    print(f"Weights alpha,beta,gamma,delta = {args.weights}; Score = alpha*Q - beta*T - gamma*M - delta*R\n")
    print("| Dataset | Planner | Q | T (s) | M (MiB) | R | Score |")
    print("|---|---|---:|---:|---:|---:|---:|")
    with tempfile.TemporaryDirectory() as temp:
        for folder in args.datasets:
            for planner in args.planners.split(","):
                report = os.path.join(temp, "report.csv")
                command = [args.exe, "--dataset", folder, "--planner", planner, *LAUNCHER,
                           *(FULL if args.full else []), "--score-weights", args.weights,
                           "--summary", "--report", report]
                done = subprocess.run(command, capture_output=True, text=True)
                if done.returncode != 0:
                    sys.exit(f"{folder} ({planner}) failed: {done.stdout[-400:]}{done.stderr[-400:]}")
                with open(report, newline="") as handle:
                    r = next(csv.DictReader(handle))
                print(f"| {Path(folder).name} | {planner} | {float(r['civilization_quality']):.2f} | "
                      f"{float(r['total_ms']) / 1000:.2f} | {float(r['peak_memory_bytes']) / 2**20:.1f} | "
                      f"{float(r['operational_cost_index']):.2f} | {float(r['competition_score']):.2f} |")


if __name__ == "__main__":
    main()
