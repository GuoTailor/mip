#!/usr/bin/env python3
"""Offline tests for device.py and cycle.py with a fake fastboot device (no phone needed).

run: python darwin/tools/marsauto/tests/test-tools.py
"""
import contextlib
import io
import json
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent.parent
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(HERE.parent))
import marsauto  # noqa: E402
import device  # noqa: E402
import cycle  # noqa: E402


def make_payload(path):
    def entry(name, data):
        return (name.encode().ljust(16, b"\0") + struct.pack("<II", len(data), 0) + data +
                b"\0" * (-len(data) % 16))
    body = entry("kernel", b"K" * 128) + entry("resident", b"R" * 64) + entry("cmdline", b"debug=1\0") + b"\0" * 24
    Path(path).write_bytes(b"XNUP" + struct.pack("<I", len(body)) + body)


class FakeDevice:
    def __init__(self):
        self.values = {
            "product": "xnuloader", "board": "mars", "version": "0.5", "current-slot": "a",
            "result": "idle 0 0", "boot-menu": "off", "battery": "55 3900 -200 1", "screen": "4 2 16",
        }
        self.calls = []
        self.seq = 0
        self.log = b""
        self.staged = b""
        self.raw = bytes(16 * 2)
        self.ready_log = b"hostcmd: server ready\n"

    def fb(self, *args, timeout=30):
        self.calls.append(args)
        a = args
        if a[0] == "getvar":
            name = a[1]
            if name == "result":
                return True, f"result: {self.values['result']}\nFinished. Total time: 0.001s\n"
            return True, f"{name}: {self.values.get(name, '')}\nFinished. Total time: 0.001s\n"
        if a[0] == "stage":
            return True, "Sending payload OKAY [ 0.001s]\n"
        if a == ("oem", "run"):
            self.values["result"] = "running 0 0"
            self.log = b"XNULOADER v3\n" + self.ready_log
            return True, "OKAY [ 0.001s]\n"
        if a == ("oem", "log"):
            self.staged = self.log
            return True, "OKAY [ 0.001s]\n"
        if a[0] == "get_staged":
            Path(a[1]).write_bytes(self.staged)
            return True, "Sending staged OKAY [ 0.001s]\n"
        if a[0] == "oem" and len(a) > 1 and a[1].startswith("sh "):
            text = a[1][3:]
            self.seq += 1
            out = b"rwtouch: ps: 12 processes\n" if text == "ps" else b""
            self.log += f"hostcmd: seq {self.seq} start\n".encode() + out + f"hostcmd: seq {self.seq} exit 0\n".encode()
            return True, f"(bootloader) {self.seq}\nOKAY [ 0.001s]\n"
        if a == ("oem", "screenshot"):
            self.staged = self.raw
            return True, "OKAY [ 0.001s]\n"
        if a == ("oem", "stop"):
            self.values["result"] = "returned 123 0"
            return True, "OKAY [ 0.001s]\n"
        if a == ("oem", "recovery"):
            self.values["boot-menu"] = "off"
            return True, "OKAY [ 0.001s]\n"
        if a == ("oem", "android"):
            self.values["result"] = "idle 0 0"
            return True, "OKAY [ 0.001s]\n"
        if a == ("reboot",):
            return True, "OKAY [ 0.001s]\n"
        return False, f"FAILED (remote: 'unexpected {a}')\n"


class ToolTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.dev = FakeDevice()
        self.contexts = [
            patch.object(marsauto, "fb", side_effect=self.dev.fb),
            patch.object(marsauto, "fb_devices", return_value="xnuloader\tfastboot\n"),
            patch("time.sleep", lambda _s: None),
        ]
        for c in self.contexts:
            c.start()

    def tearDown(self):
        for c in reversed(self.contexts):
            c.stop()
        shutil.rmtree(self.tmp, ignore_errors=True)

    def payload(self):
        p = self.tmp / "run-auto.bin"
        make_payload(p)
        return p

    def script(self, lines):
        p = self.tmp / "case.auto"
        p.write_text("\n".join(lines) + "\n", encoding="utf-8")
        return p

    def run_cycle(self, lines, extra=()):
        out = self.tmp / "out"
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            rc = cycle.main(["round1", "--payload", str(self.payload()), "--script",
                             str(self.script(lines)), "--out", str(out), *extra])
        manifest = json.loads((out / "round1.manifest.json").read_text(encoding="utf-8"))
        return rc, out, manifest

    def test_payload_info(self):
        info = cycle.payload_info(self.payload())
        self.assertEqual(info["entries"], {"kernel": 128, "resident": 64, "cmdline": 8})
        self.assertEqual(info["cmdline"], "debug=1")
        bad = self.tmp / "bad.bin"
        bad.write_bytes(b"ANDROID!")
        with self.assertRaises(RuntimeError):
            cycle.payload_info(bad)

    def test_cycle_happy_leaves_ios_running(self):
        rc, out, m = self.run_cycle(["cmd ps", "shot home", "check"])
        self.assertEqual(rc, 0, m.get("failure"))
        self.assertEqual(m["result"], "PASS")
        self.assertFalse(m["stopped"])
        self.assertTrue((out / "round1.report.txt").is_file())
        self.assertTrue((out / "round1.log").is_file())
        self.assertEqual(m["screenshots"], [{"name": "home", "path": str(out / "home.png"), "exists": True}])
        self.assertEqual((out / "home.png").read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(self.dev.values["result"], "running 0 0")
        self.assertNotIn(("oem", "stop"), self.dev.calls)
        self.assertEqual(m["health_problems"], [])

    def test_cycle_low_battery_stops_before_staging(self):
        self.dev.values["battery"] = "10 3600 -100 1"
        rc, out, m = self.run_cycle(["check"])
        self.assertEqual(rc, 1)
        self.assertEqual(m["result"], "FAIL")
        self.assertIn("below 20%", m["failure"])
        self.assertNotIn("stage", [c[0] for c in self.dev.calls])
        self.assertTrue((out / "round1.report.txt").is_file())

    def test_cycle_battery_gate_can_be_skipped(self):
        self.dev.values["battery"] = "10 3600 -100 1"
        rc, _, m = self.run_cycle(["check"], extra=("--min-battery", "0"))
        self.assertEqual(rc, 0, m.get("failure"))

    def test_cycle_health_failure_fails_round(self):
        self.dev.ready_log = b"hostcmd: server ready\nAnnibaleGPU client refused (0xe00002c7)\n"
        rc, _, m = self.run_cycle(["check"])
        self.assertEqual(rc, 1)
        self.assertEqual(m["result"], "FAIL")
        self.assertIn("gpu_client_refused=1", m["health_problems"])

    def test_cycle_stop_tears_down_and_verifies_product(self):
        rc, _, m = self.run_cycle(["check"], extra=("--stop",))
        self.assertEqual(rc, 0, m.get("failure"))
        self.assertTrue(m["stopped"])
        self.assertEqual(m["device_after"]["result_state"], "returned")
        self.assertIn(("oem", "stop"), self.dev.calls)

    def test_cycle_locks_active_boot_menu(self):
        self.dev.values["boot-menu"] = "active"
        rc, _, m = self.run_cycle(["check"])
        self.assertEqual(rc, 0, m.get("failure"))
        self.assertIn(("oem", "recovery"), self.dev.calls)
        self.assertEqual(m["device_before"]["boot_menu"], "off")

    def test_device_state_and_battery(self):
        info = device.device_info()
        self.assertTrue(info["on_usb"])
        self.assertEqual(info["product"], "xnuloader")
        self.assertEqual(info["result_state"], "idle")
        self.assertEqual(info["battery_parsed"], {"soc_percent": 55, "voltage_mv": 3900, "current_ma": -200,
                                                  "charging": True})
        self.assertEqual(device.battery_problems(info, 20), ([], []))
        self.dev.values["battery"] = "15 3700 -180 1"
        problems, _ = device.battery_problems(device.device_info(), 20)
        self.assertIn("below 20%", problems[0])

    def test_device_capture_log_and_shot(self):
        self.dev.log = b"loader line\n"
        path, size = device.capture_log(self.tmp / "dev.log")
        self.assertEqual((path.read_bytes(), size), (b"loader line\n", 12))
        png, geom = device.capture_screenshot(self.tmp / "dev.png")
        self.assertEqual(geom, (4, 2, 16))
        self.assertEqual(png.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
        self.assertFalse(list(self.tmp.glob("*.part")))

    def test_device_refuses_android_and_reboot_while_running(self):
        self.dev.values["result"] = "running 0 0"
        with self.assertRaises(RuntimeError):
            device.to_android()
        with self.assertRaises(RuntimeError):
            device.reboot()
        device.reboot(force=True)
        self.assertIn(("reboot",), self.dev.calls)
        self.dev.values["result"] = "idle 0 0"
        device.to_android()
        self.assertIn(("oem", "android"), self.dev.calls)

    def test_device_stop_checks_terminal_result(self):
        self.dev.values["result"] = "running 0 0"
        state = device.stop_device(wait=0)
        self.assertEqual(state, "returned")
        # a non-terminal reply is rejected
        self.dev.values["result"] = "idle 0 0"
        with patch.object(device, "getvar", return_value="not-xnuloader"):
            with self.assertRaises(RuntimeError):
                device.stop_device(wait=0)

    def test_device_cli_state_json(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = device.main(["state", "--json"])
        self.assertEqual(rc, 0)
        self.assertEqual(json.loads(buf.getvalue())["product"], "xnuloader")


if __name__ == "__main__":
    unittest.main(verbosity=2)
