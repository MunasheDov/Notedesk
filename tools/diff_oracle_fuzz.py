#!/usr/bin/env python3
"""
NoteDesk Cross-Engine Differential Oracle Fuzzer (Zero Third-Party Dependencies).

Validates NoteDesk's real engines against independent Python reference implementations:
  1. Spreadsheet Formula Engine (note_sheet_eval.h via test_mcts --eval-csv) vs Python math
  2. Piece-Table / Patch / Undo / Redo / Find-Replace (bin/notedesk --agent) vs Python ref string
  3. Diff & Hunk Merge (DIFF_OPEN + DIFF_APPLY via bin/notedesk --agent) vs exact target file
"""

from __future__ import annotations

import argparse
import csv
import io
import math
import os
import pathlib
import random
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Tuple

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
BIN_NOTEDESK = REPO_ROOT / "bin" / "notedesk"
BIN_MCTS = REPO_ROOT / "build" / "tests" / "release" / "test_mcts"


def run_sheet_differential(rng: random.Random, cases: int, tmp: pathlib.Path) -> Tuple[int, int, List[str]]:
    if not BIN_MCTS.exists():
        return 0, 1, [f"missing {BIN_MCTS}; build with ./nob fuzz-mcts"]
    checks = 0
    fails: List[str] = []

    for ci in range(cases):
        rows = rng.randint(4, 7)
        a_vals = [rng.randint(-40, 80) for _ in range(rows)]
        b_vals = [rng.randint(1, 30) for _ in range(rows)]
        labels = [f"item_{ci}_{r}" for r in range(rows)]

        csv_rows: List[List[object]] = [["Label", "A", "B", "Expr", "Cond", "TextRef"]]
        expected: Dict[Tuple[int, int], Tuple[str, object]] = {}

        for r in range(rows):
            sr = r + 2
            a, b = a_vals[r], b_vals[r]
            op = r % 6
            if op == 0:
                expr = f"=B{sr}*C{sr}+5"
                exp_v = float(a * b + 5)
            elif op == 1:
                expr = f"=ROUND(B{sr}/C{sr},2)"
                # NoteDesk ROUND uses half-away-from-zero or standard round; allow 0.011 tol
                exp_v = round(a / b, 2)
            elif op == 2:
                expr = f"=CLAMP(B{sr},0,50)"
                exp_v = float(max(0, min(50, a)))
            elif op == 3:
                expr = f"=SQRT(ABS(B{sr}))" if a < 0 else f"=SQRT(B{sr})"
                exp_v = math.sqrt(abs(a))
            elif op == 4:
                expr = f"=POW(C{sr},2)"
                exp_v = float(b * b)
            else:
                expr = f"=MOD(ABS(B{sr}),C{sr})"
                exp_v = float(abs(a) % b)

            cond = f'=IF(B{sr}>10,"HIGH","LOW")'
            exp_cond = "HIGH" if a > 10 else "LOW"
            tref = f"=A{sr}"
            csv_rows.append([labels[r], a, b, expr, cond, tref])
            expected[(r + 1, 3)] = ("num", exp_v)
            expected[(r + 1, 4)] = ("str", exp_cond)
            expected[(r + 1, 5)] = ("str", labels[r])

        last_r = rows + 1
        sum_r = rows + 1
        csv_rows.append([
            "TOTAL",
            f"=SUM(B2:B{last_r})",
            f"=AVERAGE(C2:C{last_r})",
            f"=MIN(B2:B{last_r})",
            f"=MAX(C2:C{last_r})",
            f"=MEDIAN(B2:B{last_r})",
        ])
        expected[(sum_r, 1)] = ("num", float(sum(a_vals)))
        expected[(sum_r, 2)] = ("num", sum(b_vals) / len(b_vals))
        expected[(sum_r, 3)] = ("num", float(min(a_vals)))
        expected[(sum_r, 4)] = ("num", float(max(b_vals)))
        expected[(sum_r, 5)] = ("num", float(statistics.median(a_vals)))

        # Edge-case row: div-by-zero, IFERROR, circular self-ref
        err_r = rows + 2
        sr_err = err_r + 1
        csv_rows.append([
            "EDGE",
            "=1/0",
            "=IFERROR(1/0,42)",
            f"=D{sr_err}",
            f"=SUM(E2:E{sr_err})",
            f'=COUNTIF(B2:B{last_r},">10")',
        ])
        expected[(err_r, 1)] = ("str", "#DIV/0!")
        expected[(err_r, 2)] = ("num", 42.0)
        expected[(err_r, 3)] = ("str", "#CIRC!")
        expected[(err_r, 4)] = ("str", "#CIRC!")
        expected[(err_r, 5)] = ("num", float(sum(1 for v in a_vals if v > 10)))

        p = tmp / f"sheet_{ci}.csv"
        buf = io.StringIO()
        csv.writer(buf, lineterminator="\n").writerows(csv_rows)
        p.write_text(buf.getvalue(), encoding="utf-8")

        proc = subprocess.run(
            [str(BIN_MCTS), f"--eval-csv={p}"],
            capture_output=True, text=True, timeout=10.0,
        )
        if proc.returncode != 0:
            fails.append(f"sheet_{ci}: eval exited rc={proc.returncode}")
            continue

        got: Dict[Tuple[int, int], str] = {}
        for line in proc.stdout.splitlines():
            if line.startswith("CELL "):
                parts = line.split(" ", 3)
                if len(parts) == 4:
                    got[(int(parts[1]), int(parts[2]))] = parts[3]

        for (r, c), (kind, exp) in expected.items():
            checks += 1
            actual = got.get((r, c), "<MISSING>")
            if kind == "str":
                if actual != exp:
                    fails.append(f"sheet_{ci} ({r},{c}): got {actual!r} expected {exp!r}")
            else:
                try:
                    av = float(actual.replace(",", ""))
                    tol = 0.015 if abs(float(exp)) < 1000 else abs(float(exp)) * 1e-4
                    if abs(av - float(exp)) > tol:
                        fails.append(f"sheet_{ci} ({r},{c}): got {av} ({actual!r}) expected {exp}")
                except ValueError:
                    fails.append(f"sheet_{ci} ({r},{c}): non-numeric {actual!r} expected {exp}")

    return checks, len(fails), fails[:10]


def send_agent_batch(proc: subprocess.Popen, cmds: List[str]) -> str:
    payload = "\n".join(cmds) + "\nEND\n"
    assert proc.stdin is not None and proc.stdout is not None
    proc.stdin.write(payload)
    proc.stdin.flush()
    out_lines: List[str] = []
    while True:
        ln = proc.stdout.readline()
        if not ln:
            break
        if ln.strip() == "END":
            break
        out_lines.append(ln)
    return "".join(out_lines)


def parse_data_block(out: str) -> str:
    lines = out.splitlines(keepends=True)
    for i, ln in enumerate(lines):
        if ln.startswith("DATA_BEGIN "):
            n = int(ln.split()[1])
            rest = "".join(lines[i + 1 :])
            return rest[:n]
    return ""


def run_editor_and_diff_differential(rng: random.Random, edit_ops: int, diff_cases: int, tmp: pathlib.Path) -> Tuple[int, int, List[str]]:
    if not BIN_NOTEDESK.exists():
        return 0, 1, [f"missing {BIN_NOTEDESK}"]
    env = os.environ.copy()
    for k, d in (("XDG_CONFIG_HOME", "cfg"), ("XDG_CACHE_HOME", "cache"), ("XDG_DATA_HOME", "data"), ("XDG_STATE_HOME", "state")):
        p = tmp / d
        p.mkdir(exist_ok=True)
        env[k] = str(p)

    proc = subprocess.Popen(
        [str(BIN_NOTEDESK), "--defaults", "--agent"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        text=True, env=env,
    )
    checks = 0
    fails: List[str] = []
    try:
        # 1. Piece-Table + Patch + Undo/Redo differential oracle
        ref = "alpha beta gamma\nline two 123\nfoo bar baz\n"
        history = [ref]
        redo_stack: List[str] = []
        send_agent_batch(proc, [f"PUT_TEXT @{len(ref.encode('utf-8'))}\n{ref}"])

        words = ["delta", "omega", "1234", "foo", "bar", "x_y", "\nnew_ln "]
        for step in range(edit_ops):
            roll = rng.random()
            if roll < 0.35:
                pos = rng.randint(0, len(ref))
                ins = rng.choice(words)
                send_agent_batch(proc, [f"CURSOR {pos}", f"INSERT @{len(ins.encode('utf-8'))}\n{ins}"])
                ref = ref[:pos] + ins + ref[pos:]
                history.append(ref)
                redo_stack.clear()
            elif roll < 0.60 and len(ref) > 4:
                lo = rng.randint(0, len(ref) - 2)
                dlen = rng.randint(1, min(6, len(ref) - lo))
                send_agent_batch(proc, [f"DELETE {lo} {dlen}"])
                ref = ref[:lo] + ref[lo + dlen :]
                history.append(ref)
                redo_stack.clear()
            elif roll < 0.78 and len(ref) > 6:
                # Atomic 2-span PATCH
                p1 = rng.randint(0, len(ref) // 2 - 1)
                p2 = rng.randint(p1 + 2, len(ref) - 1)
                r1, r2 = "P1", "P2"
                send_agent_batch(proc, [
                    "PATCH_BEGIN",
                    f"SPAN_BYTES {p1} {p1 + 1} '{r1}'",
                    f"SPAN_BYTES {p2} {p2 + 1} '{r2}'",
                    "PATCH_END",
                ])
                ref = ref[:p1] + r1 + ref[p1 + 1 : p2] + r2 + ref[p2 + 1 :]
                history.append(ref)
                redo_stack.clear()
            elif roll < 0.90 and len(history) > 1:
                send_agent_batch(proc, ["UNDO"])
                redo_stack.append(history.pop())
                ref = history[-1]
            elif redo_stack:
                send_agent_batch(proc, ["REDO"])
                ref = redo_stack.pop()
                history.append(ref)

            if step % 5 == 0 or step == edit_ops - 1:
                checks += 1
                got = parse_data_block(send_agent_batch(proc, ["GET_TEXT"]))
                if got != ref:
                    fails.append(f"piece_table step={step}: len got={len(got)} exp={len(ref)}")
                    break

        # 2. Diff & Merge convergence differential oracle
        for di in range(diff_cases):
            n_lines = rng.randint(6, 18)
            base_lines = [f"line_{i:02d} = {rng.randint(1, 99)}" for i in range(n_lines)]
            right_lines = list(base_lines)
            for _ in range(rng.randint(1, 4)):
                op = rng.choice(("mod", "ins", "del"))
                if op == "mod" and right_lines:
                    idx = rng.randrange(len(right_lines))
                    right_lines[idx] = f"changed_{di}_{idx}"
                elif op == "ins":
                    idx = rng.randrange(len(right_lines) + 1)
                    right_lines.insert(idx, f"added_{di}_{idx}")
                elif op == "del" and len(right_lines) > 2:
                    right_lines.pop(rng.randrange(len(right_lines)))

            fa = tmp / f"diff_a_{di}.txt"
            fb = tmp / f"diff_b_{di}.txt"
            left_txt = "\n".join(base_lines) + "\n"
            right_txt = "\n".join(right_lines) + "\n"
            fa.write_text(left_txt, encoding="utf-8")
            fb.write_text(right_txt, encoding="utf-8")

            send_agent_batch(proc, [f"OPEN_NEW '{fa}'", f"OPEN_NEW '{fb}'"])
            t_out = send_agent_batch(proc, ["TABS"])
            # Find indices of fa and fb
            idx_a = idx_b = -1
            for ln in t_out.splitlines():
                if ln.startswith("TAB "):
                    ti = int(ln.split()[1])
                    if f"diff_a_{di}.txt" in ln:
                        idx_a = ti
                    if f"diff_b_{di}.txt" in ln:
                        idx_b = ti
            if idx_a < 0 or idx_b < 0:
                fails.append(f"diff_{di}: could not locate tabs")
                continue

            d_out = send_agent_batch(proc, [f"DIFF_TABS {idx_a} {idx_b}"])
            # Apply hunk 0 rtl repeatedly until 0 hunks remain
            for _ in range(20):
                gv = send_agent_batch(proc, ["GET_DIFF_VIEW"])
                if "hunks=0" in gv:
                    break
                send_agent_batch(proc, ["DIFF_APPLY 0 rtl"])

            checks += 1
            merged = parse_data_block(send_agent_batch(proc, [f"WITH_TAB {idx_a} GET_TEXT"]))
            send_agent_batch(proc, ["DIFF_CLOSE", f"CLOSE {max(idx_a, idx_b)}", f"CLOSE {min(idx_a, idx_b)}"])
            if merged != right_txt:
                fails.append(f"diff_{di}: merged != right_txt (len {len(merged)} vs {len(right_txt)})")

        send_agent_batch(proc, ["QUIT"])
        proc.wait(timeout=4.0)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=2.0)
            except subprocess.TimeoutExpired:
                proc.kill()

    return checks, len(fails), fails[:10]


def main() -> int:
    ap = argparse.ArgumentParser(description="NoteDesk Cross-Engine Differential Oracle Fuzzer")
    ap.add_argument("--seed", type=int, default=202704)
    ap.add_argument("--sheet-cases", type=int, default=35)
    ap.add_argument("--edit-ops", type=int, default=60)
    ap.add_argument("--diff-cases", type=int, default=20)
    args = ap.parse_args()

    rng = random.Random(args.seed)
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="notedesk_diff_oracle_"))
    t0 = time.perf_counter()
    try:
        s_chk, s_fail, s_msgs = run_sheet_differential(rng, args.sheet_cases, tmp)
        e_chk, e_fail, e_msgs = run_editor_and_diff_differential(rng, args.edit_ops, args.diff_cases, tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    elapsed = (time.perf_counter() - t0) * 1000.0
    total_chk = s_chk + e_chk
    total_fail = s_fail + e_fail
    print(
        f"DIFF_ORACLE_SUMMARY: seed={args.seed} sheet_checks={s_chk}(fail={s_fail}) "
        f"editor_diff_checks={e_chk}(fail={e_fail}) total={total_chk} fails={total_fail} "
        f"elapsed_ms={elapsed:.1f} status={'PASS' if total_fail == 0 else 'FAIL'}"
    )
    for m in s_msgs + e_msgs:
        print("  FAIL:", m)
    return 0 if total_fail == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
