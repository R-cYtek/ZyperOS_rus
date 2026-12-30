/* SPDX-License-Identifier: GPL-3.0-only */
/* Run the driver's regulator helpers, role setter, host start and resume from
 * patch 045. Force each interleaving with a handoff, not a clock. */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static atomic_int bad;
#define CHECK(c, ...) do { if (!(c)) { bad = 1; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef unsigned u32;
enum usb_role { USB_ROLE_NONE, USB_ROLE_DEVICE, USB_ROLE_HOST };
enum { USB_DR_MODE_OTG, USB_DR_MODE_PERIPHERAL, USB_DR_MODE_HOST };
enum { DWC2_POWER_DOWN_PARAM_NONE, DWC2_POWER_DOWN_PARAM_PARTIAL, DWC2_POWER_DOWN_PARAM_HIBERNATION };
enum { DWC2_L0, DWC2_L2 };
struct mutex { pthread_mutex_t m; };
struct regulator { int on, ons, offs, fail; };
struct usb_role_switch { struct dwc2_hsotg *data; };
struct dwc2_hsotg {
	struct regulator *vbus_supply;
	bool vbus_supply_enabled;
	struct mutex vbus_supply_lock;
	struct usb_role_switch *role_sw;
	atomic_uint gotgctl, gusbcfg, host;
	int lock, dr_mode, role_sw_default_mode, lx_state, bus_suspended;
	int ll_hw_enabled, hcd_enabled, test_mode, clk, uphy;
	struct { int power_down, no_clock_gating; } params;
	struct { struct { int port_suspend_change, port_connect_status_change; } b; } flags;
	int pending, reinits, unconfigured;
};
struct usb_bus { int root_hub; };
struct usb_hcd { struct dwc2_hsotg *data; struct usb_bus bus; int state; };
#define hcd_to_bus(hcd) (&(hcd)->bus)
#define HC_STATE_RUNNING 1
#define usb_hcd_resume_root_hub(hcd) ((void)0)
#define usb_hcd_poll_rh_status(hcd) ((void)0)
#define HPRT0_PWR (1u << 12)
#define GOTGCTL 0
#define GOTGCTL_CONID_B (1u << 16)
#define GUSBCFG 1
#define GUSBCFG_FORCEDEVMODE (1u << 30)
#define GUSBCFG_FORCEHOSTMODE (1u << 29)
#define HPRT0_CONNSTS 1u
#define IS_ENABLED(x) 1
#define IS_ERR_OR_NULL(x) (!(x))
#define dev_dbg(...) ((void)0)
#define dev_err(...) ((void)0)
#define set_bit(...) ((void)0)
#define usb_role_switch_get_drvdata(sw) ((sw)->data)
#define dwc2_hcd_to_hsotg(hcd) ((hcd)->data)
#define dwc2_is_device_mode(h) (!(h)->host)
#define dwc2_is_host_mode(h) ((h)->host)
#define dwc2_is_device_enabled(h) 0
static int session_result;
#define dwc2_ovr_avalid(h, valid) session_status()
#define dwc2_ovr_bvalid(h, valid) session_status()
static int session_status(void) { return session_result; }
#define dwc2_gadget_exit_clock_gating(...) ((void)0)
#define dwc2_hsotg_core_connect(...) ((void)0)
#define dwc2_hsotg_core_disconnect(...) ((void)0)
#define clk_prepare_enable(clk) 0
#define clk_disable_unprepare(clk) ((void)0)
#define dwc2_read_hprt0(h) HPRT0_PWR
#define dwc2_exit_partial_power_down(...) 0
#define dwc2_exit_hibernation(...) 0
#define dwc2_enable_global_interrupts(h) ((void)0)
#define usb_phy_set_suspend(...) ((void)0)
#define dwc2_writel(h, val, reg) CHECK((h)->host, "host register written in device mode")
#define usleep_range(...) CHECK(!spinning, "sleep under spinlock")
#define spin_lock_irqsave(lock, flags) do { (flags) = spinning; CHECK(!spinning, "nested spinlock"); spinning = 1; } while (0)
#define spin_unlock_irqrestore(lock, flags) do { CHECK(spinning, "unlocked twice"); spinning = (flags); } while (0)
#define lockdep_assert_held(m) CHECK(locked, "mutex missing")
static atomic_int role_waits, role_done;
static _Thread_local int is_role, spinning, locked;
static void (*in_enable)(struct dwc2_hsotg *);
static struct dwc2_hsotg *in_enable_of;

__attribute__((unused)) static unsigned dwc2_readl(struct dwc2_hsotg *h, int reg)
{
	return reg == GUSBCFG ? h->gusbcfg : h->gotgctl;
}

__attribute__((unused)) static void mutex_lock(struct mutex *m)
{
	CHECK(!spinning, "mutex under spinlock");
	if (locked) abort();
	if (is_role) role_waits = 1;
	pthread_mutex_lock(&m->m);
	locked = 1;
}

__attribute__((unused)) static void mutex_unlock(struct mutex *m)
{
	CHECK(locked && !spinning, "bad mutex release");
	locked = 0;
	pthread_mutex_unlock(&m->m);
}

static int regulator_enable(struct regulator *r)
{
	CHECK(!spinning, "regulator enable under spinlock");
	if (r->fail) return -5;
	r->on++;
	r->ons++;
	if (in_enable) in_enable(in_enable_of);
	return 0;
}

static int regulator_disable(struct regulator *r)
{
	CHECK(!spinning, "regulator disable under spinlock");
	if (r->fail) return -5;
	r->on--;
	r->offs++;
	return 0;
}

static void dwc2_hcd_unconfigure_children(struct dwc2_hsotg *h)
{
	CHECK(!locked && !spinning, "unconfigure with a controller lock");
	h->unconfigured++;
}

static void dwc2_force_mode(struct dwc2_hsotg *h, bool host)
{
	CHECK(!spinning, "wait for mode under spinlock");
	h->gusbcfg = host ? GUSBCFG_FORCEHOSTMODE : GUSBCFG_FORCEDEVMODE;
	h->gotgctl = host ? 0 : GOTGCTL_CONID_B;
	h->host = host;
	h->pending = 1;
}

/* Both initializations clear GINTSTS, including an IRQ not yet handled. */
static int dwc2_core_init(struct dwc2_hsotg *h, bool initial)
{
	CHECK(!initial && !spinning, "core reset under spinlock");
	h->pending = 0;
	return 0;
}

static void dwc2_hcd_reinit(struct dwc2_hsotg *h)
{
	CHECK(spinning, "host reinit without spinlock");
	h->reinits++;
	h->pending = 0;
}

static void dwc2_host_exit_clock_gating(struct dwc2_hsotg *h, int remote);
#include "driver.h"

static pthread_t role;
static void *role_run(void *arg)
{
	struct dwc2_hsotg *h = arg;

	is_role = 1;
	CHECK(!dwc2_drd_role_sw_set(h->role_sw, USB_ROLE_DEVICE), "device role failed");
	role_done = 1;
	return NULL;
}

/* Stop at the first mutex the setter needs, or let it finish if it takes
 * none. No interrupt runs until the resume completes. */
static void dwc2_host_exit_clock_gating(struct dwc2_hsotg *h, int remote)
{
	CHECK(!spinning && !remote, "clock gating under spinlock");
	h->lx_state = DWC2_L0;
	if (pthread_create(&role, NULL, role_run, h)) abort();
	while (!role_done && !role_waits) sched_yield();
}

/* Deliver the connector work while a stale host call is enabling VBUS. */
static void to_device(struct dwc2_hsotg *h)
{
	h->gotgctl = GOTGCTL_CONID_B;
	h->gusbcfg = GUSBCFG_FORCEDEVMODE;
	h->host = 0;
	dwc2_vbus_supply_exit(h);
}

static void *worker(void *arg)
{
	is_role = 1;
	to_device(arg);
	role_done = 1;
	return NULL;
}

static void role_meets_enable(struct dwc2_hsotg *h)
{
	in_enable = NULL;
	if (pthread_create(&role, NULL, worker, h)) abort();
	while (!role_done && !role_waits) sched_yield();
}

static void to_host(struct dwc2_hsotg *h)
{
	h->gotgctl = 0;
	h->gusbcfg = GUSBCFG_FORCEHOSTMODE;
	h->host = 1;
	dwc2_vbus_supply_init(h);
}

int main(void)
{
	struct regulator r = { 0 };
	struct usb_role_switch sw;
	struct dwc2_hsotg h = { .vbus_supply = &r, .role_sw = &sw, .ll_hw_enabled = 1, .hcd_enabled = 1 };
	struct usb_hcd hcd = { .data = &h };

	sw.data = &h;
	pthread_mutex_init(&h.vbus_supply_lock.m, NULL);
	to_host(&h);
	CHECK(r.on == 1, "a host's hub that wakes has no 5 V");
	dwc2_vbus_supply_init(&h);
	CHECK(r.ons == 1, "the 5 V turned on twice");
	to_device(&h);
	CHECK(r.on == 0, "a device with 5 V on");
	/* A host call checked the mode before to_device and continues now. */
	dwc2_vbus_supply_init(&h);
	CHECK(r.on == 0, "the hub's resume left a device's 5 V on");
	to_host(&h);
	CHECK(r.on == 1, "a host after that without 5 V");

	dwc2_vbus_supply_exit(&h);
	in_enable = role_meets_enable;
	in_enable_of = &h;
	dwc2_vbus_supply_init(&h);
	pthread_join(role, NULL);
	CHECK(r.on == 0, "the 5 V on their way on stayed on in a device");
	to_host(&h);
	CHECK(r.on == 1, "a host after that without 5 V, too");

	/* Suspend skips power saving on an empty port. Force the switch
	 * between the initial mode read and the two interrupt clears. */
	role_done = role_waits = 0;
	h.lx_state = DWC2_L2;
	CHECK(!_dwc2_hcd_resume(&hcd), "hub resume failed");
	pthread_join(role, NULL);
	CHECK(h.reinits == 1 && h.pending, "resume lost the role interrupt");
	CHECK(h.unconfigured == 1 && !h.host && !r.on, "device still powered before interrupt delivery");
	dwc2_vbus_supply_exit(&h);
	CHECK(!r.on, "power disabled twice");
	CHECK(!_dwc2_hcd_resume(&hcd) && h.reinits == 1 && !locked && !spinning, "device resume touched host state");

	CHECK(!_dwc2_hcd_start(&hcd) && !locked && !spinning && h.reinits == 1, "late host start in device mode");
	/* Software may force either role independently of the initial ID. */
	h.gotgctl = 0;
	dwc2_vbus_supply_init(&h);
	CHECK(!r.on, "stale A ID powered a forced device");
	dwc2_vbus_supply_exit(&h);
	h.gusbcfg = GUSBCFG_FORCEHOSTMODE;
	h.gotgctl = GOTGCTL_CONID_B;
	dwc2_vbus_supply_init(&h);
	CHECK(!r.on, "powered before host mode");
	dwc2_vbus_supply_exit(&h);
	h.host = 1;
	CHECK(!_dwc2_hcd_start(&hcd) && !locked && !spinning, "forced host start failed");
	CHECK(r.on, "stale B ID blocked a forced host");
	to_host(&h);

	r.fail = 1;
	CHECK(dwc2_drd_role_sw_set(&sw, USB_ROLE_DEVICE) == -5 && h.host && r.on &&
	      h.vbus_supply_enabled && !locked && !spinning, "failed disable did not stop the role switch");
	r.fail = 0;
	dwc2_vbus_supply_exit(&h);
	h.host = 1;
	h.gotgctl = 0;
	h.gusbcfg = GUSBCFG_FORCEHOSTMODE;
	r.fail = 1;
	CHECK(_dwc2_hcd_start(&hcd) == -5 && !h.vbus_supply_enabled && !locked && !spinning,
	      "a regulator's no is lost");
	r.fail = 0;
	CHECK(!dwc2_vbus_supply_init(&h) && r.on == 1, "no 5 V after a regulator's no");

	/* NONE resolves to host on the R36S, and drops the session on
	 * the Pixel 2 and G350 which have no default host role. */
	h.role_sw_default_mode = USB_DR_MODE_HOST;
	CHECK(!dwc2_drd_role_sw_set(&sw, USB_ROLE_NONE) && h.host && r.on, "NONE lost default host power");
	h.role_sw_default_mode = USB_DR_MODE_OTG;
	CHECK(!dwc2_drd_role_sw_set(&sw, USB_ROLE_NONE) && !h.host && !r.on, "NONE retained host power");
	dwc2_vbus_supply_exit(&h);
	session_result = -EALREADY;
	CHECK(!dwc2_drd_role_sw_set(&sw, USB_ROLE_HOST) && h.host, "valid session hid a mode change");
	session_result = 0;

	h.role_sw = NULL;
	to_device(&h);
	dwc2_vbus_supply_init(&h);
	CHECK(r.on == 1, "a host for good without 5 V");
	dwc2_vbus_supply_exit(&h);
	h.vbus_supply = NULL;
	CHECK(!dwc2_vbus_supply_init(&h) && !dwc2_vbus_supply_exit(&h), "no supply is a fault");
	pthread_mutex_destroy(&h.vbus_supply_lock.m);
	return bad;
}
