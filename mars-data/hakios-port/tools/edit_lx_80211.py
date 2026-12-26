import sys

path = "/mnt/e/hackios/hakios-xnu-kernel/kernel/lx/src/lx_80211.c"
data = open(path, "rb").read()
lines = data.split(b"\n")

# sanity: locate markers
def find_line(prefix, start=0):
    for i in range(start, len(lines)):
        if lines[i].startswith(prefix):
            return i
    raise SystemExit("not found: " + repr(prefix))

start = find_line(b"#include <linux/kernel.h>")
end = find_line(b"\treturn (__containerof(hw, struct lx_radio, hw));", start) + 1
assert lines[end] == b"}", lines[end]
end += 1
block = """#include <linux/kernel.h>
#include <linux/etherdevice.h>
#include <linux/skbuff.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <net/cfg80211.h>
#include <net/mac80211.h>

#include <lx_os.h>
#include "lx.h"
#include "lx_wpa.h"
#include "lx_80211.h"

/* the noise floor ath11k measures every signal against (ATH11K_DEFAULT_NOISE_FLOOR): it reports a signal as an SNR above it */
#define LX_NOISE_FLOOR  (-95)

int linuxkpi_debug_80211;\t\t\t/* (which of the headers' own remarks are printed: none) */

struct lx_radio *the_radio;
const uint8_t no_network[ETH_ALEN];\t/* the address of the network an interface has joined, while it has joined none */

struct lx_radio *
lx_radio_of(struct ieee80211_hw *hw)
{
\treturn (__containerof(hw, struct lx_radio, hw));
}""".split("\n")
lines[start:end] = [l.encode() for l in block]
data = b"\n".join(lines)

# rename callers (word boundary: the exported name does not match because '_' is a word char)
import re
data = re.sub(rb"\bradio_of\(", b"lx_radio_of(", data)
# fix our own definition if the regex hit it? lx_radio_of already has lx_ before radio_of, no match.
data = re.sub(rb"\bframe_new\(", b"lx_frame_new(", data)
data = data.replace(b"static struct sk_buff *\nlx_frame_new(", b"struct sk_buff *\nlx_frame_new(")

# RX paths and heard() signal guard
old = b"""\tif (radio->sta != NULL && memcmp(radio->target.address, frame + 16, ETH_ALEN) == 0) {\n\t\tradio->signal = (int8_t)signal;\n\t}"""
new = b"""\tif (!radio->awdl_offchannel && radio->sta != NULL && memcmp(radio->target.address, frame + 16, ETH_ALEN) == 0) {\n\t\tradio->signal = (int8_t)signal;\n\t}"""
assert data.count(old) == 1, data.count(old)
data = data.replace(old, new)

old = b"""\t} else if (skb->len >= 36 && (skb->data[0] == 0x80 || skb->data[0] == 0x50)) {\t/* a beacon, an answer to a probe */\n\t\theard(radio, skb->data, skb->len, status->freq, status->signal);\n\t} else if (skb->len >= 24 && (skb->data[0] & 0x0c) == 0x00) {\n\t\tradio->others++;\n\t\tif (station_use(radio)) {"""
new = b"""\t} else if (skb->len >= 36 && (skb->data[0] == 0x80 || skb->data[0] == 0x50)) {\t/* a beacon, an answer to a probe */\n\t\tif (skb->data[0] == 0x80 && status->freq && !(status->flag & RX_FLAG_FAILED_FCS_CRC)) {\n\t\t\tlx_awdl_receive(hw, skb->data, skb->len, status->freq, status->signal, false);\n\t\t}\n\t\theard(radio, skb->data, skb->len, status->freq, status->signal);\n\t} else if (skb->len >= 24 && (skb->data[0] & 0x0c) == 0x00) {\n\t\tradio->others++;\n\t\tif ((skb->data[0] == 0xd0 || skb->data[0] == 0xe0) &&\n\t\t    !(status->flag & (RX_FLAG_FAILED_FCS_CRC | RX_FLAG_DECRYPTED))) {\n\t\t\tlx_awdl_receive(hw, skb->data, skb->len, status->freq, status->signal, false);\n\t\t}\n\t\tif (station_use(radio)) {"""
assert data.count(old) == 1, data.count(old)
data = data.replace(old, new)

# free the AWDL protocol state with the station
old = b"""\tkfree(radio->sta_memory);\n\tradio->sta_memory = radio->sta = NULL;\n\tradio->reached = IEEE80211_STA_NOTEXIST;\n\tstation_open(radio);"""
new = b"""\tkfree(radio->sta_memory);\n\tradio->sta_memory = radio->sta = NULL;\n\tkfree(radio->awdl_proto);\n\tradio->awdl_proto = NULL;\n\tradio->reached = IEEE80211_STA_NOTEXIST;\n\tstation_open(radio);"""
assert data.count(old) == 1, data.count(old)
data = data.replace(old, new)

# boundary op
old = b"""static struct hakios_sta_ops boundary = {\n\t.power = boundary_power,"""
new = b"""static int\nboundary_awdl_listen(unsigned frequency)\n{\n\treturn (lx_awdl_listen(frequency));\n}\n\nstatic struct hakios_sta_ops boundary = {\n\t.power = boundary_power,"""
assert data.count(old) == 1, data.count(old)
data = data.replace(old, new)
old = b"""\t.quality = boundary_quality,\n};"""
new = b"""\t.quality = boundary_quality,\n\t.awdl_listen = boundary_awdl_listen,\n};"""
assert data.count(old) == 1, data.count(old)
data = data.replace(old, new)

open(path, "wb").write(data)
print("ok")
