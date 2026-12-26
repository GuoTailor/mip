#!/usr/bin/env python3
"""marsauto.py: unattended UI automation for HackiOS on mars (xnuloader + iOS 26).

The round runs a payload whose rc.jobs unlocks the home screen and starts
"/hakios/bin/rwtouch server".  The server polls kern.hakios.hostcmd, which the loader fills
from "fastboot oem sh TEXT", and runs the text as rwtouch steps inside iOS.  Output goes to
the kernel log framed by "hostcmd: seq N start" / "hostcmd: seq N exit RC".  This tool keeps
all fastboot traffic serial in one process: it waits for the server, sends steps, reads the
live kernel log (oem log / get_staged), takes screenshots (oem screenshot) and checks the
run against the health rules of CLAUDE.md.

usage:
  marsauto.py run NAME --payload FILE [--script FILE] [--out DIR] [--timeout SEC] [--stop]
  marsauto.py shell NAME --payload FILE [--out DIR] [--timeout SEC]
  marsauto.py health LOGFILE [--json]

Script lines (one per line, '#' comments):
  wait SEC
  cmd ROTOUCH-STEPS...           send steps to rwtouch server and print its output
  battery [MIN]                  print kern.hakios.battery_soc; fail below MIN per cent
  shot NAME                      save NAME.png from the live scanout
  log NAME                       save NAME.log (the live kernel log)
  wait-log SECONDS TEXT          wait until TEXT appears in the live log
  expect-log TEXT                fail if TEXT is not in the live log
  expect-no TEXT                 fail if TEXT is in the live log
  check                          run the CLAUDE.md health check over the live log
  stop                           stop the payload (oem stop), wait for a terminal result and
                                 verify product=xnuloader (mars has no idle/resident-empty state)
"""
import argparse
import json
import os
import re
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

FB = ["fastboot", "-s", "xnuloader"]
DEFAULT_OUT = Path("E:/hackios/mars-data/hakios-port/uitest")
READY = "hostcmd: server ready"
CMD_TIMEOUT = 45.0

HEALTH_BAD = [
    ("refused", r"ArcturusEngine\[[^\]]*\]: refused:"),
    ("system_app_restart", r"No system apps remain"),
    ("gpu_closed", r"submissions closed"),
    ("gpu_client_refused", r"AnnibaleGPU client refused"),
]
TERMINAL_RESULTS = frozenset(("idle", "returned", "not-started", "hung", "no-such-core",
                              "selftest-ok", "checkpoint", "early-exception"))
BAD_LINE_HINTS = ("ArcturusEngine[", "No system apps remain", "submissions closed",
                  "AnnibaleGPU client refused", "hakios: crash ")
FPS_RE = re.compile(r"fps: .*?([0-9.]+) a second while moving.*?longest (\d+) ms, (\d+) over 20 ms, (\d+) over 34")


def fb(*args, timeout=30):
    """Run fastboot; return (ok, text). ok needs exit status 0 and no FAILED reply."""
    try:
        r = subprocess.run(FB + list(args), capture_output=True, text=True, encoding="utf-8",
                           errors="replace", stdin=subprocess.DEVNULL, timeout=timeout)
    except subprocess.TimeoutExpired as e:
        raise RuntimeError(f"fastboot {' '.join(args)} timed out after {timeout:g}s") from e
    out = (r.stdout or "") + (r.stderr or "")
    return (r.returncode == 0 and "FAILED" not in out), out


def fb_devices():
    try:
        r = subprocess.run(["fastboot", "devices"], capture_output=True, text=True, encoding="utf-8",
                           errors="replace", stdin=subprocess.DEVNULL, timeout=10)
    except subprocess.TimeoutExpired as e:
        raise RuntimeError("fastboot devices timed out after 10s") from e
    return (r.stdout or "") + (r.stderr or "")


def result_state(out):
    """The loader's result word, or None when the reply cannot be parsed."""
    m = re.search(r"result:\s*(\S+)", out)
    return m.group(1) if m else None


def running():
    """(alive, getvar output). Alive only when result says running, or when it says nothing
    we can read -- an empty reply is not taken for the kernel being back."""
    ok, out = fb("getvar", "result", timeout=10)
    if not ok:
        raise RuntimeError("getvar result failed:\n" + out.rstrip())
    state = result_state(out)
    return (state is None or state == "running"), out


def stop_and_wait(verbose=True):
    alive, out = running()
    if alive:
        if verbose:
            print("marsauto: oem stop (previous run still active)", flush=True)
        ok, out = fb("oem", "stop", timeout=20)
        if not ok:
            raise RuntimeError("oem stop failed:\n" + out.rstrip())
        deadline = time.time() + 120  # var_store saves /private/var on return (~40 s on this phone)
        while True:
            try:
                alive, out = running()
            except RuntimeError:
                alive = True
            if not alive:
                break
            if time.time() >= deadline:
                return False
            time.sleep(1)
    # mars returns "returned ..." after oem stop (the initial state is "idle ..."); there is no
    # resident-empty state to query here: the loader's resident flashboot image is kept for the
    # next staged payload. Check the terminal result and the loader's identity instead.
    state = result_state(out)
    if state not in TERMINAL_RESULTS:
        raise RuntimeError(f"loader result is not terminal: {state!r}\n{out.rstrip()}")
    ok, pout = fb("getvar", "product", timeout=10)
    m = re.search(r"product:\s*(\S+)", pout)
    if not ok or not m or m.group(1) != "xnuloader":
        raise RuntimeError("loader is not the expected xnuloader product:\n" + pout.rstrip())
    return True


def save_png(raw, path, w, h, stride):
    rowbytes = w * 3
    out = bytearray()
    for y in range(h):
        row = raw[y * stride:y * stride + w * 4]
        rgb = bytearray(rowbytes)
        rgb[0::3] = row[2::4]
        rgb[1::3] = row[1::4]
        rgb[2::3] = row[0::4]
        out.append(0)
        out.extend(rgb)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(bytes(out), 6)) + chunk(b"IEND", b"")
    Path(path).write_bytes(png)


def screen_geometry(out=None):
    """(width, height, stride) of the frame "oem screenshot" staged last, or None."""
    if out is None:
        ok, out = fb("getvar", "screen", timeout=10)
        if not ok:
            return None
    m = re.search(r"screen:\s*(\d+)\s+(\d+)\s+(\d+)", out)
    if not m:
        return None
    w, h, stride = int(m.group(1)), int(m.group(2)), int(m.group(3))
    if w <= 0 or h <= 0 or stride < w * 4:
        return None
    return w, h, stride


def health_report(text):
    counts = {}
    for name, pat in HEALTH_BAD:
        counts[name] = len(re.findall(pat, text))
    counts["crash"] = len(re.findall(r"hakios: crash ", text))
    counts["shell_connected"] = len(re.findall(r"System shell connected", text))
    fps, longest, over20, over34 = [], [], [], []
    for m in FPS_RE.finditer(text):
        fps.append(float(m.group(1)))
        longest.append(int(m.group(2)))
        over20.append(int(m.group(3)))
        over34.append(int(m.group(4)))
    underruns = [int(x) for x in re.findall(r"(\d+) underruns", text)]
    report = dict(counts)
    report.update({
        "bytes": len(text.encode("utf-8", "replace")),
        "fps_samples": len(fps),
        "fps_min": min(fps) if fps else None,
        "fps_max_longest_ms": max(longest) if longest else None,
        "fps_over20_total": sum(over20),
        "fps_over34_total": sum(over34),
        "underruns_total": sum(underruns),
    })
    problems = [f"{k}={counts[k]}" for k in ("refused", "system_app_restart", "gpu_closed", "gpu_client_refused") if counts[k]]
    if not text.strip():
        problems.append("empty_log")
    return report, problems


class Session:
    def __init__(self, name, payload, out, ready=READY, boot_timeout=300.0):
        self.name = name
        self.payload = str(payload)
        self.out = Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.ready = ready
        self.boot_timeout = boot_timeout
        self.seq = 0
        self.cmd_timeout = CMD_TIMEOUT
        self.poll = 1.0
        self.observed_bad = set()
        self.t0 = time.time()

    def stage(self):
        dev = fb_devices()
        if "xnuloader" not in dev:
            raise RuntimeError("xnuloader not on USB:\n" + dev)
        if running()[0]:
            try:
                self.log_bytes(self.out / (self.name + ".previous.log"))
            except RuntimeError as e:
                print(f"marsauto: warning: could not save previous log: {e}", flush=True)
            if not stop_and_wait():
                raise RuntimeError("previous run did not return to the loader")
        ok, out = fb("stage", self.payload, timeout=180)
        if not ok:
            raise RuntimeError("stage failed:\n" + out.rstrip())
        ok, out = fb("oem", "run", timeout=30)
        if not ok:
            raise RuntimeError("oem run failed:\n" + out.rstrip())
        self.t0 = time.time()
        print(f"marsauto: running {Path(self.payload).name} at {time.strftime('%H:%M:%S')}", flush=True)

    def log_bytes(self, path=None):
        """Fetch the live log; raise RuntimeError if fastboot or the transfer fails.
        A file path is written atomically (.part then replace); none is kept when path is None."""
        target = Path(path) if path else self.out / (self.name + ".live.log")
        part = target.with_name(target.name + ".part")
        target.parent.mkdir(parents=True, exist_ok=True)
        try:
            part.unlink(missing_ok=True)
            ok, out = fb("oem", "log", timeout=20)
            if not ok:
                raise RuntimeError("oem log failed:\n" + out.rstrip())
            ok, out = fb("get_staged", str(part), timeout=60)
            if not ok:
                raise RuntimeError("get_staged failed:\n" + out.rstrip())
            try:
                data = part.read_bytes()
            except OSError as e:
                raise RuntimeError(f"the staged log could not be read: {e}") from e
            if not data:
                raise RuntimeError("the staged log is empty")
            if path is not None:
                os.replace(part, target)
            return data
        finally:
            part.unlink(missing_ok=True)

    def remember(self, text):
        """Keep health-relevant lines seen in any snapshot, in case the kernel's log ring wraps."""
        for line in text.splitlines():
            if any(h in line for h in BAD_LINE_HINTS):
                self.observed_bad.add(line.strip())

    def log_text(self, path=None):
        text = self.log_bytes(path).decode("utf-8", "replace")
        self.remember(text)
        return text

    def health_text(self):
        """Current log plus any bad lines seen in earlier snapshots that have since rolled out."""
        text = self.log_text()
        extra = [line for line in sorted(self.observed_bad) if line not in text]
        return text + ("\n" + "\n".join(extra) if extra else "")

    def boot(self):
        self.stage()
        self.wait_ready()

    def wait_ready(self):
        deadline = time.time() + self.boot_timeout
        last_print = 0.0
        while time.time() < deadline:
            time.sleep(2.0)
            try:
                alive, res = running()
            except RuntimeError:
                alive, res = True, ""
            if not alive:
                try:
                    self.log_text(self.out / (self.name + ".log"))
                except RuntimeError as e:
                    print(f"marsauto: warning: could not save the log: {e}", flush=True)
                raise RuntimeError("payload returned before ready: " +
                                   (res.strip().splitlines()[-1] if res.strip() else ""))
            try:
                text = self.log_text()
            except RuntimeError as e:
                if time.time() - last_print >= 15:
                    last_print = time.time()
                    print(f"marsauto: t={time.time() - self.t0:.0f}s log fetch failed: {e}", flush=True)
                continue
            if self.ready in text:
                print(f"marsauto: ready after {time.time() - self.t0:.0f}s", flush=True)
                return
            if time.time() - last_print >= 15:
                last_print = time.time()
                print(f"marsauto: t={time.time() - self.t0:.0f}s log={len(text)} waiting for {self.ready!r}", flush=True)
        try:
            self.log_text(self.out / (self.name + ".log"))
        except RuntimeError as e:
            print(f"marsauto: warning: could not save the log: {e}", flush=True)
        raise RuntimeError(f"timeout waiting for {self.ready!r}")

    def _wait_exit(self, seq, timeout):
        pat = re.compile(rf"hostcmd: seq {seq} exit (-?\d+)")
        deadline = time.time() + timeout
        last_err = None
        last_state = None
        while True:
            try:
                text = self.log_text()
                last_err = None
            except RuntimeError as e:
                text, last_err = "", e
            m = pat.search(text)
            if m:
                begin = text.rfind(f"hostcmd: seq {seq} start")
                if begin >= 0:
                    body = text[begin + len(f"hostcmd: seq {seq} start"):m.start()].strip("\r\n")
                else:
                    body = ""
                return int(m.group(1)), body
            try:
                alive, res = running()
                last_state = result_state(res)
            except RuntimeError:
                alive = True
            if not alive:
                # the payload may have returned just after printing the exit marker
                try:
                    text = self.log_text()
                    m = pat.search(text)
                except RuntimeError:
                    m = None
                if m:
                    begin = text.rfind(f"hostcmd: seq {seq} start")
                    body = text[begin + len(f"hostcmd: seq {seq} start"):m.start()].strip("\r\n") if begin >= 0 else ""
                    return int(m.group(1)), body
                raise RuntimeError(f"payload returned (result={last_state!r}) before hostcmd seq {seq} finished")
            if time.time() >= deadline:
                break
            time.sleep(self.poll)
        try:
            self.log_text(self.out / (self.name + ".timeout.log"))
        except RuntimeError as e:
            last_err = e
        msg = f"timeout waiting for hostcmd seq {seq} exit"
        if last_err is not None:
            msg += f" (last log fetch failed: {last_err})"
        raise RuntimeError(msg)

    def send(self, steps, timeout=None):
        if timeout is None:
            timeout = self.cmd_timeout
        if "\n" in steps or "\r" in steps or len(steps.encode()) > 119:
            raise ValueError("host command must be one line of at most 119 UTF-8 bytes")
        expected = self.seq + 1
        ok, out = fb("oem", f"sh {steps}", timeout=20)
        if not ok:
            raise RuntimeError(f"oem sh {steps!r} refused:\n{out}".rstrip())
        m = re.search(r"^\(bootloader\)\s*(\d+)\s*$", out, re.M)
        if not m:
            raise RuntimeError(f"no sequence number in the oem sh reply:\n{out}".rstrip())
        seq = int(m.group(1))
        if seq != expected:
            raise RuntimeError(f"host command mailbox is at seq {seq}, expected {expected}")
        self.seq = seq
        rc, body = self._wait_exit(seq, timeout)
        if rc != 0:
            raise RuntimeError(f"rwtouch {steps!r} exit {rc}:\n{body}")
        return body

    def screenshot(self, name):
        ok, out = fb("oem", "screenshot", timeout=30)
        if not ok:
            raise RuntimeError("oem screenshot failed:\n" + out.rstrip())
        raw_path = self.out / (name + ".raw")
        part = raw_path.with_name(raw_path.name + ".part")
        raw_path.parent.mkdir(parents=True, exist_ok=True)
        try:
            part.unlink(missing_ok=True)
            ok, out = fb("get_staged", str(part), timeout=60)
            if not ok:
                raise RuntimeError("get_staged failed:\n" + out.rstrip())
            try:
                raw = part.read_bytes()
            except OSError as e:
                raise RuntimeError(f"the staged screenshot could not be read: {e}") from e
        finally:
            part.unlink(missing_ok=True)
        if not raw:
            raise RuntimeError("the staged screenshot is empty")
        # "getvar screen" describes the frame the last "oem screenshot" staged, so ask after it
        ok, out = fb("getvar", "screen", timeout=10)
        geom = screen_geometry(out) if ok else None
        if geom is None:
            raise RuntimeError("could not read the staged frame geometry:\n" + out.rstrip())
        w, h, stride = geom
        if len(raw) != stride * h:
            raise RuntimeError(f"staged screenshot is {len(raw)} bytes, but {w}x{h} stride {stride} needs {stride * h}")
        png = self.out / (name + ".png")
        png_part = png.with_name(png.name + ".part")
        try:
            save_png(raw, png_part, w, h, stride)
            os.replace(png_part, png)
        finally:
            png_part.unlink(missing_ok=True)
        print(f"marsauto: shot {png} ({w}x{h} stride {stride})", flush=True)
        return png

    def wait_log(self, timeout, text):
        if not text:
            raise ValueError("wait-log needs non-empty text")
        deadline = time.time() + timeout
        last_err = None
        while time.time() < deadline:
            try:
                if text in self.log_text():
                    return
                last_err = None
            except RuntimeError as e:
                last_err = e
            time.sleep(self.poll)
        msg = f"timeout waiting for log text {text!r}"
        if last_err is not None:
            msg += f" (last log fetch failed: {last_err})"
        raise RuntimeError(msg)

    def check(self):
        report, problems = health_report(self.health_text())
        print("marsauto: health " + json.dumps(report), flush=True)
        if problems:
            raise RuntimeError("health check failed: " + ", ".join(problems))
        return report

    def stop(self):
        if not stop_and_wait():
            raise RuntimeError("payload did not return after oem stop")
        self.log_text(self.out / (self.name + ".log"))
        print("marsauto: stopped; log saved", flush=True)

    def close_log(self):
        self.log_text(self.out / (self.name + ".log"))


def run_script(session, path):
    lines = Path(path).read_text(encoding="utf-8").splitlines()
    for lineno, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        op, _, arg = line.partition(" ")
        arg = arg.strip()
        try:
            if op == "wait":
                time.sleep(float(arg))
            elif op == "cmd":
                out = session.send(arg)
                if out:
                    print(out, flush=True)
            elif op == "shot":
                session.screenshot(arg)
            elif op == "log":
                text = session.log_text()
                p = session.out / (arg + ".log")
                p.write_text(text, encoding="utf-8", errors="replace")
                print(f"marsauto: log {p}", flush=True)
            elif op == "wait-log":
                sec, _, text = arg.partition(" ")
                if not text.strip():
                    raise RuntimeError("wait-log needs SECONDS TEXT")
                session.wait_log(float(sec), text.strip())
            elif op == "expect-log":
                if arg not in session.health_text():
                    raise RuntimeError(f"expected log text not found: {arg!r}")
            elif op == "expect-no":
                bad = session.health_text()
                if arg in bad:
                    raise RuntimeError(f"forbidden log text found: {arg!r}")
            elif op == "check":
                session.check()
            elif op == "battery":
                out = session.send("sysctl kern.hakios.battery_soc")
                m = re.search(r"rwtouch: sysctl kern\.hakios\.battery_soc = (-?\d+)", out)
                if not m:
                    raise RuntimeError("could not read battery_soc: " + out)
                soc = int(m.group(1))
                print(f"marsauto: battery {soc}%", flush=True)
                if arg and soc < int(arg):
                    raise RuntimeError(f"battery {soc}% is below {arg}%: stop, boot Android and charge to >=20%")
            elif op == "stop":
                session.stop()
            else:
                raise RuntimeError(f"unknown script command {op!r}")
        except Exception as e:
            raise RuntimeError(f"{path}:{lineno}: {line}: {e}") from e


def shell(session):
    print("marsauto: commands: <rwtouch steps>, battery [MIN], shot NAME, log NAME, health, "
          "wait SEC, stop, quit", flush=True)
    for raw in sys.stdin:
        line = raw.strip()
        if not line:
            continue
        if line in ("quit", "exit"):
            break
        try:
            if line == "health":
                session.check()
            elif line == "battery" or line.startswith("battery "):
                arg = line[7:].strip()
                out = session.send("sysctl kern.hakios.battery_soc")
                m = re.search(r"rwtouch: sysctl kern\.hakios\.battery_soc = (-?\d+)", out)
                if not m:
                    raise RuntimeError("could not read battery_soc: " + out)
                soc = int(m.group(1))
                print(f"marsauto: battery {soc}%", flush=True)
                if arg and soc < int(arg):
                    raise RuntimeError(f"battery {soc}% is below {arg}%: stop, boot Android and charge to >=20%")
            elif line.startswith("shot "):
                session.screenshot(line[5:].strip())
            elif line.startswith("log "):
                p = session.out / (line[4:].strip() + ".log")
                p.write_text(session.log_text(), encoding="utf-8", errors="replace")
                print(f"marsauto: log {p}", flush=True)
            elif line.startswith("wait "):
                time.sleep(float(line[5:]))
            elif line == "stop":
                session.stop()
            else:
                out = session.send(line)
                if out:
                    print(out, flush=True)
        except Exception as e:
            print(f"marsauto: error: {e}", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="kind", required=True)

    for kind in ("run", "shell"):
        p = sub.add_parser(kind)
        p.add_argument("name")
        p.add_argument("--payload", required=True)
        if kind == "run":
            p.add_argument("--script", help="scenario file (see Script lines above)")
            p.add_argument("--timeout", type=float, default=300.0, help="seconds to wait for boot + server ready")
            p.add_argument("--cmd-timeout", type=float, default=CMD_TIMEOUT, help="seconds to wait for one rwtouch command")
        else:
            p.add_argument("--timeout", type=float, default=300.0, help="seconds to wait for boot + server ready")
            p.add_argument("--cmd-timeout", type=float, default=CMD_TIMEOUT, help="seconds to wait for one rwtouch command")
        p.add_argument("--out", default=str(DEFAULT_OUT))
        p.add_argument("--ready", default=READY)
        p.add_argument("--stop", action="store_true", help="oem stop at the end instead of leaving iOS running")

    h = sub.add_parser("health")
    h.add_argument("log")
    h.add_argument("--json", action="store_true")

    a = ap.parse_args()
    if a.kind == "health":
        report, problems = health_report(Path(a.log).read_text(encoding="utf-8", errors="replace"))
        print(json.dumps(report, indent=2) if a.json else json.dumps(report))
        if problems:
            print("FAIL: " + ", ".join(problems), file=sys.stderr)
            sys.exit(1)
        print("PASS")
        return

    session = Session(a.name, a.payload, a.out, ready=a.ready, boot_timeout=a.timeout)
    session.cmd_timeout = a.cmd_timeout
    failed = None
    try:
        session.boot()
        if a.kind == "shell":
            shell(session)
        elif a.script:
            run_script(session, a.script)
    except Exception as e:
        failed = e
        print(f"marsauto: FAIL: {e}", file=sys.stderr, flush=True)
    finally:
        if a.stop:
            try:
                session.stop()
            except Exception as e:
                print(f"marsauto: warning: stop failed: {e}", file=sys.stderr, flush=True)
        try:
            session.close_log()
        except Exception as e:
            print(f"marsauto: warning: could not save the final log: {e}", file=sys.stderr, flush=True)
    if failed is not None:
        sys.exit(1)


if __name__ == "__main__":
    main()
