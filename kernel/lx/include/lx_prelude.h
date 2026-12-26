/*
 * Included before every file of the driver. FreeBSD's 802.11 headers define the access categories
 * (WME_AC_BE ...) as macros and ath11k's core.h declares them as an enumeration with the same values:
 * the headers are read first, here, and the macros dropped, so the driver's own declaration stands.
 */
#include <net/mac80211.h>
#undef WME_AC_BE
#undef WME_AC_BK
#undef WME_AC_VI
#undef WME_AC_VO
#undef WME_NUM_AC
#include <lx_more.h>
/*
 * No module loader: a module_init() (and postcore_initcall()/module_exit()) makes a plain global
 * entry point lx_initcall_NAME() / lx_exitcall_NAME() that kernel/lx calls itself.
 */
#include <linux/module.h>
#undef module_init
#undef module_exit
#undef postcore_initcall
#define module_init(fn)		int lx_initcall_##fn(void) { return (fn)(); }
#define postcore_initcall(fn)	int lx_initcall_##fn(void) { return (fn)(); }
#define module_exit(fn)		void lx_exitcall_##fn(void) { (fn)(); }
