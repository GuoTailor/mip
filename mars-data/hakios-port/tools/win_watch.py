import sys, time, os
import win32gui
from PIL import ImageGrab

out = sys.argv[1] if len(sys.argv) > 1 else "."
dur = float(sys.argv[2]) if len(sys.argv) > 2 else 80
os.makedirs(out, exist_ok=True)
last = None
shots = 0
end = time.time() + dur
while time.time() < end:
    wins = []
    def cb(h, _):
        if win32gui.IsWindowVisible(h):
            t = win32gui.GetWindowText(h)
            if t:
                wins.append((win32gui.GetClassName(h), t))
    try:
        win32gui.EnumWindows(cb, None)
    except Exception as e:
        print("enum err", e, flush=True)
    sig = tuple(wins)
    now = time.strftime("%H:%M:%S")
    if sig != last:
        last = sig
        print(now, "WINDOWS", flush=True)
        for c, t in wins:
            print("   ", c, "|", t.encode("ascii", "replace").decode(), flush=True)
        shots += 1
        ImageGrab.grab().save(os.path.join(out, f"w{shots:02d}.png"))
    time.sleep(1.5)
