// SPDX-License-Identifier: GPL-2.0
/*
 * Extracted-code userspace regression tests for:
 *  - drivers/extcon/extcon.c: extcon_get_edev_by_phandle()
 *  - drivers/usb/dwc3/dwc3-msm.c: dwc3_msm_extcon_register() & unregister()
 */
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GFP_KERNEL 0
#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif
#define EXTCON_USB 1
#define EXTCON_USB_HOST 2
#define NOTIFY_DONE 0

#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline void *ERR_PTR(long error) { return (void *)error; }
static inline long PTR_ERR(const void *ptr) { return (long)ptr; }
static inline bool IS_ERR(const void *ptr) { return IS_ERR_VALUE((unsigned long)ptr); }
static inline bool IS_ERR_OR_NULL(const void *ptr) { return !ptr || IS_ERR(ptr); }

#define container_of(ptr, type, member) \
	((type *)((char *)(ptr) - offsetof(type, member)))

struct list_head {
	struct list_head *next, *prev;
};

#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT(name)

static inline void list_add_tail(struct list_head *new_e, struct list_head *head)
{
	struct list_head *prev = head->prev;
	head->prev = new_e;
	new_e->next = head;
	new_e->prev = prev;
	prev->next = new_e;
}

static inline void list_del_init(struct list_head *entry)
{
	entry->next->prev = entry->prev;
	entry->prev->next = entry->next;
	entry->next = entry;
	entry->prev = entry;
}

#define list_for_each_entry(pos, head, member) \
	for (pos = container_of((head)->next, typeof(*pos), member); \
	     &pos->member != (head); \
	     pos = container_of(pos->member.next, typeof(*pos), member))

struct mutex {
	int locked;
};
static inline void mutex_lock(struct mutex *m) { assert(!m->locked); m->locked = 1; }
static inline void mutex_unlock(struct mutex *m) { assert(m->locked); m->locked = 0; }

struct notifier_block;
typedef int (*notifier_fn_t)(struct notifier_block *nb, unsigned long action, void *data);
struct notifier_block {
	notifier_fn_t notifier_call;
	struct notifier_block *next;
	int priority;
};

struct device_node {
	const char *name;
	bool available;
	int extcon_cnt;
	struct device_node *extcon_phandles[8];
};

struct device {
	struct device *parent;
	struct device_node *of_node;
};

struct extcon_dev {
	const char *name;
	struct device dev;
	struct list_head entry;
	bool supports_usb;
	bool supports_host;
	bool usb_state;
	bool host_state;
	struct notifier_block *usb_nh;
	struct notifier_block *host_nh;
	struct notifier_block *host_bnh;
};

struct dwc3_msm;

struct extcon_nb {
	struct extcon_dev *edev;
	struct dwc3_msm *mdwc;
	int idx;
	struct notifier_block vbus_nb;
	struct notifier_block id_nb;
	struct notifier_block blocking_sync_nb;
};

struct dwc3_msm {
	struct device *dev;
	struct extcon_nb *extcon;
	int extcon_cnt;
	int ext_idx;
};

/* Globals for extcon_get_edev_by_phandle */
static LIST_HEAD(extcon_dev_list);
static struct mutex extcon_dev_list_lock = { 0 };

/* Mock tracking */
static int mock_of_refcount;
static int mock_devm_live_allocs;
static bool mock_fail_alloc;
static int mock_vbus_cb_calls;
static int mock_id_cb_calls;
static int mock_block_cb_calls;

static void dev_dbg(struct device *dev, const char *fmt, ...) { (void)dev; (void)fmt; }
static void dev_err(struct device *dev, const char *fmt, ...) { (void)dev; (void)fmt; }

static struct device_node *of_parse_phandle(const struct device_node *np,
					    const char *phandle_name, int index)
{
	(void)phandle_name;
	if (!np || index < 0 || index >= np->extcon_cnt || !np->extcon_phandles[index])
		return NULL;
	mock_of_refcount++;
	return np->extcon_phandles[index];
}

static bool of_device_is_available(const struct device_node *np)
{
	return np && np->available;
}

static void of_node_put(struct device_node *np)
{
	if (np)
		mock_of_refcount--;
}

static int of_count_phandle_with_args(const struct device_node *np,
				      const char *list_name, const char *cells_name)
{
	(void)list_name;
	(void)cells_name;
	if (!np)
		return -EINVAL;
	return np->extcon_cnt;
}

static void *devm_kcalloc(struct device *dev, size_t n, size_t size, int flags)
{
	void *p;

	(void)dev;
	(void)flags;
	if (mock_fail_alloc)
		return NULL;
	p = calloc(n, size);
	if (p)
		mock_devm_live_allocs++;
	return p;
}

static void devm_kfree(struct device *dev, void *p)
{
	(void)dev;
	if (p) {
		mock_devm_live_allocs--;
		free(p);
	}
}

/* Real singly-linked notifier chain helpers with self-loop detection */
static int chain_register(struct notifier_block **head, struct notifier_block *nb)
{
	struct notifier_block **cur = head;
	int steps = 0;
	while (*cur) {
		/* Self-loop / duplicate registration guard (reproduces exact kernel bug!) */
		assert(*cur != nb);
		assert(++steps < 1024);
		cur = &((*cur)->next);
	}
	nb->next = *cur;
	*cur = nb;
	return 0;
}

static int chain_unregister(struct notifier_block **head, struct notifier_block *nb)
{
	struct notifier_block **cur = head;
	int steps = 0;
	while (*cur) {
		assert(++steps < 1024);
		if (*cur == nb) {
			*cur = nb->next;
			nb->next = NULL;
			return 0;
		}
		cur = &((*cur)->next);
	}
	return -ENOENT;
}

static int chain_count(struct notifier_block *head)
{
	int n = 0;
	while (head) {
		assert(++n < 1024);
		head = head->next;
	}
	return n;
}

static void chain_notify(struct notifier_block *head, unsigned long event, void *ptr)
{
	int steps = 0;
	while (head) {
		assert(++steps < 1024);
		assert(head->notifier_call != NULL);
		head->notifier_call(head, event, ptr);
		head = head->next;
	}
}

static int extcon_register_notifier(struct extcon_dev *edev, unsigned int id,
				    struct notifier_block *nb)
{
	if (id == EXTCON_USB) {
		if (!edev->supports_usb)
			return -EINVAL;
		return chain_register(&edev->usb_nh, nb);
	}
	if (id == EXTCON_USB_HOST) {
		if (!edev->supports_host)
			return -EINVAL;
		return chain_register(&edev->host_nh, nb);
	}
	return -EINVAL;
}

static int extcon_unregister_notifier(struct extcon_dev *edev, unsigned int id,
				      struct notifier_block *nb)
{
	if (id == EXTCON_USB) {
		if (!edev->supports_usb)
			return -EINVAL;
		return chain_unregister(&edev->usb_nh, nb);
	}
	if (id == EXTCON_USB_HOST) {
		if (!edev->supports_host)
			return -EINVAL;
		return chain_unregister(&edev->host_nh, nb);
	}
	return -EINVAL;
}

static int extcon_register_blocking_notifier(struct extcon_dev *edev,
					     unsigned int id,
					     struct notifier_block *nb)
{
	if (id == EXTCON_USB_HOST && edev->supports_host)
		return chain_register(&edev->host_bnh, nb);
	return -EINVAL;
}

static int extcon_unregister_blocking_notifier(struct extcon_dev *edev,
					       unsigned int id,
					       struct notifier_block *nb)
{
	if (id == EXTCON_USB_HOST && edev->supports_host)
		return chain_unregister(&edev->host_bnh, nb);
	return -EINVAL;
}

static int extcon_get_state(struct extcon_dev *edev, unsigned int id)
{
	if (id == EXTCON_USB)
		return edev->usb_state ? 1 : 0;
	if (id == EXTCON_USB_HOST)
		return edev->host_state ? 1 : 0;
	return 0;
}

static int dwc3_msm_vbus_notifier(struct notifier_block *nb,
				  unsigned long event, void *ptr)
{
	struct extcon_nb *enb = container_of(nb, struct extcon_nb, vbus_nb);
	assert(enb->mdwc != NULL && enb->edev == ptr);
	(void)event;
	mock_vbus_cb_calls++;
	return NOTIFY_DONE;
}

static int dwc3_msm_id_notifier(struct notifier_block *nb,
				unsigned long event, void *ptr)
{
	struct extcon_nb *enb = container_of(nb, struct extcon_nb, id_nb);
	assert(enb->mdwc != NULL && enb->edev == ptr);
	(void)event;
	mock_id_cb_calls++;
	return NOTIFY_DONE;
}

static int dwc3_usb_blocking_sync(struct notifier_block *nb,
				  unsigned long event, void *ptr)
{
	struct extcon_nb *enb = container_of(nb, struct extcon_nb, blocking_sync_nb);
	assert(enb->mdwc != NULL && enb->edev == ptr);
	(void)event;
	mock_block_cb_calls++;
	return NOTIFY_DONE;
}

/* Extracted directly from drivers/extcon/extcon.c */
/* EXTRACT_EXTCON extcon_get_edev_by_phandle */

/* Extracted directly from drivers/usb/dwc3/dwc3-msm.c */
/* EXTRACT_DWC3 dwc3_msm_extcon_unregister */
/* EXTRACT_DWC3 dwc3_msm_extcon_register */

static void reset_list(void)
{
	extcon_dev_list.next = &extcon_dev_list;
	extcon_dev_list.prev = &extcon_dev_list;
	extcon_dev_list_lock.locked = 0;
	mock_of_refcount = 0;
	mock_devm_live_allocs = 0;
	mock_fail_alloc = false;
	mock_vbus_cb_calls = 0;
	mock_id_cb_calls = 0;
	mock_block_cb_calls = 0;
}

static void test_extcon_get_edev_by_phandle(void)
{
	reset_list();

	struct device_node n_pdphy = { .name = "pm6150_pdphy", .available = true };
	struct device_node n_charger = { .name = "pm6150_charger", .available = true };
	struct device_node n_eud = { .name = "eud", .available = false }; /* status="disabled" */
	struct device_node n_usb = {
		.name = "usb0",
		.available = true,
		.extcon_cnt = 3,
		.extcon_phandles = { &n_pdphy, &n_charger, &n_eud },
	};
	struct device usb_dev = { .of_node = &n_usb };
	struct device no_of_dev = { .of_node = NULL };

	struct device pdphy_parent = { .of_node = &n_pdphy };
	struct extcon_dev pdphy_edev = { .name = "pdphy", .dev = { .parent = &pdphy_parent } };
	list_add_tail(&pdphy_edev.entry, &extcon_dev_list);

	/* NULL dev & NULL of_node */
	assert(PTR_ERR(extcon_get_edev_by_phandle(NULL, 0)) == -EINVAL);
	assert(PTR_ERR(extcon_get_edev_by_phandle(&no_of_dev, 0)) == -EINVAL);

	/* idx 0: enabled & registered -> returns edev */
	assert(extcon_get_edev_by_phandle(&usb_dev, 0) == &pdphy_edev);
	/* idx 1: enabled & NOT yet registered -> returns -EPROBE_DEFER */
	assert(PTR_ERR(extcon_get_edev_by_phandle(&usb_dev, 1)) == -EPROBE_DEFER);
	/* idx 2: disabled DT node (eud) -> returns -ENODEV, NOT -EPROBE_DEFER */
	assert(PTR_ERR(extcon_get_edev_by_phandle(&usb_dev, 2)) == -ENODEV);
	/* idx 3: out of range -> returns -ENODEV */
	assert(PTR_ERR(extcon_get_edev_by_phandle(&usb_dev, 3)) == -ENODEV);

	assert(mock_of_refcount == 0);
	assert(extcon_dev_list_lock.locked == 0);
}

static void test_dwc3_defer_retry_no_uaf_no_selfloop(void)
{
	reset_list();

	struct device_node n_pdphy = { .name = "pm6150_pdphy", .available = true };
	struct device_node n_charger = { .name = "pm6150_charger", .available = true };
	struct device_node n_eud = { .name = "eud", .available = false };
	struct device_node n_usb = {
		.name = "usb0",
		.available = true,
		.extcon_cnt = 3,
		.extcon_phandles = { &n_pdphy, &n_charger, &n_eud },
	};
	struct device usb_dev = { .of_node = &n_usb };

	struct device pdphy_parent = { .of_node = &n_pdphy };
	struct extcon_dev pdphy_edev = {
		.name = "pdphy",
		.dev = { .parent = &pdphy_parent },
		.supports_usb = true,
		.supports_host = true,
		.usb_state = true,
	};
	struct device chg_parent = { .of_node = &n_charger };
	struct extcon_dev chg_edev = {
		.name = "charger",
		.dev = { .parent = &chg_parent },
		.supports_usb = true,
		.supports_host = false, /* charger only supports USB, not USB_HOST */
		.usb_state = false,
	};

	/* Only pdphy is registered; charger will defer */
	list_add_tail(&pdphy_edev.entry, &extcon_dev_list);

	/* 10 deferred probe retries: must never leave dangling notifiers or fire callbacks */
	for (int attempt = 0; attempt < 10; attempt++) {
		struct dwc3_msm *mdwc = calloc(1, sizeof(*mdwc));
		mdwc->dev = &usb_dev;

		assert(dwc3_msm_extcon_register(mdwc) == -EPROBE_DEFER);
		assert(mdwc->extcon == NULL);
		assert(mdwc->extcon_cnt == 0);
		assert(mock_devm_live_allocs == 0);
		assert(chain_count(pdphy_edev.usb_nh) == 0);
		assert(chain_count(pdphy_edev.host_nh) == 0);
		assert(chain_count(pdphy_edev.host_bnh) == 0);
		assert(mock_vbus_cb_calls == 0);
		assert(mock_id_cb_calls == 0);

		/* Free mdwc (simulating probe failure teardown) and fire live extcon events */
		free(mdwc);
		chain_notify(pdphy_edev.usb_nh, 1, &pdphy_edev);
		chain_notify(pdphy_edev.host_nh, 1, &pdphy_edev);
		chain_notify(pdphy_edev.host_bnh, 1, &pdphy_edev);
	}

	/* Now charger finishes probing; eud stays disabled -> must succeed! */
	list_add_tail(&chg_edev.entry, &extcon_dev_list);
	struct dwc3_msm *mdwc = calloc(1, sizeof(*mdwc));
	mdwc->dev = &usb_dev;
	assert(dwc3_msm_extcon_register(mdwc) == 0);
	assert(mdwc->extcon_cnt == 3);
	assert(mdwc->extcon[0].edev == &pdphy_edev);
	assert(mdwc->extcon[1].edev == &chg_edev);
	assert(mdwc->extcon[2].edev == NULL);

	/* Notifier chains populated cleanly (charger only registered USB, not HOST) */
	assert(chain_count(pdphy_edev.usb_nh) == 1);
	assert(chain_count(pdphy_edev.host_nh) == 1);
	assert(chain_count(pdphy_edev.host_bnh) == 1);
	assert(chain_count(chg_edev.usb_nh) == 1);
	assert(chain_count(chg_edev.host_nh) == 0);
	assert(chain_count(chg_edev.host_bnh) == 0);
	assert(mdwc->extcon[1].vbus_nb.notifier_call != NULL);
	assert(mdwc->extcon[1].id_nb.notifier_call == NULL);
	assert(mdwc->extcon[1].blocking_sync_nb.notifier_call == NULL);

	/* Initial VBUS notification fired for pdphy (usb_state=true) */
	assert(mock_vbus_cb_calls == 1);

	/* Live events fire cleanly */
	chain_notify(pdphy_edev.usb_nh, 0, &pdphy_edev);
	chain_notify(pdphy_edev.host_nh, 1, &pdphy_edev);
	chain_notify(pdphy_edev.host_bnh, 1, &pdphy_edev);
	chain_notify(chg_edev.usb_nh, 1, &chg_edev);
	assert(mock_vbus_cb_calls == 3);
	assert(mock_id_cb_calls == 1);
	assert(mock_block_cb_calls == 1);

	/* Unregister on remove leaves all chains empty; post-free notify has zero UAF */
	dwc3_msm_extcon_unregister(mdwc);
	assert(mdwc->extcon_cnt == 0);
	assert(chain_count(pdphy_edev.usb_nh) == 0);
	assert(chain_count(pdphy_edev.host_nh) == 0);
	assert(chain_count(pdphy_edev.host_bnh) == 0);
	assert(chain_count(chg_edev.usb_nh) == 0);

	/* Idempotent double-unregister */
	dwc3_msm_extcon_unregister(mdwc);
	devm_kfree(mdwc->dev, mdwc->extcon);
	free(mdwc);
	assert(mock_devm_live_allocs == 0);
	assert(mock_of_refcount == 0);

	chain_notify(pdphy_edev.usb_nh, 1, &pdphy_edev);
	chain_notify(pdphy_edev.host_nh, 1, &pdphy_edev);
	chain_notify(pdphy_edev.host_bnh, 1, &pdphy_edev);
	chain_notify(chg_edev.usb_nh, 1, &chg_edev);
}

static void test_dwc3_edge_cases(void)
{
	reset_list();

	/* All disabled -> -ENODEV, zero leaks */
	struct device_node n_dis1 = { .name = "dis1", .available = false };
	struct device_node n_dis2 = { .name = "dis2", .available = false };
	struct device_node n_usb = {
		.name = "usb0",
		.available = true,
		.extcon_cnt = 2,
		.extcon_phandles = { &n_dis1, &n_dis2 },
	};
	struct device usb_dev = { .of_node = &n_usb };
	struct dwc3_msm mdwc = { .dev = &usb_dev };
	assert(dwc3_msm_extcon_register(&mdwc) == -ENODEV);
	assert(mdwc.extcon == NULL && mdwc.extcon_cnt == 0);
	assert(mock_devm_live_allocs == 0);

	/* Zero phandles -> -ENODEV, zero alloc */
	n_usb.extcon_cnt = 0;
	assert(dwc3_msm_extcon_register(&mdwc) == -ENODEV);
	assert(mock_devm_live_allocs == 0);

	/* Negative count -> -ENODEV */
	n_usb.extcon_cnt = -2;
	assert(dwc3_msm_extcon_register(&mdwc) == -ENODEV);
	assert(mock_devm_live_allocs == 0);

	/* OOM -> -ENOMEM */
	n_usb.extcon_cnt = 2;
	mock_fail_alloc = true;
	assert(dwc3_msm_extcon_register(&mdwc) == -ENOMEM);
	assert(mock_devm_live_allocs == 0);
	mock_fail_alloc = false;

	/* Unregister with NULL extcon is a safe no-op */
	dwc3_msm_extcon_unregister(&mdwc);
	assert(mock_of_refcount == 0);
}

int main(void)
{
	test_extcon_get_edev_by_phandle();
	test_dwc3_defer_retry_no_uaf_no_selfloop();
	test_dwc3_edge_cases();
	printf("extcon/dwc3 extracted-code tests: disabled DT -ENODEV, 10x defer retry without UAF/self-loop, partial cables, unregister, and edge cases passed\n");
	return 0;
}
