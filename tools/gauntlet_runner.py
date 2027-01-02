#!/usr/bin/env python3
"""
NoteDesk Unified Qualification Gauntlet Runner (`./nob gauntlet`).

Orchestrates sequential, low-resource verification stations so limited environments
are never overloaded:
  1. Shakedown   — test_core + test_clint + ui_verify (116 scenarios)
  2. Crucible    — Expanded MCTS + Gentle CoW Multiverse (max 2 workers) + ddmin + Fast-Paint 0-diff
  3. Diff Oracle — Cross-engine differential fuzzing (Spreadsheets, Piece-Table/Undo, Diff Merge)
  4. Soak        — Cyclic open/edit/mode/close/trim RAM OLS slope + P99 frame-time gate
"""

from __future__ import annotations

import argparse
import pathlib
import subprocess
import sys
import time
from typing import List, Tuple

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
CORPUS_PATH = REPO_ROOT / "build" / "gauntlet" / "corpus.ndmcts"
STALL_PATH = REPO_ROOT / "build" / "gauntlet" / "stall_dump.json"


def run_stage(name: str, cmd: List[str]) -> Tuple[str, bool, float]:
    print(f"\n=== [GAUNTLET: {name}] {' '.join(cmd)} ===", flush=True)
    t0 = time.perf_counter()
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT))
    dt = time.perf_counter() - t0
    ok = proc.returncode == 0
    print(f"=== [GAUNTLET: {name}] {'PASS' if ok else 'FAIL'} ({dt:.1f}s) ===", flush=True)
    return name, ok, dt


def main(argv: List[str]) -> int:
    ap = argparse.ArgumentParser(prog="gauntlet_runner.py", description="NoteDesk Qualification Gauntlet")
    ap.add_argument("--shakedown", action="store_true", help="Run Shakedown only (test_core + test_clint + verify-ui)")
    ap.add_argument("--crucible", action="store_true", help="Run Crucible only (MCTS + gentle Multiverse)")
    ap.add_argument("--diff-fuzz", action="store_true", help="Run Cross-Engine Differential Oracle Fuzzer only")
    ap.add_argument("--soak", action="store_true", help="Run Cyclic RAM-slope Soak only")
    ap.add_argument("--steps", type=int, default=400, help="Crucible MCTS steps (default 400)")
    ap.add_argument("--seed", type=int, default=42099, help="Crucible seed (default 42099)")
    ap.add_argument("--mv-workers", type=int, default=2, choices=[1, 2], help="Max concurrent CoW Multiverse workers (1 or 2)")
    ap.add_argument("--soak-cycles", type=int, default=24, help="Cyclic soak iterations (default 24)")
    args = ap.parse_args(argv)

    run_all = not (args.shakedown or args.crucible or args.diff_fuzz or args.soak)
    CORPUS_PATH.parent.mkdir(parents=True, exist_ok=True)

    results: List[Tuple[str, bool, float]] = []
    t_total = time.perf_counter()

    if run_all or args.shakedown:
        results.append(run_stage("Shakedown", ["./nob", "--no-lint", "test"]))

    if run_all or args.crucible:
        results.append(run_stage("Crucible (MCTS + Multiverse)", [
            "./nob", "--no-lint", "fuzz-mcts", "--",
            f"--steps={args.steps}",
            f"--seed={args.seed}",
            "--multiverse",
            f"--mv-workers={args.mv_workers}",
            f"--corpus={CORPUS_PATH}",
            f"--stall-dump={STALL_PATH}",
        ]))

    if run_all or args.diff_fuzz:
        # Ensure test_mcts binary exists if user ran --diff-fuzz standalone
        if not (REPO_ROOT / "build" / "tests" / "release" / "test_mcts").exists():
            run_stage("Build test_mcts", ["./nob", "--no-lint", "fuzz-mcts", "--", "--no-stress", "--steps=1"])
        results.append(run_stage("Diff Oracle Fuzzer", [
            "python3", "tools/diff_oracle_fuzz.py", f"--seed={args.seed}",
        ]))

    if run_all or args.soak:
        results.append(run_stage("Soak (RAM OLS + P99)", [
            "./nob", "--no-lint", "fuzz-mcts", "--",
            "--no-stress",
            f"--soak={args.soak_cycles}",
        ]))

    total_s = time.perf_counter() - t_total
    passed = sum(1 for _, ok, _ in results if ok)
    print("\n================ GAUNTLET SCORECARD ================")
    for name, ok, dt in results:
        print(f"  [{'PASS' if ok else 'FAIL'}] {name:<32} {dt:6.1f}s")
    print(f"  TOTAL: {passed}/{len(results)} stations passed in {total_s:.1f}s")
    print("====================================================")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
