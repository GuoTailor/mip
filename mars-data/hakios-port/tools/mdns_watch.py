import socket, struct, select, time, sys

iface = sys.argv[1] if len(sys.argv) > 1 else "awdl0"
duration = float(sys.argv[2]) if len(sys.argv) > 2 else 120.0
ifidx = socket.if_nametoindex(iface)
s = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
try:
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
except Exception:
    pass
s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
s.bind(("::", 5353))
mreq = struct.pack("16sI", socket.inet_pton(socket.AF_INET6, "ff02::fb"), ifidx)
try:
    s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_JOIN_GROUP, mreq)
except Exception as e:
    print("join err", e, flush=True)
try:
    s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_MULTICAST_IF, struct.pack("I", ifidx))
except Exception:
    pass
s.setblocking(False)


def read_name(data, off, depth=0):
    labels = []
    end = off
    jumped = False
    for _ in range(64):
        if off >= len(data):
            return "?", end
        ln = data[off]
        if ln == 0:
            if not jumped:
                end = off + 1
            break
        if (ln & 0xc0) == 0xc0:
            if off + 1 >= len(data):
                return "?", end
            ptr = ((ln & 0x3f) << 8) | data[off + 1]
            if not jumped:
                end = off + 2
                jumped = True
            off = ptr
            continue
        off += 1
        labels.append(data[off:off + ln].decode("utf-8", "replace"))
        off += ln
    return ".".join(labels), end


def parse(d):
    if len(d) < 12:
        return "short"
    ident, flags, qd, an, ns, ar = struct.unpack(">HHHHHH", d[:12])
    out = ["len=%d flags=%04x qd=%d an=%d ns=%d ar=%d" % (len(d), flags, qd, an, ns, ar)]
    off = 12
    for _ in range(qd):
        nm, off = read_name(d, off)
        if off + 4 > len(d):
            break
        qt, qc = struct.unpack(">HH", d[off:off + 4])
        off += 4
        out.append(" Q %s type=%d class=%d" % (nm, qt, qc))
    for sec, cnt in (("AN", an), ("NS", ns), ("AR", ar)):
        for _ in range(cnt):
            nm, off = read_name(d, off)
            if off + 10 > len(d):
                break
            rt, rc, ttl, rdlen = struct.unpack(">HHIH", d[off:off + 10])
            off += 10
            if off + rdlen > len(d):
                break
            rdata = d[off:off + rdlen]
            if rt == 12:
                val, _ = read_name(d, off)
            elif rt == 33 and rdlen >= 6:
                prio, weight, port = struct.unpack(">HHH", rdata[:6])
                tgt, _ = read_name(d, off + 6)
                val = "%d %d %d %s" % (prio, weight, port, tgt)
            elif rt == 16:
                val = repr(rdata[:160])
            elif rt == 28 and rdlen >= 16:
                val = socket.inet_ntop(socket.AF_INET6, rdata[:16])
            elif rt == 1 and rdlen >= 4:
                val = socket.inet_ntop(socket.AF_INET, rdata[:4])
            else:
                val = rdata[:48].hex()
            out.append(" %s %s type=%d class=%d ttl=%d %s" % (sec, nm, rt, rc, ttl, val))
            off += rdlen
    return "\n".join(out)


end = time.time() + duration
print("watching %s ifidx %d for %.0fs" % (iface, ifidx, duration), flush=True)
while time.time() < end:
    r, _, _ = select.select([s], [], [], 0.5)
    if not r:
        continue
    try:
        d, a = s.recvfrom(8192)
    except Exception as e:
        print("recv err", e, flush=True)
        continue
    ts = time.strftime("%H:%M:%S")
    print("%s from %s\n%s" % (ts, a[0], parse(d)), flush=True)
