#!/usr/bin/env python3
"""device.py: mars xnuloader state, evidence capture and bounded recovery.

usage:
  device.py state [--json]
  device.py battery [--min N]      check loader getvar battery; fails below N percent (default 20)
  device.py log OUT                save the log (oem log + get_staged), atomically
  device.py shot OUT.png           save one screenshot (oem screenshot + get_staged + getvar screen)
  device.py recovery               if the boot menu counts down, lock it in Fastboot diagnostics
  device.py stop [--wait SEC]      oem stop, wait for a terminal result, verify product=xnuloader
  device.py android                leave the loader for Android (oem android); refuses while running
  device.py reboot [--force]       cold reset; refuses while a kernel runs unless --force

Device commands are strictly serial: no other host process may talk to xnuloader while this runs.
"""
import argparse
import json
import os
import re
import sys
import time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
import marsauto  # noqa: E402

VARS = ("product", "board", "version", "current-slot", "result", "boot-menu", "battery", "screen")
BATTERY_RE = re.compile(r"(?:battery:\s*)?(-?\d+)\s+(-?\d+)\s+(-?\d+)\s+(\d+)\s*$")


def getvar(name, timeout=10):
    ok, out = marsauto.fb("getvar", name, timeout=timeout)
    if not ok:
        raise RuntimeError(f"fastboot getvar {name} failed:\n" + out.rstrip())
    m = re.search(rf"{re.escape(name)}:\s*([^\r\n]*)", out)
    return m.group(1).strip() if m else ""


def parse_battery(value):
    """(soc_percent, voltage_mv, current_ma, charging) from getvar battery, or None."""
    m = BATTERY_RE.search((value or "").strip())
    if not m:
        return None
    soc, mv, ma, charging = (int(x) for x in m.groups())
    return {"soc_percent": soc, "voltage_mv": mv, "current_ma": ma, "charging": bool(charging)}


def battery_problems(info, min_soc=20):
    """(problems, notes) for the unattended low-battery rule."""
    bat = info.get("battery_parsed")
    if bat is None:
        if min_soc > 0:
            return ([f"loader did not report battery (getvar battery); cannot enforce >= {min_soc}% "
                     "(pass --min-battery 0 to skip)"], [])
        return ([], [])
    problems, notes = [], []
    if bat["soc_percent"] < 0:
        problems.append("battery SOC unknown (-1)")
    elif min_soc > 0 and bat["soc_percent"] < min_soc:
        problems.append(f"battery {bat['soc_percent']}% is below {min_soc}%: stop, boot Android and charge "
                        "there to >= 20% (prefer a wall charger)")
    if not bat["charging"]:
        notes.append("loader says not charging (charging=0)")
    if bat["current_ma"] > 0:
        notes.append(f"battery current is +{bat['current_ma']} mA (discharge on mars; negative is charging)")
    return problems, notes


def device_info(require=True):
    """Everything the loader answers with getvar, parsed; require=True fails when xnuloader is absent."""
    dev = marsauto.fb_devices()
    info = {"fastboot_devices": dev.strip().splitlines()}
    if "xnuloader" not in dev:
        if require:
            raise RuntimeError("xnuloader is not on USB:\n" + dev.rstrip())
        info["on_usb"] = False
        return info
    info["on_usb"] = True
    errors = {}
    for name in VARS:
        key = name.replace("-", "_")
        try:
            info[key] = getvar(name)
        except RuntimeError as e:
            info[key] = None
            errors[name] = str(e)
    if errors:
        info["errors"] = errors
    info["battery_parsed"] = parse_battery(info.get("battery") or "")
    state = (info.get("result") or "").split()
    info["result_state"] = state[0] if state else ""
    return info


def capture_log(out_path):
    """Save the live/staged log to out_path atomically; returns (path, bytes)."""
    target = Path(out_path)
    part = target.with_name(target.name + ".part")
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        part.unlink(missing_ok=True)
        ok, out = marsauto.fb("oem", "log", timeout=20)
        if not ok:
            raise RuntimeError("oem log failed:\n" + out.rstrip())
        ok, out = marsauto.fb("get_staged", str(part), timeout=60)
        if not ok:
            raise RuntimeError("get_staged failed:\n" + out.rstrip())
        try:
            data = part.read_bytes()
        except OSError as e:
            raise RuntimeError(f"the staged log could not be read: {e}") from e
        if not data:
            raise RuntimeError("the staged log is empty")
        os.replace(part, target)
        return target, len(data)
    finally:
        part.unlink(missing_ok=True)


def capture_screenshot(out_path):
    """Save one PNG from the scanout to out_path; returns (path, (w, h, stride))."""
    target = Path(out_path)
    raw_part = target.with_name(target.name + ".raw.part")
    png_part = target.with_name(target.name + ".part")
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        ok, out = marsauto.fb("oem", "screenshot", timeout=30)
        if not ok:
            raise RuntimeError("oem screenshot failed:\n" + out.rstrip())
        raw_part.unlink(missing_ok=True)
        ok, out = marsauto.fb("get_staged", str(raw_part), timeout=60)
        if not ok:
            raise RuntimeError("get_staged failed:\n" + out.rstrip())
        try:
            raw = raw_part.read_bytes()
        except OSError as e:
            raise RuntimeError(f"the staged screenshot could not be read: {e}") from e
        if not raw:
            raise RuntimeError("the staged screenshot is empty")
        # "getvar screen" describes the frame the last "oem screenshot" staged: ask after it
        ok, out = marsauto.fb("getvar", "screen", timeout=10)
        geom = marsauto.screen_geometry(out) if ok else None
        if geom is None:
            raise RuntimeError("could not read the staged frame geometry:\n" + out.rstrip())
        w, h, stride = geom
        if len(raw) != stride * h:
            raise RuntimeError(f"staged screenshot is {len(raw)} bytes, but {w}x{h} stride {stride} needs {stride * h}")
        try:
            marsauto.save_png(raw, png_part, w, h, stride)
            os.replace(png_part, target)
        finally:
            png_part.unlink(missing_ok=True)
        return target, (w, h, stride)
    finally:
        raw_part.unlink(missing_ok=True)


def lock_fastboot():
    """If the boot menu is counting down, take it over into Fastboot diagnostics (oem recovery)."""
    menu = getvar("boot-menu")
    if menu == "active":
        ok, out = marsauto.fb("oem", "recovery", timeout=20)
        if not ok:
            raise RuntimeError("oem recovery failed:\n" + out.rstrip())
        menu = getvar("boot-menu")
        if menu == "active":
            raise RuntimeError("boot menu is still active after oem recovery")
    return menu


def stop_device(wait=120):
    """oem stop if running, wait for a terminal result, verify the loader identity."""
    alive, out = marsauto.running()
    if alive:
        ok, out = marsauto.fb("oem", "stop", timeout=20)
        if not ok:
            raise RuntimeError("oem stop failed:\n" + out.rstrip())
        deadline = time.time() + wait
        while True:
            try:
                alive, out = marsauto.running()
            except RuntimeError:
                alive = True
            if not alive:
                break
            if time.time() >= deadline:
                raise RuntimeError(f"kernel still running after {wait}s:\n" + out.rstrip())
            time.sleep(1)
    state = marsauto.result_state(out)
    if state not in marsauto.TERMINAL_RESULTS:
        raise RuntimeError(f"loader result is not terminal: {state!r}\n" + out.rstrip())
    product = getvar("product")
    if product != "xnuloader":
        raise RuntimeError(f"loader product is {product!r}, not xnuloader")
    return state


def to_android():
    if marsauto.running()[0]:
        raise RuntimeError("kernel is running: run 'device.py stop' and wait for a terminal result before oem android")
    ok, out = marsauto.fb("oem", "android", timeout=20)
    if not ok:
        raise RuntimeError("oem android failed:\n" + out.rstrip())
    return out


def reboot(force=False):
    if not force and marsauto.running()[0]:
        raise RuntimeError("kernel is running: stop it first (device.py stop), or pass --force (may skip /private/var save)")
    ok, out = marsauto.fb("reboot", timeout=20)
    if not ok:
        raise RuntimeError("reboot failed:\n" + out.rstrip())
    return out


def format_info(info):
    lines = []
    if not info.get("on_usb"):
        lines.append("xnuloader: not on USB: " + " / ".join(info.get("fastboot_devices") or []))
        return "\n".join(lines)
    for name in VARS:
        key = name.replace("-", "_")
        if key == "battery":
            bat = info.get("battery_parsed")
            if bat:
                lines.append(f"battery: {bat['soc_percent']}% {bat['voltage_mv']} mV {bat['current_ma']} mA "
                             f"charging={int(bat['charging'])}")
            else:
                lines.append(f"battery: {info.get('battery')!r} (not parsed)")
        else:
            lines.append(f"{name}: {info.get(key)}")
    state = info.get("result_state")
    if state == "running":
        lines.append("note: a kernel is running; logs and screenshots are live, oem android is refused")
    elif state in marsauto.TERMINAL_RESULTS:
        lines.append(f"note: result {state!r} is terminal; save the returned snapshot with get_staged before oem log")
    if info.get("boot_menu") == "active":
        lines.append("note: boot menu is counting down; 'device.py recovery' locks Fastboot diagnostics")
    if info.get("result_state") == "idle" and info.get("boot_menu") != "active" and info.get("product") == "xnuloader":
        lines.append("note: loader is idle and waiting for a staged payload")
    bat = info.get("battery_parsed")
    if bat and bat["soc_percent"] < 20:
        lines.append("warning: battery below 20%: stop testing, boot Android and charge there before the next iOS round")
    if bat and bat["current_ma"] > 0:
        lines.append("warning: positive battery current means discharge on mars; the phone may drain on PC USB")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="kind", required=True)
    p = sub.add_parser("state")
    p.add_argument("--json", action="store_true")
    p = sub.add_parser("battery")
    p.add_argument("--min", type=int, default=20)
    p = sub.add_parser("log")
    p.add_argument("out")
    p = sub.add_parser("shot")
    p.add_argument("out")
    sub.add_parser("recovery")
    p = sub.add_parser("stop")
    p.add_argument("--wait", type=float, default=120.0)
    sub.add_parser("android")
    p = sub.add_parser("reboot")
    p.add_argument("--force", action="store_true")
    a = ap.parse_args(argv)
    try:
        if a.kind == "state":
            info = device_info(require=True)
            if a.json:
                print(json.dumps(info, ensure_ascii=False, indent=2))
            else:
                print(format_info(info))
            return 0
        if a.kind == "battery":
            info = device_info(require=True)
            bat = info.get("battery_parsed")
            problems, notes = battery_problems(info, a.min)
            if bat:
                print(f"marsauto: battery {bat['soc_percent']}% {bat['voltage_mv']} mV {bat['current_ma']} mA "
                      f"charging={int(bat['charging'])}", flush=True)
            for note in notes:
                print(f"device.py: note: {note}", flush=True)
            if problems:
                for problem in problems:
                    print(f"device.py: FAIL: {problem}", file=sys.stderr)
                return 1
            return 0
        if a.kind == "log":
            path, size = capture_log(a.out)
            print(f"device.py: log {path} ({size} bytes)", flush=True)
        elif a.kind == "shot":
            path, geom = capture_screenshot(a.out)
            print(f"device.py: shot {path} ({geom[0]}x{geom[1]} stride {geom[2]})", flush=True)
        elif a.kind == "recovery":
            menu = lock_fastboot()
            print(f"device.py: boot-menu {menu}", flush=True)
        elif a.kind == "stop":
            state = stop_device(a.wait)
            print(f"device.py: stopped; result={state}, product=xnuloader", flush=True)
        elif a.kind == "android":
            to_android()
            print("device.py: oem android sent; waiting 15-30 s for Android (adb devices)", flush=True)
        elif a.kind == "reboot":
            reboot(a.force)
            print("device.py: reboot sent (cold reset); wait for USB to re-enumerate", flush=True)
        return 0
    except Exception as e:
        print(f"device.py: FAIL: {e}", file=sys.stderr, flush=True)
        return 1


if __name__ == "__main__":
    sys.exit(main())
