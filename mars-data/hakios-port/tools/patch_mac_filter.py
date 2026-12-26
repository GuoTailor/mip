p = "/Users/mac/hakios-port/xnu-12377-hakios-deps/build/ath11k/src/ath11k/mac.c"
s = open(p).read()
a = s.index("/* AWDL monitor mode: a temporary monitor vdev is prepared")
b = s.index("\nstatic void ath11k_mac_op_tx(", a)
new = r"""/* AWDL monitor mode: WCN6855 scan-promiscuous ROC delivers foreign-BSSID
 * management frames through the RXDMA rings. Reconfigure only the station's
 * buffer and status ring subscriptions; never create a monitor VIF or change
 * the station vdev, so ordinary Wi-Fi keeps receiving between dwells. */
int lx_ath11k_awdl_monitor_prepare(struct ieee80211_hw *hw, struct cfg80211_chan_def *home)
{
	return 0;
}

int lx_ath11k_awdl_monitor_up(struct ieee80211_hw *hw)
{
	return 0;
}

extern void lx_ath11k_awdl_monitor_drain(struct ath11k *ar);

int lx_ath11k_awdl_monitor_filter(struct ieee80211_hw *hw, bool enable)
{
	struct ath11k *ar = hw->priv;
	static unsigned calls;
	int ret;

	mutex_lock(&ar->conf_mutex);
	if (enable) {
		set_bit(ATH11K_FLAG_MONITOR_STARTED, &ar->monitor_flags);
		ret = ath11k_dp_tx_htt_monitor_mode_ring_config(ar, false);
		if (ret)
			clear_bit(ATH11K_FLAG_MONITOR_STARTED, &ar->monitor_flags);
	} else {
		ret = ath11k_dp_tx_htt_monitor_mode_ring_config(ar, true);
		lx_ath11k_awdl_monitor_drain(ar);
		clear_bit(ATH11K_FLAG_MONITOR_STARTED, &ar->monitor_flags);
	}
	if (ret)
		ath11k_warn(ar->ab, "awdl monitor filter %s failed: %d\n", enable ? "on" : "off", ret);
	else if (__atomic_fetch_add(&calls, 1, __ATOMIC_RELAXED) < 6)
		ath11k_warn(ar->ab, "awdl monitor filter %s ok\n", enable ? "on" : "off");
	mutex_unlock(&ar->conf_mutex);
	return ret;
}

int lx_ath11k_awdl_monitor_delete(struct ieee80211_hw *hw)
{
	struct ath11k *ar = hw->priv;
	int ret = 0;

	mutex_lock(&ar->conf_mutex);
	if (test_bit(ATH11K_FLAG_MONITOR_STARTED, &ar->monitor_flags)) {
		ret = ath11k_dp_tx_htt_monitor_mode_ring_config(ar, true);
		lx_ath11k_awdl_monitor_drain(ar);
		clear_bit(ATH11K_FLAG_MONITOR_STARTED, &ar->monitor_flags);
	}
	mutex_unlock(&ar->conf_mutex);
	return ret;
}
"""
open(p, "w").write(s[:a] + new + s[b:])
print("mac ok")
