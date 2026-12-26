#!/usr/bin/env python3
"""dumpmark.py: read the debug marker blocks and probe blobs from logdump (LUN0 sda) via adb."""
import base64, struct, subprocess, sys

ADB = ['adb', '-s', 'fe59b3e9']


def rd(skip, count):
    out = subprocess.run(ADB + ['exec-out', 'su -c "dd if=/dev/block/sda bs=4096 skip=%d count=%d 2>/dev/null | base64"' % (skip, count)],
                         capture_output=True, timeout=60).stdout
    return base64.b64decode(b''.join(out.split()))


GIC = ['mpdir', 'daif', 'pmr', 'bpr1', 'igrpen1', 'ctlr', 'sre', 'ap1r0', 'cntv_ctl', 'cntv_cval', 'cntvct',
       'cntkctl', 'cntfrq', 'gicr_addr', 'waker', 'igroupr0', 'isenabler0', 'icenabler0', 'ispender0', 'icactiver0',
       'iprio27', 'icfgr1', 'gicd_ctlr', 'gicd_typer', 'spi_isen', 'spi_ispend', 'spi_iact', 'spi_prio', 'spi_cfg',
       'spi_route']
DWC = [0xc110, 0xc118, 0xc11c, 0xc120, 0xc124, 0xc12c, 0xc2c0, 0xc200, 0xc400, 0xc404, 0xc408, 0xc40c, 0xc410,
       0xc418, 0xc41c, 0xc700, 0xc704, 0xc708, 0xc70c, 0xc710, 0xc714, 0xc718, 0xc71c, 0xc720, 0xc724, 0xc800,
       0xc804, 0xc808, 0xc80c, 0xc810, 0xc814, 0xc818, 0xc81c, 0xc820, 0xc880, 0xc884, 0xc888, 0xc88c, 0xc890,
       0xc894]

marks = rd(97303, 60)
print('MARKS:')
for i in range(0, len(marks), 4096):
    t = marks[i:i + 4096].split(b'\0')[0]
    if t:
        print(' %2d %s' % (i // 4096, t.decode('latin1')))
blobs = rd(97803, 6)
for off in range(0, len(blobs), 4096):
    b = blobs[off:off + 4096]
    if b[:7] == b'GICREGS':
        v = struct.unpack_from('<30Q', b, 8)
        print('GICREGS:')
        for n, x in zip(GIC, v):
            print(' %-12s %#x' % (n, x))
    elif b[:7] == b'DWC3REG':
        v = struct.unpack_from('<40I', b, 16)
        print('DWC3REG base %#x' % struct.unpack_from('<Q', b, 8)[0])
        for o, x in zip(DWC, v):
            print(' %#06x %#010x' % (o, x))
