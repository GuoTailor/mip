import os, shutil, subprocess, sys

src = os.path.expanduser("~/hakios-port/xnu-12377-hakios-deps/build/ath11k/src/ath11k")
tar = os.path.expanduser("~/hakios-port/xnu-12377-hakios-deps/build/ath11k/linux-7.0.14.tar.xz")
work = "/tmp/awdl_patch"
if os.path.exists(work):
    shutil.rmtree(work)
os.makedirs(work + "/a")
os.makedirs(work + "/b")
for f in ("mac.c", "wmi.c"):
    raw = subprocess.check_output(["tar", "xJf", tar, "-O",
        "linux-7.0.14/drivers/net/wireless/ath/ath11k/" + f])
    open(work + "/a/" + f, "wb").write(raw)
    open(work + "/b/" + f, "wb").write(raw)

# ---- wmi.c ----
p = work + "/b/wmi.c"
d = open(p).read()
old = """\t[WMI_TAG_MGMT_TX_COMPL_EVENT]
\t\t= { .min_len = sizeof(struct wmi_mgmt_tx_compl_event) },
\t[WMI_TAG_SCAN_EVENT]"""
new = """\t[WMI_TAG_MGMT_TX_COMPL_EVENT]
\t\t= { .min_len = sizeof(struct wmi_mgmt_tx_compl_event) },
\t[WMI_TAG_OFFCHAN_DATA_TX_COMPL_EVENT]
\t\t= { .min_len = 3 * sizeof(u32) },
\t[WMI_TAG_SCAN_EVENT]"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """\tstruct wmi_mgmt_send_params *params;
\tstruct wmi_tlv *frame_tlv;
\tstruct sk_buff *skb;
\tu32 buf_len;
\tint ret, len;

\tbuf_len = frame->len < WMI_MGMT_SEND_DOWNLD_LEN ?"""
new = """\tstruct wmi_mgmt_send_params *params;
\tstruct wmi_tlv *frame_tlv;
\tstruct sk_buff *skb;
\tstruct ieee80211_hdr *hdr = (struct ieee80211_hdr *)frame->data;
\tstruct ieee80211_vif *vif = ATH11K_SKB_CB(frame)->vif;
\tbool unicast_data = vif && vif->type == NL80211_IFTYPE_P2P_DEVICE &&
\t\t\t    ieee80211_is_data(hdr->frame_control) &&
\t\t\t    !is_multicast_ether_addr(hdr->addr1);
\tu32 buf_len, cmd_id;
\tint ret, len;

\tif (unicast_data &&
\t    !test_bit(WMI_TLV_SERVICE_OFFCHAN_TX_WMI, ar->ab->wmi_ab.svc_map) &&
\t    !test_bit(WMI_TLV_SERVICE_OFFCHAN_DATA_TID_SUPPORT, ar->ab->wmi_ab.svc_map)) {
\t\tath11k_dbg(ar->ab, ATH11K_DBG_WMI, "offchannel data tx is not supported\\n");
\t\treturn -EOPNOTSUPP;
\t}

\tbuf_len = frame->len < WMI_MGMT_SEND_DOWNLD_LEN ?"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """\tcmd->tlv_header = FIELD_PREP(WMI_TLV_TAG, WMI_TAG_MGMT_TX_SEND_CMD) |
\t\t\t  FIELD_PREP(WMI_TLV_LEN, sizeof(*cmd) - TLV_HDR_SIZE);"""
new = """\tcmd->tlv_header = FIELD_PREP(WMI_TLV_TAG, unicast_data ?
\t\t\t\t     WMI_TAG_OFFCHAN_DATA_TX_SEND_CMD :
\t\t\t\t     WMI_TAG_MGMT_TX_SEND_CMD) |
\t\t\t  FIELD_PREP(WMI_TLV_LEN, sizeof(*cmd) - TLV_HDR_SIZE);"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """\tret = ath11k_wmi_cmd_send(wmi, skb, WMI_MGMT_TX_SEND_CMDID);
\tif (ret) {
\t\tath11k_warn(ar->ab,
\t\t\t    "failed to submit WMI_MGMT_TX_SEND_CMDID cmd\\n");"""
new = """\tcmd_id = unicast_data ? WMI_OFFCHAN_DATA_TX_SEND_CMDID : WMI_MGMT_TX_SEND_CMDID;
\tret = ath11k_wmi_cmd_send(wmi, skb, cmd_id);
\tif (ret) {
\t\tath11k_warn(ar->ab,
\t\t\t    "failed to submit WMI_MGMT_TX_SEND_CMDID cmd\\n");"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """exit:
\trcu_read_unlock();
}

static struct ath11k *ath11k_get_ar_on_scan_state(struct ath11k_base *ab,"""
new = """exit:
\trcu_read_unlock();
}

/* Off-channel unicast data shares the management TX descriptor pool but
 * completes on its own WMI event (desc_id, status, pdev_id; no ACK RSSI). */
static void ath11k_offchan_data_tx_compl_event(struct ath11k_base *ab,
\t\t\t\t\t       struct sk_buff *skb)
{
\tconst void **tb = ath11k_wmi_tlv_parse_alloc(ab, skb, GFP_ATOMIC);
\tconst __le32 *event;
\tstruct wmi_mgmt_tx_compl_event comp = {};

\tif (IS_ERR(tb))
\t\treturn;
\tevent = tb[WMI_TAG_OFFCHAN_DATA_TX_COMPL_EVENT];
\tif (event) {
\t\tstruct ath11k *ar;

\t\tcomp.desc_id = le32_to_cpu(event[0]);
\t\tcomp.status = le32_to_cpu(event[1]);
\t\tcomp.pdev_id = le32_to_cpu(event[2]);
\t\trcu_read_lock();
\t\tar = ath11k_mac_get_ar_by_pdev_id(ab, comp.pdev_id);
\t\tif (ar)
\t\t\twmi_process_mgmt_tx_comp(ar, &comp);
\t\trcu_read_unlock();
\t}
\tkfree(tb);
}

static struct ath11k *ath11k_get_ar_on_scan_state(struct ath11k_base *ab,"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """\tcase WMI_MGMT_TX_COMPLETION_EVENTID:
\t\tath11k_mgmt_tx_compl_event(ab, skb);
\t\tbreak;
\tcase WMI_SCAN_EVENTID:"""
new = """\tcase WMI_MGMT_TX_COMPLETION_EVENTID:
\t\tath11k_mgmt_tx_compl_event(ab, skb);
\t\tbreak;
\tcase WMI_OFFCHAN_DATA_TX_COMPLETION_EVENTID:
\t\tath11k_offchan_data_tx_compl_event(ab, skb);
\t\tbreak;
\tcase WMI_SCAN_EVENTID:"""
assert d.count(old) == 1
d = d.replace(old, new)

open(p, "w").write(d)

# ---- mac.c ----
p = work + "/b/mac.c"
d = open(p).read()
old = """\tif (skb_queue_len_lockless(q) >= ATH11K_TX_MGMT_NUM_PENDING_MAX) {
\t\tath11k_warn(ar->ab, "mgmt tx queue is full\\n");
\t\treturn -ENOSPC;
\t}

\tskb_queue_tail(q, skb);"""
new = """\tif (skb_queue_len_lockless(q) >= ATH11K_TX_MGMT_NUM_PENDING_MAX) {
\t\tath11k_warn(ar->ab, "mgmt tx queue is full\\n");
\t\treturn -ENOSPC;
\t}

\tskb_queue_tail(q, skb);"""
assert d.count(old) == 1

old = """static void ath11k_mac_op_tx(struct ieee80211_hw *hw,
\t\t\t     struct ieee80211_tx_control *control,
\t\t\t     struct sk_buff *skb)
{"""
new = """/* Run the queued management/off-channel frames now, so their WMI command is
 * submitted while the AWDL remain-on-channel dwell is still on the channel. */
void lx_ath11k_awdl_tx_flush(struct ieee80211_hw *hw)
{
\tstruct ath11k *ar = hw->priv;

\tflush_work(&ar->wmi_mgmt_tx_work);
}

int lx_ath11k_awdl_pending_tx(struct ieee80211_hw *hw)
{
\tstruct ath11k *ar = hw->priv;

\treturn atomic_read(&ar->num_pending_mgmt_tx);
}

static void ath11k_mac_op_tx(struct ieee80211_hw *hw,
\t\t\t     struct ieee80211_tx_control *control,
\t\t\t     struct sk_buff *skb)
{"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """\tif (info_flags & IEEE80211_TX_CTL_HW_80211_ENCAP) {
\t\tskb_cb->flags |= ATH11K_SKB_HW_80211_ENCAP;
\t} else if (ieee80211_is_mgmt(hdr->frame_control)) {"""
new = """\tif (info_flags & IEEE80211_TX_CTL_HW_80211_ENCAP) {
\t\tskb_cb->flags |= ATH11K_SKB_HW_80211_ENCAP;
\t} else if (ieee80211_is_mgmt(hdr->frame_control) ||
\t\t   (vif && vif->type == NL80211_IFTYPE_P2P_DEVICE &&
\t\t    (info_flags & IEEE80211_TX_CTL_TX_OFFCHAN))) {"""
assert d.count(old) == 1
d = d.replace(old, new)

old = """\targ->dwell_time_active = scan_time_msec;
\targ->dwell_time_passive = scan_time_msec;
\targ->max_scan_time = scan_time_msec;
\targ->scan_f_passive = 1;
\targ->burst_duration = duration;"""
new = """\targ->dwell_time_active = scan_time_msec;
\targ->dwell_time_passive = scan_time_msec;
\targ->max_scan_time = scan_time_msec;
\targ->scan_f_passive = 1;
\t/* AWDL sync actions carry a BSSID different from the associated AP, and
\t * AWDL data frames are sent off-channel without a firmware peer. */
\tif (vif->type == NL80211_IFTYPE_P2P_DEVICE) {
\t\targ->scan_f_promisc_mode = 1;
\t\targ->scan_f_offchan_mgmt_tx = type == IEEE80211_ROC_TYPE_MGMT_TX;
\t\targ->scan_f_offchan_data_tx = arg->scan_f_offchan_mgmt_tx;
\t\t/* Bound the firmware dwell even if the host cancels late. */
\t\targ->dwell_time_active = duration;
\t\targ->dwell_time_active_2g = duration;
\t\targ->dwell_time_passive = duration;
\t}
\targ->burst_duration = duration;"""
assert d.count(old) == 1
d = d.replace(old, new)

open(p, "w").write(d)

# ---- diff ----
out = """wifi: ath11k: off-channel P2P/AWDL support for WCN6855

Add the driver pieces AWDL needs on the WCN6855 (SM8350 / mars):

  - P2P_DEVICE remain-on-channel passes scan_f_promisc_mode and the
    off-channel mgmt/data TX scan flags, and bounds the dwell to the
    requested duration;
  - mac80211 TX of a P2P_DEVICE off-channel frame (AWDL PSF/MIF and the
    802.11 data frames carrying awdl0's IPv6 traffic) goes through the
    WMI management TX path;
  - unicast off-channel data uses WMI_OFFCHAN_DATA_TX_SEND_CMDID and
    completes on WMI_OFFCHAN_DATA_TX_COMPLETION_EVENTID;
  - lx_ath11k_awdl_tx_flush()/lx_ath11k_awdl_pending_tx() let the dwell
    loop submit queued frames while still on the channel.

"""
for f in ("mac.c", "wmi.c"):
    r = subprocess.run(["diff", "-u", "--label", "a/" + f, "--label", "b/" + f,
                        work + "/a/" + f, work + "/b/" + f], capture_output=True, text=True)
    assert r.returncode == 1, (f, r.returncode, r.stderr)
    out += r.stdout
open("/tmp/awdl_patch/awdl-p2p.patch", "w").write(out)
print(len(out))
