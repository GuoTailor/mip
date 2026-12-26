import subprocess, sys, threading, time, queue, os, re

outdir = sys.argv[1]
payload = sys.argv[2]
os.makedirs(outdir, exist_ok=True)
script = r"E:\hackios\hakios-xnu-kernel\darwin\tools\marsauto.py"
p = subprocess.Popen([sys.executable, "-u", script, "shell", os.path.basename(outdir), "--payload", payload,
                      "--out", outdir, "--timeout", "220", "--stop"],
                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                     text=True, bufsize=1, cwd=os.path.dirname(script))
lines = []
q = queue.Queue()
lock = threading.Lock()

def reader():
    for line in p.stdout:
        line = line.rstrip("\n")
        with lock:
            lines.append(line)
        print("DEV|", line, flush=True)
        q.put(line)
threading.Thread(target=reader, daemon=True).start()

def wait_for(pred, timeout, mark=0):
    """Wait for a matching line at index >= mark."""
    deadline = time.time() + timeout
    with lock:
        for l in lines[mark:]:
            if pred(l):
                return l
    while time.time() < deadline:
        try:
            l = q.get(timeout=min(0.5, max(0.01, deadline - time.time())))
        except queue.Empty:
            continue
        if pred(l):
            return l
    return None

def drain():
    while True:
        try:
            q.get_nowait()
        except queue.Empty:
            break

# wait server ready
if not wait_for(lambda l: "marsauto: commands:" in l or "marsauto: FAIL" in l, 240):
    print("DRV no prompt", flush=True)
    sys.exit(1)

qf = os.path.join(outdir, "queue.txt")
open(qf, "w").close()
pos = 0
print("DRV ready; append commands to", qf, flush=True)
while True:
    time.sleep(0.3)
    if p.poll() is not None:
        print("DRV process exited", p.returncode, flush=True)
        break
    try:
        data = open(qf, "r").read()
    except FileNotFoundError:
        continue
    new = data[pos:]
    if "\n" not in new:
        continue
    chunk, sep, rest = new.rpartition("\n")
    pos += len(chunk) + 1
    for raw in chunk.splitlines():
        cmd = raw.strip()
        if not cmd:
            continue
        print("DRV>", cmd, flush=True)
        if cmd.startswith("wait "):
            time.sleep(float(cmd.split()[1]))
            continue
        if cmd in ("quit", "exit"):
            try:
                p.stdin.write("quit\n"); p.stdin.flush()
            except Exception:
                pass
            time.sleep(1)
            continue
        if cmd == "stop" or cmd.startswith("shot ") or cmd.startswith("log ") or cmd == "battery" or cmd.startswith("battery "):
            with lock:
                mark = len(lines)
            p.stdin.write(cmd + "\n"); p.stdin.flush()
            if cmd.startswith("shot "):
                name = cmd.split(None, 1)[1]
                r = wait_for(lambda l, name=name: "marsauto: shot" in l and name in l, 30, mark)
            elif cmd.startswith("log "):
                r = wait_for(lambda l: "marsauto: log" in l, 30, mark)
            elif cmd == "battery" or cmd.startswith("battery "):
                r = wait_for(lambda l: "marsauto: battery" in l or "marsauto: error" in l, 30, mark)
            else:
                r = wait_for(lambda l: "marsauto: stopped" in l or "marsauto: product" in l, 120, mark)
            print("DRV res:", r, flush=True)
            continue
        # rwtouch steps
        with lock:
            mark = len(lines)
        p.stdin.write(cmd + "\n"); p.stdin.flush()
        r = wait_for(lambda l: "rwtouch:" in l or "marsauto: error" in l, 45, mark)
        if r is None:
            print("DRV cmd timeout:", cmd, flush=True)
        else:
            # collect possible additional lines briefly
            time.sleep(0.4)
print("DRV done", flush=True)
