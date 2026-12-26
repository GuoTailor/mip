#!/usr/bin/env python3
"""polltest.py NAME PAYLOAD LOGAT: stage+run, poll getvar result every second; at LOGAT seconds
send oem log + get_staged, then keep polling until the run returns or 70 s."""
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


def main():
    name, payload, logat = sys.argv[1], sys.argv[2], float(sys.argv[3])
    os.makedirs(OUT, exist_ok=True)
    _, a = run(['adb', 'devices'], 3)
    if 'fe59b3e9' in a and '\tdevice' in a:
        run(['adb', '-s', 'fe59b3e9', 'reboot', 'bootloader'], 20)
        t0 = time.time()
        while time.time() - t0 < 180:
            _, f = run(['fastboot', 'devices'], 3)
            if 'fe59b3e9' in f:
                break
            time.sleep(1)
    rc, out = run(LK + ['boot', LOADER], 90)
    t0 = time.time()
    while time.time() - t0 < 180:
        _, f = run(['fastboot', 'devices'], 3)
        if 'xnuloader' in f:
            break
        time.sleep(1)
    _, out = run(FB + ['stage', payload], 180)
    if 'OKAY' not in out:
        sys.exit('stage failed: ' + out[-200:])
    t_run = time.time()
    _, out = run(FB + ['oem', 'run'], 20)
    if 'OKAY' not in out:
        sys.exit('oem run failed: ' + out[-200:])
    print('run started', time.strftime('%H:%M:%S'), flush=True)
    did_log = False
    last_print = 0
    while time.time() - t_run < 75:
        now = time.time() - t_run
        rc, r = run(FB + ['getvar', 'result'], 3)
        m = re.search(r'result:\s*(\S+)', r)
        state = m.group(1) if m else ('TIMEOUT' if rc < 0 else 'ERR')
        if not did_log and now >= logat:
            did_log = True
            rc2, o = run(FB + ['oem', 'log'], 8)
            print('%.1fs oem log rc=%d %s' % (now, rc2, o.strip().splitlines()[0] if o.strip() else ''), flush=True)
            rc3, o = run(FB + ['get_staged', os.path.join(OUT, name + '.log')], 20)
            print('%.1fs get_staged rc=%d %s' % (now, rc3, o.strip().splitlines()[0] if o.strip() else ''), flush=True)
        if now - last_print >= 3 or state not in ('running', 'TIMEOUT'):
            last_print = now
            print('%.1fs result=%s' % (now, state), flush=True)
        if state == 'returned':
            break
        time.sleep(1)


if __name__ == '__main__':
    main()
