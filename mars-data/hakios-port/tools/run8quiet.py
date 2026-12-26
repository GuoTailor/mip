#!/usr/bin/env python3
"""run8quiet.py NAME PAYLOAD WAIT: 8-core round with no USB polling while the kernel runs.

The kernel owns the loader's core, so the USB device is not serviced while it runs; host
control requests that time out can make the host reset the port.  Wait WAIT seconds after
"oem run" (past the return timer) before talking to the loader again.
"""
import os, re, subprocess, sys, time

FB = ['fastboot', '-s', 'xnuloader']
LK = ['fastboot', '-s', 'fe59b3e9']
LOADER = os.environ.get('LOADER', 'E:/hackios/mars-data/hakios-port/tmp-bt/bootmenu-final.img')
OUT = 'E:/hackios/mars-data/hakios-port/tmp-bt/live-8core'


def run(args, timeout=15):
    try:
        r = subprocess.run(args, capture_output=True, text=True, encoding='utf-8', errors='replace',
                           stdin=subprocess.DEVNULL, timeout=timeout)
        return r.returncode, (r.stdout or '') + (r.stderr or '')
    except subprocess.TimeoutExpired:
        return -1, 'TIMEOUT'


def wait_adb(limit=120):
    t0 = time.time()
    while time.time() - t0 < limit:
        _, a = run(['adb', 'devices'], 3)
        if 'fe59b3e9' in a and '\tdevice' in a:
            return True
        time.sleep(3)
    return False


def main():
    name, payload, wait = sys.argv[1], sys.argv[2], float(sys.argv[3])
    os.makedirs(OUT, exist_ok=True)
    if not wait_adb(5):
        sys.exit('no Android on USB')
    run(['adb', '-s', 'fe59b3e9', 'reboot', 'bootloader'], 20)
    t0 = time.time()
    while time.time() - t0 < 180:
        _, f = run(['fastboot', 'devices'], 3)
        if 'fe59b3e9' in f:
            break
        time.sleep(1)
    else:
        sys.exit('LK fastboot did not appear')
    rc, out = run(LK + ['boot', LOADER], 90)
    if 'OKAY' not in out:
        sys.exit('fastboot boot loader failed: ' + out[-200:])
    t0 = time.time()
    while time.time() - t0 < 180:
        _, f = run(['fastboot', 'devices'], 3)
        if 'xnuloader' in f:
            break
        time.sleep(1)
    else:
        sys.exit('xnuloader did not appear')
    _, out = run(FB + ['stage', payload], 120)
    if 'OKAY' not in out:
        sys.exit('stage failed: ' + out[-200:])
    t_run = time.time()
    _, out = run(FB + ['oem', 'run'], 20)
    if 'OKAY' not in out:
        sys.exit('oem run failed: ' + out[-200:])
    print('run started', time.strftime('%H:%M:%S'), 'wait', wait, flush=True)
    time.sleep(wait)
    rc, r = run(FB + ['getvar', 'result'], 10)
    print('%.1fs getvar rc=%d: %s' % (time.time() - t_run, rc, r.strip().replace('\n', ' | ')[:300]), flush=True)
    m = re.search(r'result:\s*(\S+)', r)
    if m and m.group(1) == 'returned':
        run(FB + ['oem', 'log'], 20)
        p = os.path.join(OUT, name + '.log')
        run(FB + ['get_staged', p], 60)
        print('log', p, os.path.getsize(p) if os.path.exists(p) else 0, 'bytes')
        return
    print('no return; waiting for reset to Android...', flush=True)
    wait_adb(260)


if __name__ == '__main__':
    main()
