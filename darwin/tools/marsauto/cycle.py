#!/usr/bin/env python3
"""cycle.py: one unattended mars UI test round with preflight battery gate, manifest and health report.

usage:
  cycle.py NAME [--script FILE ...] [--payload FILE] [--out DIR]
           [--min-battery 20] [--boot-timeout 300] [--cmd-timeout 45] [--poll 1.0] [--stop]

A round:
  1. checks the payload is a valid XNUP container (kernel, cmdline; <= 64 MiB) and records hashes;
  2. checks xnuloader is on USB, reads getvar battery and refuses below --min-battery (default 20%);
  3. locks an active boot menu in Fastboot diagnostics (oem recovery);
  4. stages the payload, runs it through marsauto.Session (stage -> oem run -> wait hostcmd ready);
  5. runs every --script in the same boot, then gates on the CLAUDE.md health report over the live log;
  6. with --stop only: oem stop, wait for a terminal result and verify product=xnuloader;
     without it the device is left in the running iOS state;
  7. writes <NAME>.manifest.json and <NAME>.report.txt under --out and exits 0 (PASS) or 1 (FAIL).

Defaults: payload = <workspace>/mars-data/hakios-port/auto-build/run-auto.bin,
out = marsauto.DEFAULT_OUT (E:/hackios/mars-data/hakios-port/uitest).
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
REPO = HERE.parents[2]
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(HERE))
import marsauto  # noqa: E402
import device  # noqa: E402

DEFAULT_PAYLOAD = REPO.parent / "mars-data" / "hakios-port" / "auto-build" / "run-auto.bin"
XNUP_MAGIC = b"XNUP"
PAYLOAD_MAX = 0x04000000          # loader.c PAYLOAD_MAX_SIZE


def payload_info(path):
    """Validate an XNUP payload and return its hash, size, entries and cmdline."""
    p = Path(path)
    data = p.read_bytes()
    if len(data) < 8 or data[:4] != XNUP_MAGIC:
        raise RuntimeError(f"{p}: not an XNUP payload (magic {data[:4]!r})")
    size = struct.unpack_from("<I", data, 4)[0]
    if size != len(data) - 8:
        raise RuntimeError(f"{p}: XNUP size field says {size}, file has {len(data) - 8} bytes after the header")
    if len(data) > PAYLOAD_MAX:
        raise RuntimeError(f"{p}: {len(data)} bytes exceeds the loader payload limit {PAYLOAD_MAX:#x}")
    entries = {}
    cmdline = None
    off = 8
    while off + 24 <= len(data):
        name = data[off:off + 16].split(b"\0", 1)[0].decode("utf-8", "replace")
        if not name:
            break
        esize, _ = struct.unpack_from("<II", data, off + 16)
        start = off + 24
        end = start + esize
        if end > len(data):
            raise RuntimeError(f"{p}: entry {name!r} ({esize} bytes) runs past the file end")
        entries[name] = esize
        if name == "cmdline":
            cmdline = data[start:end].split(b"\0", 1)[0].decode("utf-8", "replace")
        off = end + (-esize % 16)
    if "kernel" not in entries:
        raise RuntimeError(f"{p}: no 'kernel' entry")
    return {"path": str(p), "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
            "entries": entries, "cmdline": cmdline}


def script_shots(script_path):
    names = []
    for raw in Path(script_path).read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if line.startswith("shot "):
            name = line[5:].strip()
            if name:
                names.append(name)
    return names


def write_text_atomic(path, text):
    path = Path(path)
    part = path.with_name(path.name + ".part")
    try:
        part.write_text(text, encoding="utf-8", errors="replace")
        os.replace(part, path)
    finally:
        part.unlink(missing_ok=True)


def write_json_atomic(path, obj):
    write_text_atomic(path, json.dumps(obj, ensure_ascii=False, indent=2) + "\n")


def build_report(manifest):
    lines = [f"marsauto cycle: {manifest.get('name')}", f"result: {manifest.get('result')}"]
    if manifest.get("failure"):
        lines.append(f"failure: {manifest['failure']}")
    lines.append(f"time: {manifest.get('started')}, duration {manifest.get('duration_s')}s")
    payload = manifest.get("payload") or {}
    lines.append(f"payload: {payload.get('path')} ({payload.get('bytes')} bytes, sha256 {payload.get('sha256')})")
    if payload.get("entries"):
        lines.append("entries: " + ", ".join(f"{k}={v}" for k, v in payload["entries"].items()))
    if payload.get("cmdline"):
        lines.append("cmdline: " + payload["cmdline"])
    for s in manifest.get("scripts", []):
        lines.append(f"script: {s.get('path')} sha256 {s.get('sha256')} shots={','.join(s.get('shots') or [])}")
    before = manifest.get("device_before") or {}
    if before.get("on_usb"):
        bat = before.get("battery_parsed")
        bat_s = (f"{bat['soc_percent']}% {bat['voltage_mv']}mV {bat['current_ma']}mA charging={int(bat['charging'])}"
                 if bat else "unknown")
        lines.append(f"loader before: product={before.get('product')} board={before.get('board')} "
                     f"version={before.get('version')} slot={before.get('current_slot')} "
                     f"result={before.get('result_state')} boot-menu={before.get('boot_menu')} battery={bat_s}")
    if "health" in manifest:
        lines.append("health: " + json.dumps(manifest["health"], ensure_ascii=False))
    if manifest.get("health_problems"):
        lines.append("health problems: " + ", ".join(manifest["health_problems"]))
    if manifest.get("health_error"):
        lines.append("health error: " + manifest["health_error"])
    for shot in manifest.get("screenshots", []):
        lines.append(f"shot: {shot['name']} -> {shot['path']} ({'ok' if shot['exists'] else 'MISSING'})")
    lines.append(f"log: {manifest.get('log')}")
    lines.append(f"stopped: {manifest.get('stopped', False)}")
    if manifest.get("stop_error"):
        lines.append(f"stop error: {manifest['stop_error']}")
    after = manifest.get("device_after") or {}
    if after.get("on_usb"):
        bat = after.get("battery_parsed")
        bat_s = (f"{bat['soc_percent']}% {bat['voltage_mv']}mV {bat['current_ma']}mA charging={int(bat['charging'])}"
                 if bat else "unknown")
        lines.append(f"loader after: result={after.get('result_state')} battery={bat_s}")
    elif "device_after" in manifest:
        lines.append("loader after: xnuloader not on USB")
    return "\n".join(lines) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name")
    ap.add_argument("--script", action="append", default=[], help="marsauto scenario file; repeat to run several in one boot")
    ap.add_argument("--payload", default=str(DEFAULT_PAYLOAD))
    ap.add_argument("--out", default=str(marsauto.DEFAULT_OUT))
    ap.add_argument("--min-battery", type=int, default=20, help="refuse to start below this SOC percent (0 skips)")
    ap.add_argument("--boot-timeout", type=float, default=300.0, help="seconds to wait for hostcmd: server ready")
    ap.add_argument("--cmd-timeout", type=float, default=marsauto.CMD_TIMEOUT, help="seconds per rwtouch command")
    ap.add_argument("--poll", type=float, default=1.0, help="live-log poll interval in seconds")
    ap.add_argument("--stop", action="store_true", help="oem stop at the end instead of leaving iOS running")
    a = ap.parse_args(argv)

    name = a.name
    started = time.strftime("%Y-%m-%d %H:%M:%S %z")
    t0 = time.time()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"tool": "marsauto/cycle.py", "name": name, "started": started, "scripts": [],
                "result": "FAIL", "stopped": False}
    failure = None
    shot_names = []
    session = None
    try:
        if not name or any(c in name for c in "/\\:"):
            raise RuntimeError("NAME must be a single file name")
        manifest["payload"] = payload_info(a.payload)
        for sp in a.script:
            p = Path(sp)
            if not p.is_file():
                raise RuntimeError(f"script not found: {sp}")
            shots = script_shots(p)
            shot_names.extend(shots)
            manifest["scripts"].append({"path": str(p), "sha256": hashlib.sha256(p.read_bytes()).hexdigest(),
                                        "shots": shots})
        info = device.device_info()
        manifest["device_before"] = info
        problems, notes = device.battery_problems(info, a.min_battery)
        for note in notes:
            print("cycle: note: " + note, flush=True)
        if problems:
            raise RuntimeError("preflight battery check: " + "; ".join(problems))
        bat = info.get("battery_parsed")
        bat_s = (f"{bat['soc_percent']}% {bat['voltage_mv']}mV {bat['current_ma']}mA charging={int(bat['charging'])}"
                 if bat else "unknown")
        print(f"cycle: loader product={info.get('product')} board={info.get('board')} version={info.get('version')} "
              f"slot={info.get('current_slot')} result={info.get('result_state')} boot-menu={info.get('boot_menu')} "
              f"battery={bat_s}", flush=True)
        if info.get("boot_menu") == "active":
            print("cycle: boot menu active; oem recovery to lock Fastboot diagnostics", flush=True)
            device.lock_fastboot()
            info = device.device_info()
            manifest["device_before"] = info
        if info.get("result_state") == "running":
            print("cycle: previous kernel still running; stage() saves its log and stops it", flush=True)
        session = marsauto.Session(name, a.payload, out, boot_timeout=a.boot_timeout)
        session.cmd_timeout = a.cmd_timeout
        session.poll = a.poll
        try:
            session.boot()
            for sp in a.script:
                print(f"cycle: script {sp}", flush=True)
                marsauto.run_script(session, sp)
        except Exception as e:
            failure = e
        try:
            report, hproblems = marsauto.health_report(session.health_text())
            manifest["health"] = report
            manifest["health_problems"] = hproblems
            print("cycle: health " + json.dumps(report), flush=True)
            if hproblems and failure is None:
                failure = RuntimeError("health check failed: " + ", ".join(hproblems))
        except Exception as e:
            manifest["health_error"] = str(e)
            if failure is None:
                failure = RuntimeError(f"health check could not read the log: {e}")
        if a.stop:
            try:
                session.stop()
                manifest["stopped"] = True
                print("cycle: stopped; device back in the loader", flush=True)
            except Exception as e:
                manifest["stop_error"] = str(e)
                if failure is None:
                    failure = RuntimeError(f"teardown failed: {e}")
        try:
            session.close_log()
        except Exception as e:
            manifest["close_log_error"] = str(e)
            if failure is None:
                failure = RuntimeError(f"could not save the final log: {e}")
    except Exception as e:
        failure = e

    try:
        manifest["device_after"] = device.device_info(require=False)
    except Exception as e:
        manifest["device_after_error"] = str(e)
    manifest["screenshots"] = []
    for sn in shot_names:
        f = out / (sn + ".png")
        manifest["screenshots"].append({"name": sn, "path": str(f), "exists": f.is_file()})
    manifest["duration_s"] = round(time.time() - t0, 1)
    manifest["failure"] = str(failure) if failure is not None else None
    manifest["result"] = "PASS" if failure is None else "FAIL"
    log_path = out / (name + ".log")
    manifest["log"] = str(log_path) if log_path.is_file() else None
    write_json_atomic(out / (name + ".manifest.json"), manifest)
    write_text_atomic(out / (name + ".report.txt"), build_report(manifest))
    if failure is not None:
        print(f"cycle: FAIL: {failure}", file=sys.stderr, flush=True)
    print(f"cycle: {manifest['result']} {out / (name + '.report.txt')}", flush=True)
    return 0 if failure is None else 1


if __name__ == "__main__":
    sys.exit(main())
