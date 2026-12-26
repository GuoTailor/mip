#!/usr/bin/env python3
"""vshot.py NAME PAYLOAD MARKER[,MARKER...] [--timeout SEC]: stage + run payload, poll the live log,
and take an oem screenshot at each marker (serial fastboot), converting BGRA scanout to PNG."""
import argparse, os, struct, subprocess, sys, time, zlib

FB = ['fastboot', '-s', 'xnuloader']
OUT = 'E:/hackios/mars-data/hakios-port'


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

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)

    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + \
        chunk(b'IDAT', zlib.compress(bytes(out), 6)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(data)


def geometry():
    out = fb('getvar', 'screen', timeout=10)
    for tok in out.replace(':', ' ').split():
        if 'x' in tok:
            p = tok.split('x')
            if len(p) == 2 and p[0].isdigit() and p[1].isdigit():
                return int(p[0]), int(p[1])
    return 1320, 2868


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('payload')
    ap.add_argument('markers')
    ap.add_argument('--timeout', type=float, default=300)
    ap.add_argument('--poll', type=float, default=2)
    a = ap.parse_args()
    markers = [m for m in a.markers.split(',') if m]
    names = [f'{a.name}-{m}.png' for m in markers]
    dev = fb('devices', timeout=10)
    if 'xnuloader' not in dev:
        sys.exit('vshot: xnuloader not on USB:\n' + dev)
    out = fb('stage', a.payload, timeout=120)
    if 'OKAY' not in out:
        sys.exit('vshot: stage failed:\n' + out)
    out = fb('oem', 'run', timeout=20)
    if 'OKAY' not in out:
        sys.exit('vshot: oem run failed:\n' + out)
    t0 = time.time()
    w, h = geometry()
    done = set()
    print(f'vshot: running at {time.strftime("%H:%M:%S")} screen {w}x{h}', flush=True)
    while time.time() - t0 < a.timeout and len(done) < len(markers):
        time.sleep(a.poll)
        alive, res = running()
        if not alive:
            print('vshot: returned by itself: ' + res.strip().splitlines()[-1] if res.strip() else 'returned', flush=True)
            break
        lp = os.path.join(OUT, a.name + '.live')
        data = save_log(lp)
        txt = data.decode('utf-8', 'replace')
        for m in markers:
            if m in done or m not in txt:
                continue
            done.add(m)
            time.sleep(1.0)
            fb('oem', 'screenshot', timeout=20)
            shot = os.path.join(OUT, a.name + '-' + m + '.raw')
            fb('get_staged', shot, timeout=60)
            raw = open(shot, 'rb').read()
            for cw, ch in ((1320, 2868), (1440, 3200)):
                if len(raw) % ch == 0 and len(raw) // ch >= cw * 4 and len(raw) // ch - cw * 4 < 128:
                    w, h, stride = cw, ch, len(raw) // ch
                    break
            else:
                stride = w * 4
            save_png(raw, os.path.join(OUT, a.name + '-' + m + '.png'), w, h, stride)
            os.remove(shot)
            print(f'vshot: {m} at t={time.time() - t0:.0f}s -> {a.name}-{m}.png ({w}x{h} stride {stride})', flush=True)
    fb('oem', 'stop', timeout=20)
    for _ in range(30):
        alive, _ = running()
        if not alive:
            break
        time.sleep(1)
    final = os.path.join(OUT, a.name + '.raw')
    save_log(final)
    print(f'vshot: done markers={sorted(done)} log={os.path.getsize(final) if os.path.exists(final) else 0}', flush=True)
    try:
        os.remove(os.path.join(OUT, a.name + '.live'))
    except OSError:
        pass


if __name__ == '__main__':
    main()
