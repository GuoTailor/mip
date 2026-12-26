#!/usr/bin/env python3
"""run8one.py NAME PAYLOAD: stage+run on an idle xnuloader, watch for return or reset.

If the loader is idle with the payload staged, runs it and watches for a loader result
(returned/...) for --watch seconds; if none, waits for the watchdog reset back to Android
(adb device) for --reset seconds. Saves NAME.log when the loader returned.
"""
import argparse, os, re, subprocess, sys, time

FB = ['fastboot', '-s', 'xnuloader']


def run(args, timeout=8):
    try:
        r = subprocess.run(args, capture_output=True, text=True, encoding='utf-8', errors='replace',
                           stdin=subprocess.DEVNULL, timeout=timeout)
        return r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        return 'TIMEOUT'


def state():
    f = run(['fastboot', 'devices'], 3).strip().replace('\n', ' | ')
    a = run(['adb', 'devices'], 3).replace('List of devices attached', '').strip().replace('\n', ' | ')
    return f, a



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
    ap.add_argument('--watch', type=float, default=70)
    ap.add_argument('--reset', type=float, default=260)
    ap.add_argument('--out', default='E:/hackios/mars-data/hakios-port/tmp-bt/live-8core')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    check_payload(a.payload)
    print('stage', run(FB + ['stage', a.payload], 60).strip().splitlines()[-2:], flush=True)
    t0 = time.time()
    print('run', run(FB + ['oem', 'run'], 10).strip().splitlines()[:1], flush=True)
    outcome = None
    last = ''
    while time.time() - t0 < a.watch:
        time.sleep(2)
        f, ad = state()
        s = f'fb=[{f}] adb=[{ad}]'
        if s != last:
            print(f'{time.time()-t0:5.1f}s {s}', flush=True)
            last = s
        if 'xnuloader' in f:
            r = run(FB + ['getvar', 'result'], 8)
            m = re.search(r'result:\s*(\S+)', r)
            if m and m.group(1) not in ('running',):
                print(f'{time.time()-t0:5.1f}s RESULT {r.strip().splitlines()[0]}', flush=True)
                outcome = 'returned'
                break
        if 'fe59b3e9' in ad and '\tdevice' in ad:
            outcome = 'reset'
            print(f'{time.time()-t0:5.1f}s ANDROID BACK', flush=True)
            break
    if outcome == 'returned':
        run(FB + ['oem', 'log'], 20)
        p = os.path.join(a.out, a.name + '.log')
        run(FB + ['get_staged', p], 60)
        print('log', p, os.path.getsize(p) if os.path.exists(p) else 'missing')
        return
    if outcome is None:
        print('no return yet; waiting for watchdog reset...', flush=True)
        while time.time() - t0 < a.reset:
            time.sleep(4)
            f, ad = state()
            if 'fe59b3e9' in ad and '\tdevice' in ad:
                outcome = 'reset'
                print(f'{time.time()-t0:5.1f}s ANDROID BACK', flush=True)
                break
    print('outcome', outcome or 'timeout')


if __name__ == '__main__':
    main()
