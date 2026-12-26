#!/usr/bin/env python3
"""run8core.py: one full 8-core (cpus=8, kernel on core 0, no loader watcher) round.

Device starts in Android (slot b).  The round: adb reboot bootloader -> LK fastboot boot the
RAM loader image (bootmenu-gov6.img) -> wait xnuloader -> stage PAYLOAD -> oem run -> wait for
either a loader result (returned ...) or the watchdog reset back into Android.

usage: run8core.py NAME PAYLOAD [--loader IMG] [--timeout SEC] [--out DIR]
Saves NAME.log (loader + kernel log when it returns), NAME.report.txt.
"""
import argparse, os, re, subprocess, sys, time

FB = ['fastboot', '-s', 'xnuloader']
LK = ['fastboot', '-s', 'fe59b3e9']


def run(args, timeout=15):
    try:
        r = subprocess.run(args, capture_output=True, text=True, encoding='utf-8', errors='replace',
                           stdin=subprocess.DEVNULL, timeout=timeout)
        return r.returncode, (r.stdout or '') + (r.stderr or '')
    except subprocess.TimeoutExpired:
        return -1, 'TIMEOUT'


def usb_state():
    _, f = run(['fastboot', 'devices'], 3)
    _, a = run(['adb', 'devices'], 3)
    f = f.replace('List of devices attached', '').strip()
    a = a.replace('List of devices attached', '').strip()
    return f, a


def wait_android(limit=120):
    t0 = time.time()
    while time.time() - t0 < limit:
        f, a = usb_state()
        if 'fe59b3e9' in a and '\tdevice' in a:
            return True
        time.sleep(3)
    return False


def wait_loader(limit=120):
    t0 = time.time()
    last = None
    while time.time() - t0 < limit:
        f, _ = usb_state()
        if f != last:
            print(f'wait_loader {time.time()-t0:5.1f}s [{f}]', flush=True)
            last = f
        if 'xnuloader' in f:
            return True
        time.sleep(2)
    return False



def check_payload(path):
    """Require loader_return_after= in the payload cmdline (cpus=8 has no loader loop to end the run)."""
    sys.path.insert(0, 'E:/hackios/hakios-xnu-kernel/tools')
    import image
    e = dict(image.payload_entries(open(path, 'rb').read()))
    cl = e['cmdline'].split(b'\0')[0].decode()
    if 'loader_return_after=' not in cl:
        sys.exit('refusing payload without loader_return_after= (the 8-core kernel would run forever): ' + cl)
    print('cmdline ok:', cl[-160:], flush=True)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('payload')
    ap.add_argument('--loader', default='E:/hackios/mars-data/hakios-port/tmp-bt/bootmenu-gov8.img')
    ap.add_argument('--timeout', type=float, default=260)
    ap.add_argument('--out', default='E:/hackios/mars-data/hakios-port/tmp-bt/live-8core')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    rep = []

    def note(s):
        print(s, flush=True)
        rep.append(s)

    f, ad = usb_state()
    lk = 'fe59b3e9' in f
    if not lk:
        if not wait_android(60):
            note(f'no Android on USB (fb=[{f}] adb=[{ad}])')
            sys.exit(2)
        rc, out = run(['adb', '-s', 'fe59b3e9', 'reboot', 'bootloader'], 20)
        print(f'adb reboot bootloader rc={rc} out={out.strip()[:80]}', flush=True)
        t0 = time.time()
        last = None
        while time.time() - t0 < 180:
            f, _ = usb_state()
            if f != last:
                print(f'wait_lk {time.time()-t0:5.1f}s [{f}]', flush=True)
                last = f
            if 'fe59b3e9' in f:
                lk = True
                break
            time.sleep(1)
    if not lk:
        note('LK fastboot did not appear')
        sys.exit(2)
    t_boot = time.time()
    rc, out = run(LK + ['boot', a.loader], 90)
    print(f'fastboot boot rc={rc} took {time.time()-t_boot:.1f}s', flush=True)
    if 'OKAY' not in out:
        note('fastboot boot loader failed: ' + out.strip()[-200:])
        sys.exit(2)
    if not wait_loader(180):
        note('xnuloader did not appear')
        sys.exit(2)
    check_payload(a.payload)
    _, out = run(FB + ['stage', a.payload], 120)
    if 'OKAY' not in out:
        note('stage failed: ' + out.strip()[-200:])
        sys.exit(2)
    t_run = time.time()
    _, out = run(FB + ['oem', 'run'], 20)
    if 'OKAY' not in out:
        note('oem run failed: ' + out.strip()[-200:])
        sys.exit(2)
    note(f'run started {time.strftime("%H:%M:%S")} payload {os.path.basename(a.payload)}')

    outcome = None
    last = ''
    while time.time() - t_run < a.timeout:
        time.sleep(3)
        f, ad = usb_state()
        now = time.time() - t_run
        s = f'fb=[{f.replace(chr(10), " | ")}] adb=[{ad.replace(chr(10), " | ")}]'
        if s != last:
            note(f'{now:5.1f}s {s}')
            last = s
        if 'xnuloader' in f or '????????????' in f or now > 20:
            rc, r = run(FB + ['getvar', 'result'], 4)
            m = re.search(r'result:\s*(\S+)', r)
            if m and m.group(1) not in ('running',):
                outcome = 'returned'
                note(f'{now:5.1f}s loader result: {r.strip().splitlines()[0] if r.strip() else ""}')
                break
        if 'fe59b3e9' in ad and '\tdevice' in ad:
            outcome = 'reset'
            note(f'{now:5.1f}s Android is back (watchdog reset)')
            break
    if outcome is None:
        outcome = 'timeout'
        note('timeout watching')

    logpath = os.path.join(a.out, a.name + '.log')
    if outcome == 'returned':
        run(FB + ['oem', 'log'], 20)
        run(FB + ['get_staged', logpath], 60)
        note(f'log {logpath} {os.path.getsize(logpath) if os.path.exists(logpath) else 0} bytes')
    else:
        note('no log (no loader watcher with cpus=8)')
    report = os.path.join(a.out, a.name + '.report.txt')
    with open(report, 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(rep) + '\n')
    note(f'outcome {outcome}')


if __name__ == '__main__':
    main()
