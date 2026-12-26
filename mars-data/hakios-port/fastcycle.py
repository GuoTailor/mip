#!/usr/bin/env python3
"""fastcycle.py: one run of a payload on the resident xnuloader, without rebooting Android or
re-staging the system image.

usage: fastcycle.py NAME PAYLOAD [--marker TEXT] [--timeout SEC] [--poll SEC] [--grace SEC] [--shot]

Stages PAYLOAD (25 MB, <1 s), runs it, and every POLL seconds fetches the live log (oem log /
get_staged) as NAME.raw.live.N so frames.py can read the snapshots. When TEXT appears in the log
(rc.jobs.fps ends its gestures at the to_bench line), or the run returns by itself, or TIMEOUT
passes, the script stops the run with oem stop if it is still running, and writes the final log
NAME.raw (plus NAME.shot.raw and NAME.png when --shot is given). Device commands are strictly
serial: nothing else may talk to xnuloader while this runs.
"""
import argparse, os, re, struct, subprocess, sys, time, zlib

FB = ['fastboot', '-s', 'xnuloader']


def fb(*args, timeout=30):
    r = subprocess.run(FB + list(args), capture_output=True, text=True, timeout=timeout)
    return r.stdout + r.stderr


def running():
    out = fb('getvar', 'result', timeout=10)
    return 'returned' not in out, out


def save_log(path):
    fb('oem', 'log', timeout=20)
    fb('get_staged', path, timeout=60)
    try:
        with open(path, 'rb') as f:
            return f.read()
    except OSError:
        return b''


def png_from_rgba(raw, path):
    w, h, bpr = 1440, 3200, 5760
    out = bytearray()
    for y in range(h):
        out.append(0)
        out.extend(raw[y * bpr:(y + 1) * bpr])

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)

    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + \
        chunk(b'IDAT', zlib.compress(bytes(out), 6)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('payload')
    ap.add_argument('--marker', default='')
    ap.add_argument('--timeout', type=float, default=360)
    ap.add_argument('--poll', type=float, default=15)
    ap.add_argument('--grace', type=float, default=2)
    ap.add_argument('--shot', action='store_true')
    ap.add_argument('--out', default='E:/hackios/mars-data/hakios-port')
    a = ap.parse_args()

    dev = fb('devices', timeout=10)
    if 'xnuloader' not in dev:
        sys.exit('fastcycle: xnuloader not on USB:\n' + dev)

    print(f'fastcycle: stage {os.path.basename(a.payload)}', flush=True)
    out = fb('stage', a.payload, timeout=120)
    if 'OKAY' not in out:
        sys.exit('fastcycle: stage failed:\n' + out)
    out = fb('oem', 'run', timeout=20)
    if 'OKAY' not in out:
        sys.exit('fastcycle: oem run failed:\n' + out)
    t0 = time.time()
    print(f'fastcycle: running at {time.strftime("%H:%M:%S")}', flush=True)

    live_n = 0
    stopped = False
    final = os.path.join(a.out, a.name + '.raw')
    while True:
        time.sleep(a.poll if live_n else min(a.poll, 5))
        alive, res = running()
        now = time.time() - t0
        if not alive:
            print(f'fastcycle: returned by itself after {now:.0f}s: {res.strip().splitlines()[-1] if res.strip() else ""}', flush=True)
            break
        live_n += 1
        lp = f'{final}.live.{live_n}'
        data = save_log(lp)
        txt = data.decode('utf-8', 'replace')
        print(f'fastcycle: t={now:.0f}s live={len(data)} marker={txt.count(a.marker) if a.marker else "-"}', flush=True)
        if a.marker and a.marker in txt:
            if a.shot:
                fb('oem', 'screenshot', timeout=20)
                shot = os.path.join(a.out, a.name + '.shot.raw')
                fb('get_staged', shot, timeout=60)
                try:
                    png_from_rgba(open(shot, 'rb').read(), os.path.join(a.out, a.name + '.png'))
                except OSError:
                    pass
            time.sleep(a.grace)
            fb('oem', 'stop', timeout=20)
            for _ in range(30):
                alive, res = running()
                if not alive:
                    break
                time.sleep(1)
            print(f'fastcycle: stopped on marker after {time.time() - t0:.0f}s', flush=True)
            stopped = True
            break
        if now >= a.timeout:
            fb('oem', 'stop', timeout=20)
            for _ in range(30):
                alive, res = running()
                if not alive:
                    break
                time.sleep(1)
            print(f'fastcycle: timeout after {now:.0f}s, stopped', flush=True)
            stopped = True
            break

    save_log(final)
    size = os.path.getsize(final) if os.path.exists(final) else 0
    print(f'fastcycle: final log {final} ({size} bytes, {live_n} snapshots)', flush=True)


if __name__ == '__main__':
    main()
