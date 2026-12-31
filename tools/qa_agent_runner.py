#!/usr/bin/env python3
"""
NoteDesk Agent QA Runner (Wave 14A).

Zero-third-party-dependency Python 3 harness for:
  - --list                                  List curated usability QA tasks
  - --dry-run [--live] [--task <id>]        Smoke-validate fixtures, agent IPC,
                                            plugins, latency, and zero zombies
  - --setup-task <id> --out-dir <dir>       Materialize isolated sandbox + live IPC
  - --verify-task <id> --out-dir <dir>      Verify post-task criteria & clean up

Strictly isolates XDG_CONFIG_HOME / XDG_CACHE_HOME so user config is never touched.
"""

from __future__ import annotations

import argparse
import atexit
import csv
import datetime as dt
import hashlib
import json
import os
import pathlib
import shutil
import signal
import sqlite3
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Tuple

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_TASKS_FILE = REPO_ROOT / "tests" / "qa_tasks.json"
DEFAULT_BIN = REPO_ROOT / "bin" / "notedesk"
REPORT_DIR = REPO_ROOT / "build" / "qa"

_ACTIVE_PROCS: List[subprocess.Popen] = []
_TEMP_DIRS: List[pathlib.Path] = []


def _cleanup_registered() -> None:
    for proc in list(_ACTIVE_PROCS):
        try:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=1.5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=1.5)
        except OSError:
            pass
    _ACTIVE_PROCS.clear()
    for d in list(_TEMP_DIRS):
        try:
            if d.exists():
                shutil.rmtree(d, ignore_errors=True)
        except OSError:
            pass
    _TEMP_DIRS.clear()


def _signal_handler(signum: int, _frame: Any) -> None:
    _cleanup_registered()
    sys.exit(128 + signum)


def register_cleanup_handlers() -> None:
    atexit.register(_cleanup_registered)
    for sig in (signal.SIGINT, signal.SIGTERM):
        try:
            signal.signal(sig, _signal_handler)
        except (ValueError, OSError):
            pass


def load_tasks(path: pathlib.Path) -> List[Dict[str, Any]]:
    data = json.loads(path.read_text(encoding="utf-8"))
    tasks = data.get("tasks", [])
    if not isinstance(tasks, list) or not tasks:
        raise RuntimeError(f"No tasks found in {path}")
    return tasks


def find_task(tasks: List[Dict[str, Any]], task_id: str) -> Dict[str, Any]:
    for t in tasks:
        if t.get("id") == task_id:
            return t
    known = ", ".join(t.get("id", "?") for t in tasks)
    raise RuntimeError(f"Unknown task '{task_id}'. Available: {known}")


def quote_agent_arg(val: str) -> str:
    return "'" + val.replace("'", "''") + "'"


def sha256_file(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def make_isolated_env(sandbox_dir: pathlib.Path) -> Dict[str, str]:
    xdg_cfg = sandbox_dir / "xdg_config"
    xdg_cache = sandbox_dir / "xdg_cache"
    xdg_data = sandbox_dir / "xdg_data"
    xdg_state = sandbox_dir / "xdg_state"
    for p in (xdg_cfg, xdg_cache, xdg_data, xdg_state):
        p.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["XDG_CONFIG_HOME"] = str(xdg_cfg)
    env["XDG_CACHE_HOME"] = str(xdg_cache)
    env["XDG_DATA_HOME"] = str(xdg_data)
    env["XDG_STATE_HOME"] = str(xdg_state)
    return env


def materialize_fixtures(
    task: Dict[str, Any], workspace_dir: pathlib.Path
) -> Tuple[List[str], Dict[str, str]]:
    workspace_dir.mkdir(parents=True, exist_ok=True)
    created: List[str] = []
    hashes: Dict[str, str] = {}
    for fx in task.get("fixtures", []):
        rel = fx["path"]
        dst = workspace_dir / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        ftype = fx.get("type", "text")
        if ftype == "sqlite":
            if dst.exists():
                dst.unlink()
            conn = sqlite3.connect(str(dst))
            try:
                for stmt in fx.get("sql", []):
                    conn.execute(stmt)
                conn.commit()
            finally:
                conn.close()
        elif ftype == "text":
            dst.write_text(fx.get("content", ""), encoding="utf-8")
        else:
            raise RuntimeError(f"Unsupported fixture type '{ftype}' for {rel}")
        created.append(str(dst))
        hashes[rel] = sha256_file(dst)
    return created, hashes


def parse_agent_kv(output: str) -> Dict[str, str]:
    kv: Dict[str, str] = {}
    for raw in output.splitlines():
        line = raw.strip()
        if not line or line.startswith(("OK ", "ERR ", "PLUGIN ", "END")):
            continue
        if "=" in line:
            k, v = line.split("=", 1)
            k = k.strip()
            v = v.strip()
            if len(v) >= 2 and v[0] == '"' and v[-1] == '"':
                v = v[1:-1]
            kv[k] = v
    return kv


def parse_count_line(output: str, prefix: str) -> Optional[int]:
    for raw in output.splitlines():
        line = raw.strip()
        if line.startswith(prefix):
            for tok in line.split():
                if tok.startswith("count="):
                    try:
                        return int(tok.split("=", 1)[1])
                    except ValueError:
                        return None
    return None


def can_run_live_gui() -> Tuple[bool, List[str]]:
    if os.environ.get("DISPLAY"):
        return True, []
    xvfb = shutil.which("xvfb-run")
    if xvfb:
        return True, [xvfb, "-a"]
    return False, []


def is_pid_zombie_or_alive(pid: int) -> Tuple[bool, bool]:
    """Return (alive, is_zombie) for a PID on Linux/POSIX."""
    stat_path = pathlib.Path(f"/proc/{pid}/stat")
    if stat_path.exists():
        try:
            txt = stat_path.read_text(encoding="utf-8", errors="ignore")
            rparen = txt.rfind(")")
            if rparen != -1 and rparen + 2 < len(txt):
                state = txt[rparen + 2]
                return True, (state == "Z")
        except OSError:
            return False, False
    try:
        os.kill(pid, 0)
        return True, False
    except OSError:
        return False, False


def terminate_pid_cleanly(pid: int, timeout: float = 3.0) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        alive, zombie = is_pid_zombie_or_alive(pid)
        if not alive or zombie:
            return
        time.sleep(0.05)
    try:
        os.kill(pid, signal.SIGTERM)
    except OSError:
        return
    deadline = time.monotonic() + 1.5
    while time.monotonic() < deadline:
        alive, zombie = is_pid_zombie_or_alive(pid)
        if not alive or zombie:
            return
        time.sleep(0.05)
    try:
        os.kill(pid, signal.SIGKILL)
    except OSError:
        pass


def send_ctl(
    notedesk_bin: pathlib.Path,
    sock: pathlib.Path,
    cmd_text: str,
    env: Dict[str, str],
    timeout: float = 8.0,
) -> Tuple[int, str, str]:
    proc = subprocess.run(
        [str(notedesk_bin), f"--ctl={sock}", cmd_text],
        capture_output=True,
        text=True,
        env=env,
        timeout=timeout,
    )
    return proc.returncode, proc.stdout, proc.stderr


def run_dry_task_headless(
    notedesk_bin: pathlib.Path,
    fixtures: List[str],
    env: Dict[str, str],
) -> Tuple[bool, str, Dict[str, Any], List[int]]:
    lines = ["HELP"]
    for fp in fixtures:
        lines.append(f"OPEN {quote_agent_arg(fp)}")
        lines.append("GET_STATE")
    lines.extend(["GET_PLUGINS", "GET_PLUGIN_ERRORS", "QUIT"])
    script = "\n".join(lines) + "\n"

    proc = subprocess.Popen(
        [str(notedesk_bin), "--defaults", "--agent"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        env=env,
    )
    _ACTIVE_PROCS.append(proc)
    pids = [proc.pid]
    try:
        out, err = proc.communicate(input=script, timeout=15.0)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=3.0)
        return False, "timeout running headless --agent", {}, pids
    finally:
        if proc in _ACTIVE_PROCS:
            _ACTIVE_PROCS.remove(proc)

    return _validate_dry_output(proc.returncode, out, err, len(fixtures), pids)


def run_dry_task_live(
    notedesk_bin: pathlib.Path,
    fixtures: List[str],
    sandbox_dir: pathlib.Path,
    env: Dict[str, str],
    gui_prefix: List[str],
) -> Tuple[bool, str, Dict[str, Any], List[int]]:
    sock = sandbox_dir / "agent.sock"
    cmd = gui_prefix + [str(notedesk_bin), "--defaults", f"--agent-ipc={sock}"]
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        env=env,
    )
    _ACTIVE_PROCS.append(proc)
    pids = [proc.pid]
    try:
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            if sock.exists():
                break
            if proc.poll() is not None:
                out, err = proc.communicate(timeout=2.0)
                return False, f"notedesk exited early (rc={proc.returncode}): {err.strip()}", {}, pids
            time.sleep(0.03)
        if not sock.exists():
            proc.terminate()
            proc.wait(timeout=2.0)
            return False, "timed out waiting for agent IPC socket", {}, pids

        parts = ["HELP"]
        for fp in fixtures:
            parts.append(f"OPEN {quote_agent_arg(fp)}")
            parts.append("GET_STATE")
        parts.extend(["GET_PLUGINS", "GET_PLUGIN_ERRORS", "QUIT"])
        rc, out, err = send_ctl(notedesk_bin, sock, "; ".join(parts), env, timeout=15.0)
        try:
            proc.wait(timeout=5.0)
        except subprocess.TimeoutExpired:
            proc.terminate()
            proc.wait(timeout=2.0)
            return False, "notedesk did not exit cleanly after QUIT", {}, pids
        if rc != 0:
            return False, f"--ctl exited rc={rc}: {err.strip()}", {}, pids
        return _validate_dry_output(proc.returncode, out, err, len(fixtures), pids)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=2.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=2.0)
        if proc in _ACTIVE_PROCS:
            _ACTIVE_PROCS.remove(proc)


def _validate_dry_output(
    returncode: int,
    out: str,
    err: str,
    expected_opens: int,
    pids: List[int],
) -> Tuple[bool, str, Dict[str, Any], List[int]]:
    if returncode != 0:
        return False, f"non-zero exit rc={returncode} stderr={err.strip()}", {}, pids

    ok_help = "OK HELP" in out
    ok_opens = out.count("OK OPEN ")
    ok_states = out.count("OK GET_STATE")
    ok_quit = "OK QUIT" in out
    plugins_count = parse_count_line(out, "OK GET_PLUGINS")
    plugin_err_count = parse_count_line(out, "OK GET_PLUGIN_ERRORS")
    kv = parse_agent_kv(out)

    errors: List[str] = []
    if not ok_help:
        errors.append("missing OK HELP")
    if ok_opens != expected_opens:
        errors.append(f"OPEN count {ok_opens} != {expected_opens}")
    if ok_states != expected_opens:
        errors.append(f"GET_STATE count {ok_states} != {expected_opens}")
    if plugins_count is None:
        errors.append("missing OK GET_PLUGINS")
    if plugin_err_count is None:
        errors.append("missing OK GET_PLUGIN_ERRORS")
    elif plugin_err_count != 0:
        errors.append(f"plugin errors count={plugin_err_count}")
    if not ok_quit:
        errors.append("missing OK QUIT")
    if "ERR " in out:
        err_lines = [ln.strip() for ln in out.splitlines() if ln.strip().startswith("ERR ")]
        errors.append("agent errors: " + "; ".join(err_lines[:3]))

    meta = {
        "fixtures_opened": ok_opens,
        "plugins_count": plugins_count if plugins_count is not None else -1,
        "plugin_errors_count": plugin_err_count if plugin_err_count is not None else -1,
        "last_lang": kv.get("lang", ""),
        "last_title": kv.get("title", ""),
        "last_lines": kv.get("lines", ""),
    }
    if errors:
        return False, "; ".join(errors), meta, pids
    return True, "", meta, pids


def cmd_list(tasks: List[Dict[str, Any]], as_json: bool) -> int:
    if as_json:
        print(json.dumps(tasks, indent=2))
        return 0
    print(f"{'ID':<26} {'CATEGORY':<22} {'STEPS':>5} {'SEC':>4}  TITLE")
    print("-" * 94)
    for t in tasks:
        print(
            f"{t['id']:<26} {t['category']:<22} "
            f"{t.get('max_steps', 0):>5} {t.get('max_sec', 0):>4}  {t['title']}"
        )
    print(f"\nTotal: {len(tasks)} QA tasks")
    return 0


def write_reports(report: Dict[str, Any], out_dir: pathlib.Path) -> Tuple[pathlib.Path, pathlib.Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    json_path = out_dir / "qa_report.json"
    md_path = out_dir / "qa_report.md"

    json_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    lines = [
        "# NoteDesk Agent QA Report",
        "",
        f"- **Generated (UTC):** {report['timestamp_utc']}",
        f"- **Mode:** `{report['mode']}`",
        f"- **Binary:** `{report['binary']}`",
        f"- **Tasks Passed:** {report['tasks_passed']} / {report['tasks_total']}",
        f"- **Total Elapsed:** {report['total_ms']:.1f} ms",
        f"- **Zombie Processes Detected:** {report['zombies_detected']}",
        "",
        "## Task Results",
        "",
        "| Task ID | Category | Status | Latency (ms) | Fixtures | Lang | Plugins | Plugin Errors | Notes |",
        "|---|---|---|---:|---:|---|---:|---:|---|",
    ]
    for r in report["results"]:
        status = "PASS" if r["passed"] else "FAIL"
        notes = r["error"] if r["error"] else r.get("last_title", "")
        lines.append(
            f"| `{r['id']}` | `{r['category']}` | {status} | {r['latency_ms']:.1f} | "
            f"{r['fixtures_opened']} | `{r.get('last_lang', '')}` | "
            f"{r['plugins_count']} | {r['plugin_errors_count']} | {notes} |"
        )
    lines.extend([
        "",
        "## Live Subagent Workflow",
        "",
        "```bash",
        "./nob --no-lint qa-agent -- --setup-task t01_log_triage --out-dir /tmp/qa_t01",
        "./nob --no-lint qa-agent -- --verify-task t01_log_triage --out-dir /tmp/qa_t01",
        "```",
        "",
    ])
    md_path.write_text("\n".join(lines), encoding="utf-8")
    return json_path, md_path


def cmd_dry_run(
    tasks: List[Dict[str, Any]],
    notedesk_bin: pathlib.Path,
    prefer_live: bool,
    task_filter: Optional[str],
    report_dir: pathlib.Path,
) -> int:
    if not notedesk_bin.exists():
        print(f"[QA-AGENT] ERROR: binary not found: {notedesk_bin}", file=sys.stderr)
        return 1

    selected = [find_task(tasks, task_filter)] if task_filter else tasks
    live_ok, gui_prefix = can_run_live_gui() if prefer_live else (False, [])
    mode_label = "live-ipc" if (prefer_live and live_ok) else "headless-agent"
    if prefer_live and not live_ok:
        print("[QA-AGENT] DISPLAY unset and xvfb-run unavailable; falling back to headless --agent")

    root_tmp = pathlib.Path(tempfile.mkdtemp(prefix="notedesk_qa_dry_"))
    _TEMP_DIRS.append(root_tmp)

    results: List[Dict[str, Any]] = []
    spawned_pids: List[int] = []
    t_suite_start = time.perf_counter()

    for task in selected:
        tid = task["id"]
        task_dir = root_tmp / tid
        workspace = task_dir / "workspace"
        env = make_isolated_env(task_dir)

        t0 = time.perf_counter()
        try:
            fixtures, _ = materialize_fixtures(task, workspace)
            if prefer_live and live_ok:
                ok, err, meta, pids = run_dry_task_live(
                    notedesk_bin, fixtures, task_dir, env, gui_prefix
                )
            else:
                ok, err, meta, pids = run_dry_task_headless(notedesk_bin, fixtures, env)
            spawned_pids.extend(pids)
        except Exception as exc:
            ok, err, meta = False, str(exc), {}
        elapsed_ms = (time.perf_counter() - t0) * 1000.0

        rec = {
            "id": tid,
            "title": task["title"],
            "category": task["category"],
            "passed": ok,
            "latency_ms": round(elapsed_ms, 2),
            "mode_used": mode_label,
            "fixtures_opened": meta.get("fixtures_opened", 0),
            "plugins_count": meta.get("plugins_count", -1),
            "plugin_errors_count": meta.get("plugin_errors_count", -1),
            "last_lang": meta.get("last_lang", ""),
            "last_title": meta.get("last_title", ""),
            "error": err,
        }
        results.append(rec)
        badge = "PASS" if ok else "FAIL"
        detail = f" ({err})" if err else f" ({rec['fixtures_opened']} fx, {rec['last_lang']})"
        print(f"[QA-AGENT] {badge} {tid:<26} {elapsed_ms:6.1f} ms{detail}")

    total_ms = (time.perf_counter() - t_suite_start) * 1000.0

    zombies = 0
    for pid in spawned_pids:
        alive, is_z = is_pid_zombie_or_alive(pid)
        if alive or is_z:
            zombies += 1

    passed = sum(1 for r in results if r["passed"])
    failed = len(results) - passed
    report = {
        "timestamp_utc": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "mode": mode_label,
        "binary": str(notedesk_bin),
        "tasks_total": len(results),
        "tasks_passed": passed,
        "tasks_failed": failed,
        "total_ms": round(total_ms, 2),
        "zombies_detected": zombies,
        "results": results,
    }
    json_path, md_path = write_reports(report, report_dir)
    print(
        f"[QA-AGENT] Summary: {passed}/{len(results)} passed in {total_ms:.1f} ms "
        f"(zombies={zombies}) -> {md_path.relative_to(REPO_ROOT)}, {json_path.relative_to(REPO_ROOT)}"
    )
    return 0 if (failed == 0 and zombies == 0) else 1


def cmd_setup_task(
    tasks: List[Dict[str, Any]],
    task_id: str,
    out_dir: pathlib.Path,
    notedesk_bin: pathlib.Path,
) -> int:
    if not notedesk_bin.exists():
        print(f"[QA-AGENT] ERROR: binary not found: {notedesk_bin}", file=sys.stderr)
        return 1

    task = find_task(tasks, task_id)
    out_dir = out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    workspace = out_dir / "workspace"
    env = make_isolated_env(out_dir)
    fixtures, initial_hashes = materialize_fixtures(task, workspace)

    sock = out_dir / "agent.sock"
    if sock.exists():
        sock.unlink()

    live_ok, gui_prefix = can_run_live_gui()
    if not live_ok:
        print(
            "[QA-AGENT] ERROR: live --agent-ipc requires DISPLAY or xvfb-run",
            file=sys.stderr,
        )
        return 1

    log_out = (out_dir / "notedesk.stdout.log").open("wb")
    log_err = (out_dir / "notedesk.stderr.log").open("wb")
    cmd = gui_prefix + [str(notedesk_bin), "--defaults", f"--agent-ipc={sock}"]
    proc = subprocess.Popen(
        cmd,
        cwd=str(workspace),
        env=env,
        stdout=log_out,
        stderr=log_err,
        start_new_session=True,
    )
    log_out.close()
    log_err.close()

    deadline = time.monotonic() + 5.0
    while time.monotonic() < deadline:
        if sock.exists():
            break
        if proc.poll() is not None:
            print(
                f"[QA-AGENT] ERROR: notedesk exited early during setup (rc={proc.returncode})",
                file=sys.stderr,
            )
            return 1
        time.sleep(0.03)

    if not sock.exists():
        terminate_pid_cleanly(proc.pid)
        print("[QA-AGENT] ERROR: timed out waiting for agent.sock", file=sys.stderr)
        return 1

    meta = {
        "task_id": task_id,
        "pid": proc.pid,
        "sock": str(sock),
        "workspace": str(workspace),
        "xdg_config": str(out_dir / "xdg_config"),
        "xdg_cache": str(out_dir / "xdg_cache"),
        "fixtures": fixtures,
        "initial_hashes": initial_hashes,
        "prompt": task["prompt"],
        "max_steps": task.get("max_steps", 25),
        "max_sec": task.get("max_sec", 90),
    }
    (out_dir / "sandbox_meta.json").write_text(
        json.dumps(meta, indent=2) + "\n", encoding="utf-8"
    )

    payload = {
        "task_id": task_id,
        "pid": proc.pid,
        "sock": str(sock),
        "workspace": str(workspace),
        "fixtures": fixtures,
        "prompt": task["prompt"],
        "ctl_example": f"{notedesk_bin} --ctl={sock} GET_STATE",
    }
    print(json.dumps(payload, indent=2))
    return 0


def _evaluate_verify_check(
    chk: Dict[str, Any],
    workspace: pathlib.Path,
    xdg_config: pathlib.Path,
    initial_hashes: Dict[str, str],
    ipc_state: Dict[str, str],
    plugin_err_count: Optional[int],
) -> Tuple[bool, str]:
    ctype = chk["type"]
    if ctype == "file_exists":
        p = workspace / chk["path"]
        ok = p.is_file() and p.stat().st_size > 0
        return ok, f"file_exists({chk['path']})={'ok' if ok else 'missing/empty'}"

    if ctype == "any_file_exists":
        for rel in chk["paths"]:
            p = workspace / rel
            if p.is_file() and p.stat().st_size > 0:
                return True, f"any_file_exists matched {rel}"
        return False, f"none of {chk['paths']} exist and non-empty"

    if ctype == "file_contains":
        p = workspace / chk["path"]
        if not p.is_file():
            return False, f"missing {chk['path']}"
        txt = p.read_text(encoding="utf-8", errors="replace")
        ok = chk["text"] in txt
        return ok, f"file_contains({chk['path']}, {chk['text']!r})={ok}"

    if ctype == "file_not_contains":
        p = workspace / chk["path"]
        if not p.is_file():
            return False, f"missing {chk['path']}"
        txt = p.read_text(encoding="utf-8", errors="replace")
        ok = chk["text"] not in txt
        return ok, f"file_not_contains({chk['path']}, {chk['text']!r})={ok}"

    if ctype == "file_unchanged":
        rel = chk["path"]
        p = workspace / rel
        if not p.is_file():
            return False, f"missing {rel}"
        orig = initial_hashes.get(rel)
        if not orig:
            return False, f"no initial hash recorded for {rel}"
        cur = sha256_file(p)
        ok = cur == orig
        return ok, f"file_unchanged({rel})={ok}"

    if ctype == "json_valid":
        p = workspace / chk["path"]
        if not p.is_file():
            return False, f"missing {chk['path']}"
        try:
            json.loads(p.read_text(encoding="utf-8"))
            return True, f"json_valid({chk['path']})=True"
        except json.JSONDecodeError as exc:
            return False, f"invalid JSON in {chk['path']}: {exc}"

    if ctype == "csv_first_data_row_contains":
        p = workspace / chk["path"]
        if not p.is_file():
            return False, f"missing {chk['path']}"
        with p.open("r", encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f)
            row = next(reader, None)
        if not row:
            return False, f"CSV {chk['path']} has no data rows"
        val = str(row.get(chk["column"], ""))
        ok = chk["text"] in val
        return ok, f"csv first row {chk['column']}={val!r} contains {chk['text']!r}: {ok}"

    if ctype == "sqlite_query_equals":
        p = workspace / chk["path"]
        if not p.is_file():
            return False, f"missing {chk['path']}"
        conn = sqlite3.connect(str(p))
        try:
            row = conn.execute(chk["sql"]).fetchone()
        finally:
            conn.close()
        actual = str(row[0]) if row else None
        ok = actual == str(chk["expected"])
        return ok, f"sqlite({chk['sql']}) -> {actual!r} (expected {chk['expected']!r})"

    if ctype == "xdg_config_has_ini":
        ini_files = list(xdg_config.rglob("*.ini")) if xdg_config.exists() else []
        ok = any(f.stat().st_size > 0 for f in ini_files)
        return ok, f"xdg_config_has_ini count={len(ini_files)}"

    if ctype == "ipc_state_equals":
        key = chk["key"]
        actual = ipc_state.get(key)
        ok = actual == str(chk["value"])
        return ok, f"ipc_state[{key}]={actual!r} (expected {chk['value']!r})"

    if ctype == "ipc_state_int_gte":
        key = chk["key"]
        raw = ipc_state.get(key)
        try:
            ok = raw is not None and int(raw) >= int(chk["value"])
        except ValueError:
            ok = False
        return ok, f"ipc_state[{key}]={raw!r} >= {chk['value']}: {ok}"

    if ctype == "ipc_plugin_errors_zero":
        ok = plugin_err_count == 0
        return ok, f"plugin_errors_count={plugin_err_count}"

    return False, f"unknown verify check type '{ctype}'"


def cmd_verify_task(
    tasks: List[Dict[str, Any]],
    task_id: str,
    out_dir: pathlib.Path,
    notedesk_bin: pathlib.Path,
    keep_dir: bool,
) -> int:
    task = find_task(tasks, task_id)
    out_dir = out_dir.resolve()
    meta_path = out_dir / "sandbox_meta.json"
    meta: Dict[str, Any] = {}
    if meta_path.is_file():
        meta = json.loads(meta_path.read_text(encoding="utf-8"))

    workspace = pathlib.Path(meta.get("workspace", out_dir / "workspace"))
    xdg_config = pathlib.Path(meta.get("xdg_config", out_dir / "xdg_config"))
    sock = pathlib.Path(meta.get("sock", out_dir / "agent.sock"))
    pid = meta.get("pid")
    initial_hashes: Dict[str, str] = meta.get("initial_hashes", {})

    env = make_isolated_env(out_dir)
    ipc_state: Dict[str, str] = {}
    plugin_err_count: Optional[int] = None

    if sock.exists() and notedesk_bin.exists():
        try:
            rc, out, _ = send_ctl(
                notedesk_bin, sock, "GET_STATE; GET_PLUGINS; GET_PLUGIN_ERRORS", env, timeout=6.0
            )
            if rc == 0:
                ipc_state = parse_agent_kv(out)
                plugin_err_count = parse_count_line(out, "OK GET_PLUGIN_ERRORS")
        except (subprocess.SubprocessError, OSError):
            pass

    check_results = []
    all_passed = True
    for chk in task.get("verify", []):
        ok, detail = _evaluate_verify_check(
            chk, workspace, xdg_config, initial_hashes, ipc_state, plugin_err_count
        )
        check_results.append({"type": chk["type"], "passed": ok, "detail": detail})
        if not ok:
            all_passed = False

    # Cleanly shut down live NoteDesk instance and remove sandbox artifacts.
    if sock.exists() and notedesk_bin.exists():
        try:
            send_ctl(notedesk_bin, sock, "QUIT", env, timeout=4.0)
        except (subprocess.SubprocessError, OSError):
            pass
    if isinstance(pid, int) and pid > 0:
        terminate_pid_cleanly(pid)
    if sock.exists():
        try:
            sock.unlink()
        except OSError:
            pass
    if not keep_dir and out_dir.exists():
        shutil.rmtree(out_dir, ignore_errors=True)

    summary = {
        "task_id": task_id,
        "passed": all_passed,
        "checks": check_results,
        "cleaned_up": not keep_dir,
    }
    print(json.dumps(summary, indent=2))
    return 0 if all_passed else 1


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="qa_agent_runner.py",
        description="NoteDesk dedicated Agent QA Testing Phase runner.",
    )
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true", help="List all curated QA tasks")
    mode.add_argument(
        "--dry-run",
        action="store_true",
        help="Validate all fixtures, agent IPC, plugins, latency, and report generation",
    )
    mode.add_argument(
        "--setup-task",
        metavar="TASK_ID",
        help="Create isolated sandbox + launch live NoteDesk with --agent-ipc",
    )
    mode.add_argument(
        "--verify-task",
        metavar="TASK_ID",
        help="Verify post-task criteria on sandbox + live IPC and clean up",
    )
    p.add_argument("--out-dir", type=pathlib.Path, help="Sandbox directory for --setup-task / --verify-task")
    p.add_argument("--task", metavar="TASK_ID", help="Run a single task in --dry-run mode")
    p.add_argument(
        "--live",
        action="store_true",
        help="Prefer live --agent-ipc (auto xvfb-run if DISPLAY unset) during --dry-run",
    )
    p.add_argument("--json", action="store_true", help="Output JSON for --list")
    p.add_argument("--keep-dir", action="store_true", help="Keep --out-dir after --verify-task")
    p.add_argument("--tasks-file", type=pathlib.Path, default=DEFAULT_TASKS_FILE)
    p.add_argument("--bin", dest="notedesk_bin", type=pathlib.Path, default=DEFAULT_BIN)
    p.add_argument("--report-dir", type=pathlib.Path, default=REPORT_DIR)
    return p


def main(argv: List[str]) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    tasks = load_tasks(args.tasks_file)

    if args.list:
        return cmd_list(tasks, args.json)

    if args.setup_task:
        if not args.out_dir:
            parser.error("--setup-task requires --out-dir <dir>")
        return cmd_setup_task(tasks, args.setup_task, args.out_dir, args.notedesk_bin)

    if args.verify_task:
        if not args.out_dir:
            parser.error("--verify-task requires --out-dir <dir>")
        return cmd_verify_task(
            tasks, args.verify_task, args.out_dir, args.notedesk_bin, args.keep_dir
        )

    register_cleanup_handlers()
    return cmd_dry_run(
        tasks, args.notedesk_bin, args.live, args.task, args.report_dir
    )


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
