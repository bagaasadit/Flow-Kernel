// SPDX-License-Identifier: GPL-2.0
/*
 * Extracted-code userspace regression tests for:
 *   - drivers/thermal/flow_thermal_fallback.c (Zero-DTB skin + charging brake)
 *   - drivers/thermal/step_wise.c (real step_wise governor end-to-end simulation)
 *   - drivers/thermal/of-thermal.c (flow_thermal_calibrate_trip unchanged)
 */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef int atomic_t;

#define __init
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BIT(nr) (1UL << (nr))
#define DIV_ROUND_CLOSEST(x, divisor) \
	(((x) + ((divisor) / 2)) / (divisor))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define smp_wmb() __sync_synchronize()
#define atomic_set(v, i) (*(v) = (i))
#define atomic_read(v) (*(v))
#define container_of(ptr, type, member) \
	((type *)((char *)(ptr) - __builtin_offsetof(type, member)))

#define GFP_KERNEL 0
#define NOTIFY_OK 0x0001
#define THERMAL_NAME_LENGTH 20
#define THERMAL_WEIGHT_DEFAULT 0
#define THERMAL_NO_TARGET (-1UL)
#define THERMAL_TRIPS_NONE (-1)
#define THERMAL_TEMP_INVALID (-274000)
#define THERMAL_TEMP_INVALID_LOW 274000
#define CONFIG_DRM_MSM 1
#define IS_BUILTIN(option) (option)

#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline void *ERR_PTR(long err) { return (void *)err; }
static inline long PTR_ERR(const void *ptr) { return (long)ptr; }
static inline bool IS_ERR(const void *ptr)
{
	return IS_ERR_VALUE((unsigned long)ptr);
}

static size_t flow_mock_strlcpy(char *dst, const char *src, size_t size)
{
	size_t len = strlen(src);

	if (size) {
		size_t copy = len >= size ? size - 1 : len;
		memcpy(dst, src, copy);
		dst[copy] = '\0';
	}
	return len;
}
#define strlcpy flow_mock_strlcpy

static int kstrtoint(const char *s, unsigned int base, int *res)
{
	char *end = NULL;
	long v;

	if (!s || !*s)
		return -EINVAL;
	errno = 0;
	v = strtol(s, &end, (int)base);
	if (errno || end == s || *end != '\0' || v < INT_MIN || v > INT_MAX)
		return -EINVAL;
	*res = (int)v;
	return 0;
}

static void *kzalloc(size_t sz, int flags)
{
	(void)flags;
	return calloc(1, sz);
}

static void kfree(const void *p)
{
	free((void *)p);
}

#define pr_info(...) do { } while (0)
#define pr_warn(...) do { } while (0)
#define pr_err(...)  do { } while (0)
#define dev_dbg(...) do { } while (0)
#define trace_thermal_zone_trip(...) do { } while (0)

/* Minimal doubly-linked list matching linux/list.h */
struct list_head {
	struct list_head *next, *prev;
};

static inline void INIT_LIST_HEAD(struct list_head *list)
{
	list->next = list;
	list->prev = list;
}

static inline void list_add_tail(struct list_head *n, struct list_head *head)
{
	struct list_head *prev = head->prev;

	head->prev = n;
	n->next = head;
	n->prev = prev;
	prev->next = n;
}

static inline void list_del(struct list_head *entry)
{
	entry->next->prev = entry->prev;
	entry->prev->next = entry->next;
	entry->next = NULL;
	entry->prev = NULL;
}

#define list_entry(ptr, type, member) container_of(ptr, type, member)
#define list_first_entry(ptr, type, member) \
	list_entry((ptr)->next, type, member)
#define list_next_entry(pos, member) \
	list_entry((pos)->member.next, typeof(*(pos)), member)
#define list_for_each_entry(pos, head, member)				\
	for (pos = list_first_entry(head, typeof(*pos), member);	\
	     &pos->member != (head);					\
	     pos = list_next_entry(pos, member))

/* Minimal mutex, workqueue, notifier stubs */
struct mutex {
	int locked;
};

static inline void mutex_init(struct mutex *m) { m->locked = 0; }
static inline void mutex_lock(struct mutex *m)
{
	assert(!m->locked);
	m->locked = 1;
}
static inline void mutex_unlock(struct mutex *m)
{
	assert(m->locked);
	m->locked = 0;
}

struct work_struct {
	void (*fn)(struct work_struct *);
};

struct delayed_work {
	struct work_struct work;
	bool pending;
	unsigned long delay;
};

struct workqueue_struct {
	int dummy;
};

static struct workqueue_struct mock_wq;
static struct workqueue_struct *system_freezable_power_efficient_wq = &mock_wq;

static inline unsigned long msecs_to_jiffies(unsigned int ms) { return ms; }

static inline void INIT_DEFERRABLE_WORK(struct delayed_work *dw,
					void (*fn)(struct work_struct *))
{
	dw->work.fn = fn;
	dw->pending = false;
	dw->delay = 0;
}

static int mock_mod_work_calls;
static int mock_queue_work_calls;
static int mock_cancel_work_calls;
static void (*mock_cancel_hook)(struct delayed_work *dw);

static bool mod_delayed_work(struct workqueue_struct *wq,
			     struct delayed_work *dw, unsigned long delay)
{
	bool was_pending = dw->pending;

	(void)wq;
	dw->pending = true;
	dw->delay = delay;
	mock_mod_work_calls++;
	return was_pending;
}

static bool queue_delayed_work(struct workqueue_struct *wq,
			       struct delayed_work *dw, unsigned long delay)
{
	(void)wq;
	if (dw->pending)
		return false;
	dw->pending = true;
	dw->delay = delay;
	mock_queue_work_calls++;
	return true;
}

static bool cancel_delayed_work(struct delayed_work *dw)
{
	bool was_pending = dw->pending;

	if (mock_cancel_hook)
		mock_cancel_hook(dw);
	dw->pending = false;
	dw->delay = 0;
	mock_cancel_work_calls++;
	return was_pending;
}

struct notifier_block {
	int (*notifier_call)(struct notifier_block *, unsigned long, void *);
};

/* Minimal DRM notifier types */
#define MSM_DRM_EVENT_BLANK		0x01
#define MSM_DRM_EARLY_EVENT_BLANK	0x02
enum {
	MSM_DRM_BLANK_UNBLANK,
	MSM_DRM_BLANK_POWERDOWN,
};
enum msm_drm_display_id {
	MSM_DRM_PRIMARY_DISPLAY,
	MSM_DRM_EXTERNAL_DISPLAY,
	MSM_DRM_DISPLAY_MAX,
};
struct msm_drm_notifier {
	enum msm_drm_display_id id;
	void *data;
};

/* Minimal DT mocks with refcount tracking */
struct device_node {
	const char *name;
	const char *compatible;
	bool available;
	int refcount;
};

static int mock_dt_ref_delta;

static inline struct device_node *of_node_get(struct device_node *np)
{
	if (np) {
		np->refcount++;
		mock_dt_ref_delta++;
	}
	return np;
}

static inline void of_node_put(struct device_node *np)
{
	if (np) {
		assert(np->refcount > 0);
		np->refcount--;
		mock_dt_ref_delta--;
	}
}

static bool of_device_is_available(const struct device_node *np)
{
	return np && np->available;
}

static int of_device_is_compatible(const struct device_node *np,
				   const char *compat)
{
	return np && np->compatible && strcmp(np->compatible, compat) == 0;
}

static struct device_node mock_dt_tz_root;
static struct device_node mock_dt_step_node;
static bool mock_dt_has_tz_root;
static bool mock_dt_has_step_node;
static struct device_node mock_dt_cpus[8];

#define NR_CPUS 8
#define for_each_possible_cpu(cpu) for ((cpu) = 0; (cpu) < NR_CPUS; (cpu)++)

static struct device_node *of_cpu_device_node_get(int cpu)
{
	if (cpu < 0 || cpu >= NR_CPUS)
		return NULL;
	return of_node_get(&mock_dt_cpus[cpu]);
}

static struct device_node *of_find_node_by_name(struct device_node *from,
						const char *name)
{
	(void)from;
	if (mock_dt_has_tz_root && strcmp(name, "thermal-zones") == 0)
		return of_node_get(&mock_dt_tz_root);
	return NULL;
}

static struct device_node *of_get_child_by_name(const struct device_node *np,
						const char *name)
{
	if (np == &mock_dt_tz_root && mock_dt_has_step_node &&
	    strcmp(name, "quiet-therm-step") == 0)
		return of_node_get(&mock_dt_step_node);
	return NULL;
}

/* Minimal power_supply mocks with refcount tracking */
enum power_supply_property {
	POWER_SUPPLY_PROP_STATUS = 0,
	POWER_SUPPLY_PROP_PRESENT = 1,
	POWER_SUPPLY_PROP_CHARGING_ENABLED,
	POWER_SUPPLY_PROP_INPUT_SUSPEND,
	POWER_SUPPLY_PROP_TEMP,
};

enum {
	POWER_SUPPLY_STATUS_UNKNOWN = 0,
	POWER_SUPPLY_STATUS_CHARGING,
	POWER_SUPPLY_STATUS_DISCHARGING,
	POWER_SUPPLY_STATUS_NOT_CHARGING,
	POWER_SUPPLY_STATUS_FULL,
};

#define PSY_EVENT_PROP_CHANGED 0

union power_supply_propval {
	int intval;
};

struct power_supply_desc {
	const char *name;
};

struct power_supply {
	const struct power_supply_desc *desc;
	int refcount;
};

static int mock_psy_ref_delta;
static bool mock_usb_exists;
static bool mock_dc_exists;
static bool mock_batt_exists;
static int mock_usb_present;
static int mock_dc_present;
static int mock_input_suspend;
static int mock_charging_enabled_rc;
static int mock_batt_status;
static int mock_batt_temp_decic;
static int mock_batt_temp_rc;
static int mock_batt_psy_changed_calls;
static struct power_supply_desc mock_usb_desc = { .name = "usb" };
static struct power_supply_desc mock_dc_desc = { .name = "dc" };
static struct power_supply_desc mock_batt_desc = { .name = "battery" };
static struct power_supply mock_usb_psy = { .desc = &mock_usb_desc };
static struct power_supply mock_dc_psy = { .desc = &mock_dc_desc };
static struct power_supply mock_batt_psy = { .desc = &mock_batt_desc };

/* Minimal smb5 + VOTE_SET_ANY pmic-voter harness matching drivers/power/supply/qcom/ */
#define PR_MISC			BIT(2)
#define USER_VOTER		"USER_VOTER"
#define DEFAULT_VOTER		"DEFAULT_VOTER"
#define THERMAL_DAEMON_VOTER	"THERMAL_DAEMON_VOTER"
#define JEITA_ARB_VOTER		"JEITA_ARB_VOTER"
#define BATT_CHG_DISABLE_VOTER	"BATT_CHG_DISABLE_VOTER"
#define CHARGING_ENABLE_CMD_REG	0x1042
#define CHARGING_ENABLE_CMD_BIT	BIT(0)
#define MOCK_VOTABLE_MAX_CLIENTS 16

#define smblib_dbg(...) do { } while (0)
#define smblib_err(...) do { } while (0)

struct votable {
	const char *name;
	const char *clients[MOCK_VOTABLE_MAX_CLIENTS];
	bool votes[MOCK_VOTABLE_MAX_CLIENTS];
	int num_clients;
	int effective_result;
	bool voted_on;
	int (*callback)(struct votable *, void *, int, const char *);
	void *data;
};

struct smb_charger {
	struct votable *chg_disable_votable;
	struct votable *cp_disable_votable;
	struct power_supply *batt_psy;
};

static u8 mock_hw_chg_enable_reg;
static int mock_hw_write_rc;
static bool mock_cp_present;
static bool mock_hw_cp_switcher_en;
static int mock_cp_vote_rc;
static int mock_chg_op_log[16];
static int mock_chg_op_count;
#define MOCK_OP_MAIN_DIS	1
#define MOCK_OP_MAIN_EN		2
#define MOCK_OP_CP_DIS		3
#define MOCK_OP_CP_EN		4
static struct votable mock_cp_disable_votable;
static struct smb_charger mock_chg;

static void mock_record_chg_op(int op)
{
	if (mock_chg_op_count < (int)(sizeof(mock_chg_op_log) /
				      sizeof(mock_chg_op_log[0])))
		mock_chg_op_log[mock_chg_op_count++] = op;
}

static struct votable *find_votable(const char *name)
{
	if (mock_cp_present && name && strcmp(name, "CP_DISABLE") == 0)
		return &mock_cp_disable_votable;
	return NULL;
}

static int mock_cp_disable_vote_cb(struct votable *v, void *data,
				   int disable, const char *client)
{
	(void)v;
	(void)data;
	(void)client;
	if (mock_cp_vote_rc)
		return mock_cp_vote_rc;
	mock_hw_cp_switcher_en = !disable;
	mock_record_chg_op(disable ? MOCK_OP_CP_DIS : MOCK_OP_CP_EN);
	return 0;
}

static void power_supply_changed(struct power_supply *psy)
{
	if (psy == &mock_batt_psy)
		mock_batt_psy_changed_calls++;
}

static int smblib_masked_write(struct smb_charger *chg, u32 reg, u8 mask, u8 val)
{
	(void)chg;
	assert(reg == CHARGING_ENABLE_CMD_REG);
	if (mock_hw_write_rc)
		return mock_hw_write_rc;
	mock_hw_chg_enable_reg = (u8)((mock_hw_chg_enable_reg & ~mask) |
				      (val & mask));
	mock_record_chg_op((mock_hw_chg_enable_reg & CHARGING_ENABLE_CMD_BIT) ?
			   MOCK_OP_MAIN_EN : MOCK_OP_MAIN_DIS);
	return 0;
}

static int mock_votable_client_id(struct votable *v, const char *client)
{
	int i;

	for (i = 0; i < v->num_clients; i++) {
		if (strcmp(v->clients[i], client) == 0)
			return i;
	}
	if (v->num_clients >= MOCK_VOTABLE_MAX_CLIENTS)
		return -EINVAL;
	i = v->num_clients++;
	v->clients[i] = client;
	v->votes[i] = false;
	return i;
}

static bool is_client_vote_enabled(struct votable *v, const char *client)
{
	int id;

	if (!v || !client)
		return false;
	id = mock_votable_client_id(v, client);
	if (id < 0)
		return false;
	return v->votes[id];
}

static int vote(struct votable *v, const char *client, bool enabled, int val)
{
	int id, i, eff = 0, rc = 0;
	bool similar;

	(void)val;
	if (!v || !client)
		return -EINVAL;
	id = mock_votable_client_id(v, client);
	if (id < 0)
		return id;

	similar = (v->votes[id] == enabled);
	v->votes[id] = enabled;
	if (similar && v->voted_on)
		return 0;

	for (i = 0; i < v->num_clients; i++)
		eff |= v->votes[i] ? 1 : 0;

	if (!v->voted_on || eff != v->effective_result) {
		v->effective_result = eff;
		if (v->callback)
			rc = v->callback(v, v->data, eff, client);
	}
	v->voted_on = true;
	return rc;
}

/* Extracted real smb5 chg_disable callback, getter, and setter from smb5-lib.c */
/* EXTRACT_SMB5 smblib_chg_disable_vote_callback */
/* EXTRACT_SMB5 smblib_get_prop_battery_charging_enabled */
/* EXTRACT_SMB5 smblib_set_prop_battery_charging_enabled */

static struct power_supply *power_supply_get_by_name(const char *name)
{
	struct power_supply *p = NULL;

	if (strcmp(name, "usb") == 0 && mock_usb_exists)
		p = &mock_usb_psy;
	else if (strcmp(name, "dc") == 0 && mock_dc_exists)
		p = &mock_dc_psy;
	else if (strcmp(name, "battery") == 0 && mock_batt_exists)
		p = &mock_batt_psy;

	if (p) {
		p->refcount++;
		mock_psy_ref_delta++;
	}
	return p;
}

static void power_supply_put(struct power_supply *psy)
{
	assert(psy && psy->refcount > 0);
	psy->refcount--;
	mock_psy_ref_delta--;
}

static int power_supply_get_property(struct power_supply *psy,
				     enum power_supply_property prop,
				     union power_supply_propval *val)
{
	if (psy == &mock_usb_psy && prop == POWER_SUPPLY_PROP_PRESENT) {
		val->intval = mock_usb_present;
		return 0;
	}
	if (psy == &mock_dc_psy && prop == POWER_SUPPLY_PROP_PRESENT) {
		val->intval = mock_dc_present;
		return 0;
	}
	if (psy == &mock_batt_psy) {
		if (prop == POWER_SUPPLY_PROP_INPUT_SUSPEND) {
			val->intval = mock_input_suspend;
			return 0;
		}
		if (prop == POWER_SUPPLY_PROP_CHARGING_ENABLED) {
			if (mock_charging_enabled_rc)
				return mock_charging_enabled_rc;
			return smblib_get_prop_battery_charging_enabled(&mock_chg,
									val);
		}
		if (prop == POWER_SUPPLY_PROP_STATUS) {
			val->intval = mock_batt_status;
			return 0;
		}
		if (prop == POWER_SUPPLY_PROP_TEMP) {
			if (mock_batt_temp_rc)
				return mock_batt_temp_rc;
			val->intval = mock_batt_temp_decic;
			return 0;
		}
	}
	return -EINVAL;
}

static struct notifier_block *mock_registered_psy_nb;
static struct notifier_block *mock_registered_drm_nb;

static int power_supply_reg_notifier(struct notifier_block *nb)
{
	mock_registered_psy_nb = nb;
	return 0;
}

static int msm_drm_register_client(struct notifier_block *nb)
{
	mock_registered_drm_nb = nb;
	return 0;
}

/* Minimal thermal core types matching include/linux/thermal.h & thermal_core.h */
enum thermal_device_mode {
	THERMAL_DEVICE_DISABLED = 0,
	THERMAL_DEVICE_ENABLED,
};

enum thermal_trip_type {
	THERMAL_TRIP_ACTIVE = 0,
	THERMAL_TRIP_PASSIVE,
	THERMAL_TRIP_HOT,
	THERMAL_TRIP_CRITICAL,
};

enum thermal_trend {
	THERMAL_TREND_STABLE,
	THERMAL_TREND_RAISING,
	THERMAL_TREND_DROPPING,
	THERMAL_TREND_RAISE_FULL,
	THERMAL_TREND_DROP_FULL,
};

enum thermal_notify_event {
	THERMAL_EVENT_UNSPECIFIED,
};

struct thermal_trip {
	struct device_node *np;
	unsigned long int temperature;
	unsigned long int hysteresis;
	enum thermal_trip_type type;
};

struct device {
	int dummy;
};

struct thermal_zone_device;
struct thermal_cooling_device;

struct thermal_zone_device_ops {
	int (*bind)(struct thermal_zone_device *, struct thermal_cooling_device *);
	int (*unbind)(struct thermal_zone_device *, struct thermal_cooling_device *);
	int (*get_temp)(struct thermal_zone_device *, int *);
	int (*get_mode)(struct thermal_zone_device *, enum thermal_device_mode *);
	int (*set_mode)(struct thermal_zone_device *, enum thermal_device_mode);
	int (*get_trip_type)(struct thermal_zone_device *, int, enum thermal_trip_type *);
	int (*get_trip_temp)(struct thermal_zone_device *, int, int *);
	int (*set_trip_temp)(struct thermal_zone_device *, int, int);
	int (*get_trip_hyst)(struct thermal_zone_device *, int, int *);
	int (*set_trip_hyst)(struct thermal_zone_device *, int, int);
	bool (*is_wakeable)(struct thermal_zone_device *);
	int (*set_polling_delay)(struct thermal_zone_device *, int);
	int (*set_passive_delay)(struct thermal_zone_device *, int);
};

struct thermal_cooling_device_ops {
	int (*get_max_state)(struct thermal_cooling_device *, unsigned long *);
	int (*get_cur_state)(struct thermal_cooling_device *, unsigned long *);
	int (*set_cur_state)(struct thermal_cooling_device *, unsigned long);
};

struct thermal_cooling_device {
	int id;
	char type[THERMAL_NAME_LENGTH];
	struct device device;
	struct device_node *np;
	void *devdata;
	const struct thermal_cooling_device_ops *ops;
	bool updated;
	struct mutex lock;
	struct list_head thermal_instances;
	unsigned long sysfs_cur_state_req;
	unsigned long mock_max_state;
	unsigned long mock_cur_state;
	int mock_get_max_rc;
	int mock_get_rc;
	int mock_set_rc;
	int mock_set_calls;
};

struct thermal_zone_params {
	char governor_name[THERMAL_NAME_LENGTH];
	bool no_hwmon;
	int slope;
	int offset;
};

struct thermal_governor {
	char name[THERMAL_NAME_LENGTH];
	int (*throttle)(struct thermal_zone_device *, int);
	bool min_state_throttle;
};

struct thermal_zone_device {
	int id;
	char type[THERMAL_NAME_LENGTH];
	struct device device;
	void *devdata;
	int trips;
	int passive_delay;
	int polling_delay;
	int temperature;
	int last_temperature;
	int passive;
	unsigned int forced_passive;
	struct thermal_zone_device_ops *ops;
	struct thermal_zone_params *tzp;
	struct thermal_governor *governor;
	struct list_head thermal_instances;
	struct mutex lock;
	struct delayed_work poll_queue;
};

struct thermal_instance {
	struct thermal_zone_device *tz;
	struct thermal_cooling_device *cdev;
	int trip;
	bool initialized;
	unsigned long upper;
	unsigned long lower;
	unsigned long target;
	unsigned int weight;
	struct list_head tz_node;
	struct list_head cdev_node;
};

/* Mock thermal core registry & helpers */
static struct thermal_zone_device mock_usr_tz;
static struct thermal_zone_device mock_existing_step_tz;
static struct thermal_zone_device *mock_registered_skin_tz;
static bool mock_usr_tz_exists;
static bool mock_existing_step_exists;
static int mock_usr_temp;
static int mock_usr_temp_rc;
static int mock_tz_update_calls;
static int mock_bind_fail_on_call;
static int mock_bind_call_count;
static struct thermal_cooling_device *mock_cdevs[16];
static int mock_num_cdevs;

static int thermal_zone_get_temp(struct thermal_zone_device *tz, int *temp)
{
	if (tz == &mock_usr_tz) {
		if (mock_usr_temp_rc)
			return mock_usr_temp_rc;
		*temp = mock_usr_temp;
		return 0;
	}
	if (tz && tz->ops && tz->ops->get_temp)
		return tz->ops->get_temp(tz, temp);
	return -EINVAL;
}

static struct thermal_zone_device *
thermal_zone_get_zone_by_name(const char *name)
{
	if (strcmp(name, "quiet-therm-step") == 0) {
		if (mock_existing_step_exists)
			return &mock_existing_step_tz;
		if (mock_registered_skin_tz)
			return mock_registered_skin_tz;
		return ERR_PTR(-ENODEV);
	}
	if (strcmp(name, "quiet-therm-usr") == 0) {
		if (mock_usr_tz_exists)
			return &mock_usr_tz;
		return ERR_PTR(-ENODEV);
	}
	return ERR_PTR(-ENODEV);
}

static int thermal_zone_bind_cooling_device(struct thermal_zone_device *tz,
					    int trip,
					    struct thermal_cooling_device *cdev,
					    unsigned long upper,
					    unsigned long lower,
					    unsigned int weight)
{
	struct thermal_instance *inst, *pos;
	unsigned long max_state = 0;

	mock_bind_call_count++;
	if (mock_bind_fail_on_call > 0 &&
	    mock_bind_call_count == mock_bind_fail_on_call)
		return -ENOMEM;

	if (trip < 0 || trip >= tz->trips)
		return -EINVAL;
	if (cdev->ops->get_max_state(cdev, &max_state))
		return -EINVAL;
	if (lower > upper || upper > max_state)
		return -EINVAL;

	list_for_each_entry(pos, &tz->thermal_instances, tz_node) {
		if (pos->tz == tz && pos->trip == trip && pos->cdev == cdev)
			return -EEXIST;
	}

	inst = calloc(1, sizeof(*inst));
	assert(inst != NULL);
	inst->tz = tz;
	inst->cdev = cdev;
	inst->trip = trip;
	inst->upper = upper;
	inst->lower = lower;
	inst->target = THERMAL_NO_TARGET;
	inst->weight = weight;
	list_add_tail(&inst->tz_node, &tz->thermal_instances);
	list_add_tail(&inst->cdev_node, &cdev->thermal_instances);
	return 0;
}

static int thermal_zone_unbind_cooling_device(struct thermal_zone_device *tz,
					      int trip,
					      struct thermal_cooling_device *cdev)
{
	struct thermal_instance *pos;

	list_for_each_entry(pos, &tz->thermal_instances, tz_node) {
		if (pos->tz == tz && pos->trip == trip && pos->cdev == cdev) {
			list_del(&pos->tz_node);
			list_del(&pos->cdev_node);
			free(pos);
			return 0;
		}
	}
	return -ENODEV;
}

static void thermal_cdev_update(struct thermal_cooling_device *cdev)
{
	struct thermal_instance *inst;
	unsigned long current_target;

	mutex_lock(&cdev->lock);
	if (cdev->updated) {
		mutex_unlock(&cdev->lock);
		return;
	}
	current_target = cdev->sysfs_cur_state_req;
	list_for_each_entry(inst, &cdev->thermal_instances, cdev_node) {
		if (inst->target == THERMAL_NO_TARGET)
			continue;
		if (inst->target > current_target)
			current_target = inst->target;
	}
	cdev->ops->set_cur_state(cdev, current_target);
	cdev->updated = true;
	mutex_unlock(&cdev->lock);
}

static int get_tz_trend(struct thermal_zone_device *tz, int trip)
{
	(void)trip;
	if (tz->temperature > tz->last_temperature)
		return THERMAL_TREND_RAISING;
	if (tz->temperature < tz->last_temperature)
		return THERMAL_TREND_DROPPING;
	return THERMAL_TREND_STABLE;
}

/* Extracted real step_wise governor from drivers/thermal/step_wise.c */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
/* EXTRACT_STEPWISE get_target_state */
/* EXTRACT_STEPWISE update_passive_instance */
/* EXTRACT_STEPWISE thermal_zone_trip_update */
/* EXTRACT_STEPWISE step_wise_throttle */
#pragma GCC diagnostic pop

static struct thermal_governor mock_gov_step_wise = {
	.name = "step_wise",
	.throttle = step_wise_throttle,
};

static void thermal_zone_device_update(struct thermal_zone_device *tz,
				       enum thermal_notify_event event)
{
	int temp = 0, ret, i;

	(void)event;
	mock_tz_update_calls++;
	if (!tz || !tz->ops || !tz->ops->get_temp)
		return;

	ret = thermal_zone_get_temp(tz, &temp);
	if (!ret) {
		tz->last_temperature = tz->temperature;
		tz->temperature = temp;
	}

	for (i = 0; i < tz->trips; i++)
		tz->governor->throttle(tz, i);

	mutex_lock(&tz->lock);
	if (tz->passive) {
		tz->poll_queue.pending = tz->passive_delay > 0;
		tz->poll_queue.delay = (unsigned long)tz->passive_delay;
	} else if (tz->polling_delay) {
		tz->poll_queue.pending = true;
		tz->poll_queue.delay = (unsigned long)tz->polling_delay;
	} else {
		tz->poll_queue.pending = false;
		tz->poll_queue.delay = 0;
	}
	mutex_unlock(&tz->lock);
}

static struct thermal_zone_device *
thermal_zone_device_register(const char *type, int trips, int mask,
			     void *devdata,
			     struct thermal_zone_device_ops *ops,
			     struct thermal_zone_params *tzp,
			     int passive_delay, int polling_delay)
{
	struct thermal_zone_device *tz;
	int i;

	(void)mask;
	tz = calloc(1, sizeof(*tz));
	assert(tz != NULL);
	strlcpy(tz->type, type, sizeof(tz->type));
	tz->trips = trips;
	tz->devdata = devdata;
	tz->ops = ops;
	tz->tzp = tzp;
	tz->passive_delay = passive_delay;
	tz->polling_delay = polling_delay;
	tz->temperature = THERMAL_TEMP_INVALID;
	tz->last_temperature = THERMAL_TEMP_INVALID;
	tz->governor = &mock_gov_step_wise;
	INIT_LIST_HEAD(&tz->thermal_instances);
	mutex_init(&tz->lock);

	mock_registered_skin_tz = tz;

	if (ops->bind) {
		for (i = 0; i < mock_num_cdevs; i++)
			ops->bind(tz, mock_cdevs[i]);
	}

	thermal_zone_device_update(tz, THERMAL_EVENT_UNSPECIFIED);
	return tz;
}

/* Extracted real of-thermal calibration helper from drivers/thermal/of-thermal.c */
/* EXTRACT_OF_THERMAL flow_thermal_calibrate_trip */

/* Extracted real implementation from drivers/thermal/flow_thermal_fallback.c */
/* EXTRACT_FALLBACK_BODY */

/* ========================================================================= */
/* TEST HARNESS (split marker for gnu89 compilation check) */
/* ========================================================================= */
static struct device_node mock_dt_gpu;
static struct votable mock_chg_disable_votable;

static void reset_test_env(void)
{
	int i;

	if (mock_registered_skin_tz) {
		struct thermal_zone_device *tz = mock_registered_skin_tz;
		struct flow_thermal_fallback *fb = tz->devdata;

		for (i = 0; i < mock_num_cdevs; i++) {
			if (tz->ops && tz->ops->unbind)
				tz->ops->unbind(tz, mock_cdevs[i]);
		}
		assert(tz->thermal_instances.next == &tz->thermal_instances);
		free(fb);
		free(tz);
		mock_registered_skin_tz = NULL;
	}

	mock_dt_ref_delta = 0;
	mock_psy_ref_delta = 0;
	memset(&mock_dt_tz_root, 0, sizeof(mock_dt_tz_root));
	memset(&mock_dt_step_node, 0, sizeof(mock_dt_step_node));
	memset(mock_dt_cpus, 0, sizeof(mock_dt_cpus));
	memset(&mock_dt_gpu, 0, sizeof(mock_dt_gpu));
	mock_dt_tz_root.name = "thermal-zones";
	mock_dt_tz_root.available = true;
	mock_dt_step_node.name = "quiet-therm-step";
	mock_dt_step_node.available = false;
	for (i = 0; i < NR_CPUS; i++) {
		mock_dt_cpus[i].name = "cpu";
		mock_dt_cpus[i].available = true;
	}
	mock_dt_gpu.name = "qcom,kgsl-3d0";
	mock_dt_gpu.compatible = "qcom,kgsl-3d0";
	mock_dt_gpu.available = true;

	mock_dt_has_tz_root = true;
	mock_dt_has_step_node = true;
	mock_usr_tz_exists = true;
	mock_existing_step_exists = false;
	mock_usr_temp = 35000;
	mock_usr_temp_rc = 0;
	mock_tz_update_calls = 0;
	mock_bind_fail_on_call = 0;
	mock_bind_call_count = 0;
	mock_mod_work_calls = 0;
	mock_queue_work_calls = 0;
	mock_cancel_work_calls = 0;
	mock_cancel_hook = NULL;
	mock_registered_psy_nb = NULL;
	mock_registered_drm_nb = NULL;

	mock_usb_exists = true;
	mock_dc_exists = true;
	mock_batt_exists = true;
	mock_usb_present = 0;
	mock_dc_present = 0;
	mock_input_suspend = 0;
	mock_charging_enabled_rc = 0;
	mock_batt_status = POWER_SUPPLY_STATUS_DISCHARGING;
	mock_batt_temp_decic = 320;
	mock_batt_temp_rc = 0;
	mock_batt_psy_changed_calls = 0;
	mock_usb_psy.refcount = 0;
	mock_dc_psy.refcount = 0;
	mock_batt_psy.refcount = 0;

	mock_hw_chg_enable_reg = 0;
	mock_hw_write_rc = 0;
	mock_cp_present = true;
	mock_hw_cp_switcher_en = false;
	mock_cp_vote_rc = 0;
	mock_chg_op_count = 0;
	memset(&mock_chg_disable_votable, 0, sizeof(mock_chg_disable_votable));
	mock_chg_disable_votable.name = "CHG_DISABLE";
	mock_chg_disable_votable.callback = smblib_chg_disable_vote_callback;
	mock_chg_disable_votable.data = &mock_chg;
	memset(&mock_cp_disable_votable, 0, sizeof(mock_cp_disable_votable));
	mock_cp_disable_votable.name = "CP_DISABLE";
	mock_cp_disable_votable.callback = mock_cp_disable_vote_cb;
	mock_cp_disable_votable.data = &mock_chg;
	mock_chg.chg_disable_votable = &mock_chg_disable_votable;
	mock_chg.cp_disable_votable = NULL;
	mock_chg.batt_psy = &mock_batt_psy;
	assert(vote(mock_chg.chg_disable_votable, DEFAULT_VOTER, false, 0) == 0);
	assert((mock_hw_chg_enable_reg & CHARGING_ENABLE_CMD_BIT) ==
	       CHARGING_ENABLE_CMD_BIT);
	/* Simulate 33W PPS Charge Pump actively enabled by hvdcp_opti (CP_ENABLE=1 -> USER_VOTER=false) */
	assert(vote(&mock_cp_disable_votable, USER_VOTER, false, 0) == 0);
	assert(mock_hw_cp_switcher_en == true);

	mock_num_cdevs = 0;
}

static int mock_user_set_charging_enabled(int enable)
{
	union power_supply_propval val;

	val.intval = enable;
	return smblib_set_prop_battery_charging_enabled(&mock_chg, &val);
}

static int mock_user_get_charging_enabled(void)
{
	union power_supply_propval val = { -1 };

	assert(smblib_get_prop_battery_charging_enabled(&mock_chg, &val) == 0);
	return val.intval;
}

static bool mock_hw_charging_enabled(void)
{
	return (mock_hw_chg_enable_reg & CHARGING_ENABLE_CMD_BIT) ==
	       CHARGING_ENABLE_CMD_BIT;
}

static int mock_cdev_get_max(struct thermal_cooling_device *cdev,
			     unsigned long *state)
{
	if (cdev->mock_get_max_rc)
		return cdev->mock_get_max_rc;
	*state = cdev->mock_max_state;
	return 0;
}

static int mock_cdev_get_cur(struct thermal_cooling_device *cdev,
			     unsigned long *state)
{
	if (cdev->mock_get_rc)
		return cdev->mock_get_rc;
	*state = cdev->mock_cur_state;
	return 0;
}

static int mock_cdev_set_cur(struct thermal_cooling_device *cdev,
			     unsigned long state)
{
	cdev->mock_set_calls++;
	if (cdev->mock_set_rc)
		return cdev->mock_set_rc;
	assert(state <= cdev->mock_max_state);
	cdev->mock_cur_state = state;
	/*
	 * Emulate real qpnp-smb5 smblib_set_prop_system_temp_level():
	 * - Entering lvl max votes cp_disable_votable & chg_disable_votable
	 *   (THERMAL_DAEMON_VOTER, true).
	 * - Any lower level votes chg_disable_votable & cp_disable_votable
	 *   (THERMAL_DAEMON_VOTER, false).
	 */
	if (strcmp(cdev->type, "battery") == 0 && cdev->mock_max_state > 0) {
		if (state == cdev->mock_max_state) {
			if (!mock_chg.cp_disable_votable)
				mock_chg.cp_disable_votable = find_votable("CP_DISABLE");
			if (mock_chg.cp_disable_votable)
				vote(mock_chg.cp_disable_votable, THERMAL_DAEMON_VOTER,
				     true, 0);
			vote(mock_chg.chg_disable_votable, THERMAL_DAEMON_VOTER,
			     true, 0);
		} else {
			vote(mock_chg.chg_disable_votable, THERMAL_DAEMON_VOTER,
			     false, 0);
			if (mock_chg.cp_disable_votable)
				vote(mock_chg.cp_disable_votable, THERMAL_DAEMON_VOTER,
				     false, 0);
		}
	}
	return 0;
}

static void assert_skin_tz_locked_on_cancel(struct delayed_work *dw)
{
	if (mock_registered_skin_tz && dw == &mock_registered_skin_tz->poll_queue)
		assert(mock_registered_skin_tz->lock.locked == 1);
}

static const struct thermal_cooling_device_ops mock_cdev_ops = {
	.get_max_state = mock_cdev_get_max,
	.get_cur_state = mock_cdev_get_cur,
	.set_cur_state = mock_cdev_set_cur,
};

static void init_mock_cdev(struct thermal_cooling_device *cdev,
			   const char *type, struct device_node *np,
			   unsigned long max_state)
{
	memset(cdev, 0, sizeof(*cdev));
	strlcpy(cdev->type, type, sizeof(cdev->type));
	cdev->np = np;
	cdev->ops = &mock_cdev_ops;
	cdev->mock_max_state = max_state;
	cdev->updated = true;
	mutex_init(&cdev->lock);
	INIT_LIST_HEAD(&cdev->thermal_instances);
}

static void step_zone_to_temp(struct thermal_zone_device *tz, int temp,
			      int ticks)
{
	int i;

	mock_usr_temp = temp;
	for (i = 0; i < ticks; i++)
		thermal_zone_device_update(tz, THERMAL_EVENT_UNSPECIFIED);
}

static void test_dt_gate_and_of_thermal_calibration(void)
{
	struct device_node tz_np = { .name = "quiet-therm-step" };
	struct device_node tr_gold0 = { .name = "gold-trip0" };
	struct device_node tr_silver = { .name = "silver-trip" };
	struct thermal_trip trip;

	/* Existing of-thermal.c flow_thermal_calibrate_trip remains intact */
	trip.type = THERMAL_TRIP_PASSIVE;
	trip.temperature = 45000;
	trip.hysteresis = 2000;
	flow_thermal_calibrate_trip(&tz_np, &tr_gold0, &trip);
	assert(trip.temperature == 45000 && trip.hysteresis == 1000);

	trip.temperature = 47000;
	trip.hysteresis = 2000;
	flow_thermal_calibrate_trip(&tz_np, &tr_silver, &trip);
	assert(trip.temperature == 48000 && trip.hysteresis == 1000);

	/* Case 1: DT quiet-therm-step enabled (Infinity-X v4.1) -> dormant */
	reset_test_env();
	mock_dt_step_node.available = true;
	assert(flow_dt_quiet_step_available() == true);
	assert(flow_thermal_fallback_init() == 0);
	assert(mock_registered_skin_tz == NULL);
	assert(mock_registered_psy_nb == NULL);
	assert(mock_registered_drm_nb == NULL);
	assert(mock_dt_ref_delta == 0);

	/* Case 2: quiet-therm-step already registered dynamically -> dormant */
	reset_test_env();
	mock_dt_step_node.available = false;
	mock_existing_step_exists = true;
	assert(flow_thermal_fallback_init() == 0);
	assert(mock_registered_skin_tz == NULL);
	assert(mock_dt_ref_delta == 0);

	/* Case 3: quiet-therm-usr absent -> dormant */
	reset_test_env();
	mock_dt_step_node.available = false;
	mock_usr_tz_exists = false;
	assert(flow_thermal_fallback_init() == 0);
	assert(mock_registered_skin_tz == NULL);
	assert(mock_dt_ref_delta == 0);

	/* Case 4: DT node omitted completely + quiet-therm-usr present -> active */
	reset_test_env();
	mock_dt_has_step_node = false;
	assert(flow_dt_quiet_step_available() == false);
	assert(flow_thermal_fallback_init() == 0);
	assert(mock_registered_skin_tz != NULL);
	assert(strcmp(mock_registered_skin_tz->type, "quiet-therm-step") == 0);
	assert(strcmp(mock_registered_skin_tz->tzp->governor_name, "step_wise") == 0);
	assert(mock_registered_skin_tz->tzp->no_hwmon == true);
	assert(mock_registered_skin_tz->trips == 5);
	assert(mock_registered_psy_nb != NULL);
	assert(mock_registered_drm_nb != NULL);
	assert(mock_dt_ref_delta == 0);

	reset_test_env();
}

static void test_skin_limits_and_cdev_classification(void)
{
	unsigned long lo = 0, hi = 0;
	struct thermal_cooling_device cdev;

	/* Standard miatoll Gold (max=13): stages 0..2 -> (0,3), (3,6), (6,8) */
	assert(flow_skin_compute_limits(FLOW_CDEV_GOLD, 13, 0, &lo, &hi));
	assert(lo == 0 && hi == 3);
	assert(flow_skin_compute_limits(FLOW_CDEV_GOLD, 13, 1, &lo, &hi));
	assert(lo == 3 && hi == 6);
	assert(flow_skin_compute_limits(FLOW_CDEV_GOLD, 13, 2, &lo, &hi));
	assert(lo == 6 && hi == 8);
	assert(!flow_skin_compute_limits(FLOW_CDEV_GOLD, 13, 3, &lo, &hi));

	/* Standard miatoll Silver (max=10): stages 0..1 -> (0,3), (3,5) */
	assert(flow_skin_compute_limits(FLOW_CDEV_SILVER, 10, 0, &lo, &hi));
	assert(lo == 0 && hi == 3);
	assert(flow_skin_compute_limits(FLOW_CDEV_SILVER, 10, 1, &lo, &hi));
	assert(lo == 3 && hi == 5);
	assert(!flow_skin_compute_limits(FLOW_CDEV_SILVER, 10, 2, &lo, &hi));

	/* Standard miatoll GPU (max=5): stages 0..2 -> (1,1), (2,2), (3,3) */
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 5, 0, &lo, &hi));
	assert(lo == 1 && hi == 1);
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 5, 1, &lo, &hi));
	assert(lo == 2 && hi == 2);
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 5, 2, &lo, &hi));
	assert(lo == 3 && hi == 3);

	/* Higher GPU bin (825 MHz, max=6): still lands on 650/565/430 MHz */
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 6, 0, &lo, &hi));
	assert(lo == 2 && hi == 2);
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 6, 1, &lo, &hi));
	assert(lo == 3 && hi == 3);
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 6, 2, &lo, &hi));
	assert(lo == 4 && hi == 4);

	/* Tiny / edge max_state: never underflows or hits CPU isolation state */
	assert(!flow_skin_compute_limits(FLOW_CDEV_GPU, 0, 0, &lo, &hi));
	assert(!flow_skin_compute_limits(FLOW_CDEV_GPU, 3, 0, &lo, &hi));
	assert(!flow_skin_compute_limits(FLOW_CDEV_GPU, 3, 1, &lo, &hi));
	assert(flow_skin_compute_limits(FLOW_CDEV_GPU, 3, 2, &lo, &hi));
	assert(lo == 1 && hi == 1);
	assert(!flow_skin_compute_limits(FLOW_CDEV_GOLD, 8, 0, &lo, &hi));
	assert(flow_skin_compute_limits(FLOW_CDEV_GOLD, 8, 1, &lo, &hi));
	assert(lo == 0 && hi == 1 && hi < 8);
	assert(flow_skin_compute_limits(FLOW_CDEV_GOLD, 8, 2, &lo, &hi));
	assert(lo == 1 && hi == 3 && hi < 8);

	/* DT-based classification immune to IDA numbering order */
	reset_test_env();
	init_mock_cdev(&cdev, "thermal-cpufreq-0", &mock_dt_cpus[6], 13);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_GOLD);
	assert(mock_dt_ref_delta == 0);

	init_mock_cdev(&cdev, "thermal-cpufreq-7", &mock_dt_cpus[2], 10);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_SILVER);
	assert(mock_dt_ref_delta == 0);

	/* Synthetic NULL-np fallback */
	init_mock_cdev(&cdev, "thermal-cpufreq-5", NULL, 10);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_SILVER);
	init_mock_cdev(&cdev, "thermal-cpufreq-6", NULL, 13);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_GOLD);
	init_mock_cdev(&cdev, "thermal-devfreq-0", NULL, 5);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_GPU);
	init_mock_cdev(&cdev, "thermal-devfreq-1", NULL, 5);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_OTHER);
	init_mock_cdev(&cdev, "thermal-devfreq-9", &mock_dt_gpu, 5);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_GPU);
	init_mock_cdev(&cdev, "battery", NULL, 16);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_BATTERY);
	init_mock_cdev(&cdev, "panel0-backlight", NULL, 4095);
	assert(flow_classify_cdev(&cdev) == FLOW_CDEV_OTHER);
	assert(mock_dt_ref_delta == 0);

	reset_test_env();
}

static void test_skin_stepwise_full_sweep_and_rollback(void)
{
	struct thermal_cooling_device silver, gold, gpu, batt, panel;
	struct thermal_zone_device *tz;
	int temp = 0, hyst = 0;
	enum thermal_trip_type ttype;

	reset_test_env();
	init_mock_cdev(&silver, "thermal-cpufreq-0", &mock_dt_cpus[0], 10);
	init_mock_cdev(&gold, "thermal-cpufreq-6", &mock_dt_cpus[6], 13);
	init_mock_cdev(&gpu, "thermal-devfreq-0", &mock_dt_gpu, 5);
	init_mock_cdev(&batt, "battery", NULL, 16);
	init_mock_cdev(&panel, "panel0-backlight", NULL, 4095);

	mock_cdevs[0] = &silver;
	mock_cdevs[1] = &gold;
	mock_cdevs[2] = &gpu;
	mock_cdevs[3] = &batt;
	mock_cdevs[4] = &panel;
	mock_num_cdevs = 5;

	assert(flow_thermal_fallback_init() == 0);
	tz = mock_registered_skin_tz;
	assert(tz != NULL);
	assert(tz->ops->is_wakeable(tz) == true);

	/* Verify exact trip table (+1.5 C shifted) */
	assert(tz->ops->get_trip_temp(tz, 0, &temp) == 0 && temp == 46500);
	assert(tz->ops->get_trip_hyst(tz, 0, &hyst) == 0 && hyst == 1000);
	assert(tz->ops->get_trip_temp(tz, 1, &temp) == 0 && temp == 47500);
	assert(tz->ops->get_trip_hyst(tz, 1, &hyst) == 0 && hyst == 1000);
	assert(tz->ops->get_trip_temp(tz, 2, &temp) == 0 && temp == 48500);
	assert(tz->ops->get_trip_hyst(tz, 2, &hyst) == 0 && hyst == 1000);
	assert(tz->ops->get_trip_temp(tz, 3, &temp) == 0 && temp == 49500);
	assert(tz->ops->get_trip_hyst(tz, 3, &hyst) == 0 && hyst == 1000);
	assert(tz->ops->get_trip_temp(tz, 4, &temp) == 0 && temp == 51500);
	assert(tz->ops->get_trip_hyst(tz, 4, &hyst) == 0 && hyst == 3000);
	assert(tz->ops->get_trip_type(tz, 0, &ttype) == 0 &&
	       ttype == THERMAL_TRIP_PASSIVE);
	assert(tz->ops->get_trip_temp(tz, -1, &temp) == -EDOM);
	assert(tz->ops->get_trip_temp(tz, 5, &temp) == -EDOM);
	assert(tz->ops->set_trip_hyst(tz, 0, -1) == -EINVAL);

	/* Below 46.5 C: zero throttling, battery untouched */
	step_zone_to_temp(tz, 46400, 4);
	assert(gold.mock_cur_state == 0);
	assert(gpu.mock_cur_state == 0);
	assert(silver.mock_cur_state == 0);
	assert(batt.mock_cur_state == 0);
	assert(tz->passive == 0);

	/* 46.5 C -> Gold stage 1 (state 3 = 1996.8 MHz); GPU & Silver full */
	step_zone_to_temp(tz, 46500, 1);
	step_zone_to_temp(tz, 46800, 1);
	step_zone_to_temp(tz, 47000, 1);
	step_zone_to_temp(tz, 47400, 1);
	assert(gold.mock_cur_state == 3);
	assert(gpu.mock_cur_state == 0);
	assert(silver.mock_cur_state == 0);
	assert(tz->passive > 0);

	/* 47.5 C -> GPU stage 1 (state 1 = 650 MHz); Gold stays 3, Silver 0 */
	step_zone_to_temp(tz, 47500, 1);
	step_zone_to_temp(tz, 48400, 1);
	assert(gold.mock_cur_state == 3);
	assert(gpu.mock_cur_state == 1);
	assert(silver.mock_cur_state == 0);

	/* 48.5 C -> Gold stage 2 (state 6 = 1708.8 MHz); Silver stays full! */
	step_zone_to_temp(tz, 48500, 1);
	step_zone_to_temp(tz, 48800, 1);
	step_zone_to_temp(tz, 49100, 1);
	step_zone_to_temp(tz, 49400, 1);
	assert(gold.mock_cur_state == 6);
	assert(gpu.mock_cur_state == 1);
	assert(silver.mock_cur_state == 0);

	/* 49.5 C -> Silver stage 1 (state 3 = 1516.8 MHz) & GPU stage 2 (2 = 565 MHz) */
	step_zone_to_temp(tz, 49500, 1);
	step_zone_to_temp(tz, 50000, 1);
	step_zone_to_temp(tz, 50500, 1);
	step_zone_to_temp(tz, 51400, 1);
	assert(gold.mock_cur_state == 6);
	assert(silver.mock_cur_state == 3);
	assert(gpu.mock_cur_state == 2);

	/* 51.5 C -> Stage 3 Emergency: Gold 8 (1267.2), Silver 5 (1248.0), GPU 3 (430) */
	step_zone_to_temp(tz, 51500, 1);
	step_zone_to_temp(tz, 52000, 1);
	step_zone_to_temp(tz, 52500, 1);
	assert(gold.mock_cur_state == 8);
	assert(silver.mock_cur_state == 5);
	assert(gpu.mock_cur_state == 3);

	/* Cooling hysteresis check: 48.6 C stays latched at Emergency */
	step_zone_to_temp(tz, 48600, 3);
	assert(gold.mock_cur_state == 8);
	assert(silver.mock_cur_state == 5);
	assert(gpu.mock_cur_state == 3);

	/* 48.5 C clears Trip 4 (emerg) AND Trip 3 (silver/gpu2) -> Gold=6, GPU=1, Silver->0 */
	step_zone_to_temp(tz, 48500, 1);
	step_zone_to_temp(tz, 48400, 1);
	step_zone_to_temp(tz, 48300, 1);
	step_zone_to_temp(tz, 48200, 1);
	step_zone_to_temp(tz, 48100, 1);
	assert(gold.mock_cur_state == 6);
	assert(gpu.mock_cur_state == 1);
	assert(silver.mock_cur_state == 0);

	/* 47.5 C clears Trip 2 (Gold stage 2) -> Gold steps back to 3 */
	step_zone_to_temp(tz, 47500, 1);
	step_zone_to_temp(tz, 47400, 1);
	step_zone_to_temp(tz, 47300, 1);
	step_zone_to_temp(tz, 47200, 1);
	assert(gold.mock_cur_state == 3);
	assert(gpu.mock_cur_state == 1);

	/* 46.5 C clears Trip 1 (GPU stage 1) -> GPU back to 0; Gold stays 3 */
	step_zone_to_temp(tz, 46500, 1);
	assert(gpu.mock_cur_state == 0);
	assert(gold.mock_cur_state == 3);

	/* 45.6 C holds Gold stage 1 */
	step_zone_to_temp(tz, 45600, 2);
	assert(gold.mock_cur_state == 3);

	/* 45.5 C clears Trip 0 -> Gold returns to 0 and tz->passive == 0 */
	step_zone_to_temp(tz, 45500, 1);
	step_zone_to_temp(tz, 45400, 1);
	step_zone_to_temp(tz, 45300, 1);
	step_zone_to_temp(tz, 45200, 1);
	assert(gold.mock_cur_state == 0);
	assert(gpu.mock_cur_state == 0);
	assert(silver.mock_cur_state == 0);
	assert(tz->passive == 0);

	/* get_temp error/invalid/negative/disabled handling */
	mock_usr_temp_rc = -EINVAL;
	assert(tz->ops->get_temp(tz, &temp) == -EAGAIN);
	mock_usr_temp_rc = 0;
	mock_usr_temp = THERMAL_TEMP_INVALID;
	assert(tz->ops->get_temp(tz, &temp) == -EAGAIN);
	mock_usr_temp = -5000;
	assert(tz->ops->get_temp(tz, &temp) == 0 && temp == -5000);
	tz->ops->set_mode(tz, THERMAL_DEVICE_DISABLED);
	assert(tz->ops->get_temp(tz, &temp) == 0 && temp == THERMAL_TEMP_INVALID);
	tz->ops->set_mode(tz, THERMAL_DEVICE_ENABLED);

	/* Bind failure mid-way rolls back earlier trips cleanly */
	mock_bind_call_count = 0;
	mock_bind_fail_on_call = 2;
	{
		struct thermal_cooling_device gold2;

		init_mock_cdev(&gold2, "thermal-cpufreq-7", &mock_dt_cpus[7], 13);
		assert(tz->ops->bind(tz, &gold2) == -ENOMEM);
		assert(gold2.thermal_instances.next == &gold2.thermal_instances);
	}
	mock_bind_fail_on_call = 0;
	assert(mock_dt_ref_delta == 0);

	reset_test_env();
}

static void test_charging_hysteresis_and_scaling(void)
{
	u8 st = 0;
	bool pause = false;
	unsigned long m;

	/* Exact 33W (max_state=16) table */
	assert(flow_chg_stage_to_level(0, 16) == 0);
	assert(flow_chg_stage_to_level(1, 16) == 6);
	assert(flow_chg_stage_to_level(2, 16) == 11);
	assert(flow_chg_stage_to_level(3, 16) == 13);
	assert(flow_chg_stage_to_level(4, 16) == 14);
	assert(flow_chg_stage_to_level(5, 16) == 16);

	/* Exact 18W (max_state=10) table */
	assert(flow_chg_stage_to_level(0, 10) == 0);
	assert(flow_chg_stage_to_level(1, 10) == 3);
	assert(flow_chg_stage_to_level(2, 10) == 4);
	assert(flow_chg_stage_to_level(3, 10) == 5);
	assert(flow_chg_stage_to_level(4, 10) == 7);
	assert(flow_chg_stage_to_level(5, 10) == 10);

	/* Generic max_state invariants including overflow guard at ULONG_MAX */
	assert(flow_chg_stage_to_level(5, 0) == 0);
	assert(flow_chg_stage_to_level(1, 1) == 0);
	assert(flow_chg_stage_to_level(4, 1) == 0);
	assert(flow_chg_stage_to_level(5, 1) == 1);
	assert(flow_chg_stage_to_level(4, ULONG_MAX) < ULONG_MAX);
	assert(flow_chg_stage_to_level(4, ULONG_MAX) >= 1);
	assert(flow_chg_stage_to_level(5, ULONG_MAX) == ULONG_MAX);
	for (m = 2; m <= 24; m++) {
		unsigned long prev = 0;
		u8 s;

		assert(flow_chg_stage_to_level(0, m) == 0);
		for (s = 1; s <= 4; s++) {
			unsigned long lvl = flow_chg_stage_to_level(s, m);

			assert(lvl >= 1 && lvl < m);
			assert(lvl >= prev);
			prev = lvl;
		}
		assert(flow_chg_stage_to_level(5, m) == m);
	}

	/* Rising and falling battery hysteresis boundaries */
	assert(flow_chg_update_stages(40400, true, 35000, true, &st, &pause) == 0);
	assert(flow_chg_update_stages(40500, true, 35000, true, &st, &pause) == 1);
	assert(flow_chg_update_stages(39600, true, 35000, true, &st, &pause) == 1);
	assert(flow_chg_update_stages(39500, true, 35000, true, &st, &pause) == 0);

	assert(flow_chg_update_stages(42000, true, 35000, true, &st, &pause) == 2);
	assert(flow_chg_update_stages(41100, true, 35000, true, &st, &pause) == 2);
	assert(flow_chg_update_stages(41000, true, 35000, true, &st, &pause) == 1);

	assert(flow_chg_update_stages(43500, true, 35000, true, &st, &pause) == 3);
	assert(flow_chg_update_stages(42600, true, 35000, true, &st, &pause) == 3);
	assert(flow_chg_update_stages(42500, true, 35000, true, &st, &pause) == 2);

	assert(flow_chg_update_stages(45000, true, 35000, true, &st, &pause) == 4);
	assert(flow_chg_update_stages(44100, true, 35000, true, &st, &pause) == 4);
	assert(flow_chg_update_stages(44000, true, 35000, true, &st, &pause) == 3);

	/* Battery pause (46.5 C) clears at 44.5 C -> lands on stage 4 (800 mA) */
	assert(flow_chg_update_stages(46500, true, 35000, true, &st, &pause) == 5);
	assert(flow_chg_update_stages(44600, true, 35000, true, &st, &pause) == 5);
	assert(flow_chg_update_stages(44500, true, 35000, true, &st, &pause) == 4);
	assert(flow_chg_update_stages(44000, true, 35000, true, &st, &pause) == 3);
	assert(flow_chg_update_stages(38000, true, 35000, true, &st, &pause) == 0);

	/* Immediate multi-stage jump up & down */
	assert(flow_chg_update_stages(47000, true, 35000, true, &st, &pause) == 5);
	assert(flow_chg_update_stages(35000, true, 35000, true, &st, &pause) == 0);

	/* PCB 50.0 C emergency pause independent of cool battery, clears at 47.0 C */
	assert(flow_chg_update_stages(37000, true, 49900, true, &st, &pause) == 0);
	assert(flow_chg_update_stages(37000, true, 50000, true, &st, &pause) == 5);
	assert(pause == true && st == 0);
	assert(flow_chg_update_stages(37000, true, 47100, true, &st, &pause) == 5);
	assert(flow_chg_update_stages(37000, true, 47000, true, &st, &pause) == 0);
	assert(pause == false);

	/* Combined: PCB keeps pause latched even after battery cools below 44.5 C */
	assert(flow_chg_update_stages(46500, true, 50200, true, &st, &pause) == 5);
	assert(flow_chg_update_stages(42500, true, 48000, true, &st, &pause) == 5);
	assert(st == 2 && pause == true);
	assert(flow_chg_update_stages(42500, true, 47000, true, &st, &pause) == 2);
	assert(pause == false);

	/* Transient sensor read errors preserve existing latch */
	assert(flow_chg_update_stages(0, false, 0, false, &st, &pause) == 2);
}

static void test_charging_arbitration_and_thermal_engine_coexistence(void)
{
	struct flow_chg_arb_state arb;
	unsigned long out = 999;

	/* 1. External thermal-engine sets stricter 14 via system_temp_level */
	memset(&arb, 0, sizeof(arb));
	assert(!flow_chg_arbitrate(&arb, 14, 0, 6, 16, &out));
	assert(!arb.owns_vote);
	assert(!flow_chg_arbitrate(&arb, 14, 0, 14, 16, &out));
	assert(!arb.owns_vote);

	/* Escalate above userspace 14 to emergency 16, then cleanly restore 14 */
	assert(flow_chg_arbitrate(&arb, 14, 0, 16, 16, &out));
	assert(out == 16 && arb.owns_vote && arb.saved_ext_lvl == 14);
	assert(flow_chg_arbitrate(&arb, 16, 0, 11, 16, &out));
	assert(out == 14 && !arb.owns_vote);

	/* 2. External sets stricter 14 via cooling_device cur_state (sysfs_req) */
	memset(&arb, 0, sizeof(arb));
	assert(!flow_chg_arbitrate(&arb, 14, 14, 11, 16, &out));
	assert(flow_chg_arbitrate(&arb, 14, 14, 16, 16, &out));
	assert(out == 16 && arb.owns_vote);
	assert(flow_chg_arbitrate(&arb, 16, 14, 0, 16, &out));
	assert(out == 14 && !arb.owns_vote);

	/* 3. We own 6, external escalates to 14 -> yield without overwriting */
	memset(&arb, 0, sizeof(arb));
	assert(flow_chg_arbitrate(&arb, 0, 0, 6, 16, &out));
	assert(out == 6 && arb.owns_vote);
	assert(!flow_chg_arbitrate(&arb, 14, 0, 6, 16, &out));
	assert(!arb.owns_vote);

	/* 4. We own 6, external lowers to 2 -> cooling to 0 must NOT clobber 2 */
	memset(&arb, 0, sizeof(arb));
	assert(flow_chg_arbitrate(&arb, 0, 0, 6, 16, &out));
	assert(out == 6 && arb.owns_vote);
	assert(!flow_chg_arbitrate(&arb, 2, 0, 0, 16, &out));
	assert(!arb.owns_vote);

	/* 5. Normal sole ownership lifecycle: 0 -> 6 -> 11 -> 16 -> 14 -> 0 */
	memset(&arb, 0, sizeof(arb));
	assert(!flow_chg_arbitrate(&arb, 0, 0, 0, 16, &out));
	assert(flow_chg_arbitrate(&arb, 0, 0, 6, 16, &out) && out == 6);
	assert(!flow_chg_arbitrate(&arb, 6, 0, 6, 16, &out));
	assert(flow_chg_arbitrate(&arb, 6, 0, 11, 16, &out) && out == 11);
	assert(flow_chg_arbitrate(&arb, 11, 0, 16, 16, &out) && out == 16);
	assert(flow_chg_arbitrate(&arb, 16, 0, 14, 16, &out) && out == 14);
	assert(flow_chg_arbitrate(&arb, 14, 0, 0, 16, &out) && out == 0);
	assert(!arb.owns_vote);
}

static void test_idle_silent_bypass_and_lifecycle(void)
{
	struct thermal_cooling_device batt, gold;
	struct thermal_zone_device *tz;
	struct flow_thermal_fallback *fb;
	struct msm_drm_notifier drm_ev;
	int blank;

	reset_test_env();
	init_mock_cdev(&gold, "thermal-cpufreq-6", &mock_dt_cpus[6], 13);
	init_mock_cdev(&batt, "battery", NULL, 16);
	mock_cdevs[0] = &gold;
	mock_cdevs[1] = &batt;
	mock_num_cdevs = 2;

	assert(flow_thermal_fallback_init() == 0);
	tz = mock_registered_skin_tz;
	fb = tz->devdata;
	mock_cancel_hook = assert_skin_tz_locked_on_cancel;

	/* 1. Screen ON, unplugged: skin polls, charging idle */
	assert(flow_chg_eval_once(fb) == false);
	assert(tz->polling_delay == FLOW_POLL_MS);
	assert(batt.mock_cur_state == 0);

	/* 2. Screen OFF, unplugged, cool (passive==0): 100% idle-silent */
	blank = MSM_DRM_BLANK_POWERDOWN;
	drm_ev.id = MSM_DRM_PRIMARY_DISPLAY;
	drm_ev.data = &blank;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(atomic_read(&fb->screen_on) == 0);
	assert(flow_chg_eval_once(fb) == false);
	assert(tz->polling_delay == 0);
	assert(tz->poll_queue.pending == false);

	/* Secondary display / EARLY blank ignored */
	blank = MSM_DRM_BLANK_UNBLANK;
	drm_ev.id = MSM_DRM_EXTERNAL_DISPLAY;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(atomic_read(&fb->screen_on) == 0);
	drm_ev.id = MSM_DRM_PRIMARY_DISPLAY;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EARLY_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(atomic_read(&fb->screen_on) == 0);

	/* 3. Screen OFF + plugged in: charging brake & skin polling activate */
	mock_usb_present = 1;
	mock_batt_status = POWER_SUPPLY_STATUS_CHARGING;
	assert(mock_user_set_charging_enabled(1) == 0);
	mock_batt_temp_decic = 466; /* 46.6 C -> PAUSE (lvl 16) */
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 16);
	assert(fb->arb.owns_vote == true);
	assert(!mock_hw_charging_enabled()); /* hw chg_disable cleared CHARGING_ENABLE_CMD_BIT */
	assert(mock_user_get_charging_enabled() == 1); /* USER_VOTER remains enabled */
	assert(tz->polling_delay == FLOW_POLL_MS);
	/* Re-evaluating while paused stays latched (zero oscillation!) */
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 16);
	assert(fb->arb.owns_vote == true);
	assert(!mock_hw_charging_enabled());

	/* 4. Flow-Engine Bypass Charging (input_suspend=1) yields cleanly */
	mock_input_suspend = 1;
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);
	assert(fb->arb.owns_vote == false);
	assert(mock_hw_charging_enabled());
	assert(tz->polling_delay == 0);

	/* Bypass disabled -> immediately re-engages protection */
	mock_input_suspend = 0;
	assert(mock_user_set_charging_enabled(1) == 0);
	mock_batt_temp_decic = 425; /* 42.5 C -> stage 2 (lvl 11) */
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 11);

	/* 4b. Real miatoll Flow-Engine Bypass Charging / 80% Charge Limit (battery/charging_enabled=0) */
	blank = MSM_DRM_BLANK_UNBLANK;
	drm_ev.id = MSM_DRM_PRIMARY_DISPLAY;
	drm_ev.data = &blank;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(mock_user_set_charging_enabled(0) == 0); /* Flow-Engine writes 0, input_suspend stays 0 */
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0); /* released usb_icl / fcc thermal vote cleanly */
	assert(mock_user_get_charging_enabled() == 0);
	assert(!mock_hw_charging_enabled()); /* NEVER re-enables charging during Bypass! */
	assert(fb->arb.owns_vote == false);
	assert(tz->polling_delay == FLOW_POLL_MS); /* screen ON -> skin CPU/GPU brake still active! */
	/* Even at hot gaming temps (45.5 C batt, 50.5 C PCB), charging brake stays dormant during Bypass */
	mock_batt_temp_decic = 455;
	mock_usr_temp = 50500;
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);
	assert(!mock_hw_charging_enabled());
	/* Flow-Engine turns Bypass OFF -> charging_enabled=1 -> immediately protects battery */
	mock_usr_temp = 35000;
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_hw_charging_enabled());
	mock_batt_temp_decic = 425;
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 11);

	/* 4c. Overnight 100% POWER_SUPPLY_STATUS_FULL while screen OFF -> 100% idle-silent */
	blank = MSM_DRM_BLANK_POWERDOWN;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	mock_batt_status = POWER_SUPPLY_STATUS_FULL;
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);
	assert(fb->arb.owns_vote == false);
	assert(tz->polling_delay == 0);
	assert(tz->poll_queue.pending == false);
	/* Recharge starts (status -> CHARGING) -> resumes monitoring */
	mock_batt_status = POWER_SUPPLY_STATUS_CHARGING;
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 11);

	/* 5. Transient set_cur_state failure on unplug retries bounded (max 3) */
	mock_usb_present = 0;
	batt.mock_set_rc = -EAGAIN;
	assert(flow_chg_eval_once(fb) == true);  /* retry 1 */
	assert(fb->arb.owns_vote == true && fb->release_retries == 1);
	assert(flow_chg_eval_once(fb) == true);  /* retry 2 */
	assert(fb->release_retries == 2);
	assert(flow_chg_eval_once(fb) == true);  /* retry 3 */
	assert(fb->release_retries == 3);
	assert(flow_chg_eval_once(fb) == false); /* stops looping! */

	/* Now recovery succeeds on next psy event */
	batt.mock_set_rc = 0;
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0 && fb->arb.owns_vote == false);

	/* 6. Screen OFF while HOT (tz->passive > 0): keeps passive polling */
	blank = MSM_DRM_BLANK_UNBLANK;
	drm_ev.id = MSM_DRM_PRIMARY_DISPLAY;
	drm_ev.data = &blank;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(flow_chg_eval_once(fb) == false);
	assert(tz->polling_delay == FLOW_POLL_MS);

	/* Rising temp steps Gold 0->1->2->3 (real step_wise behavior) */
	step_zone_to_temp(tz, 46600, 1);
	assert(gold.mock_cur_state == 1);
	step_zone_to_temp(tz, 46600, 2); /* STABLE holds state 1 */
	assert(gold.mock_cur_state == 1);
	step_zone_to_temp(tz, 46900, 1);
	step_zone_to_temp(tz, 47200, 1);
	assert(tz->passive > 0 && gold.mock_cur_state == 3);

	blank = MSM_DRM_BLANK_POWERDOWN;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(flow_chg_eval_once(fb) == false);
	assert(tz->polling_delay == 0);
	assert(tz->poll_queue.pending == true); /* still unwinding passive! */

	/* Once cooled below 45.5 C, passive hits 0 and polling stops completely */
	step_zone_to_temp(tz, 45500, 1);
	step_zone_to_temp(tz, 45400, 1);
	step_zone_to_temp(tz, 45300, 1);
	step_zone_to_temp(tz, 45200, 1);
	assert(gold.mock_cur_state == 0 && tz->passive == 0);
	assert(tz->poll_queue.pending == false);

	/* 7. Mode=DISABLED respected across screen ON & delay-store transitions */
	tz->ops->set_mode(tz, THERMAL_DEVICE_DISABLED);
	blank = MSM_DRM_BLANK_UNBLANK;
	assert(mock_registered_drm_nb->notifier_call(
		mock_registered_drm_nb, MSM_DRM_EVENT_BLANK, &drm_ev) == NOTIFY_OK);
	assert(flow_chg_eval_once(fb) == false);
	assert(tz->polling_delay == 0);
	mutex_lock(&tz->lock);
	tz->polling_delay = 3000;
	assert(tz->ops->set_polling_delay(tz, 3000) == 0);
	assert(tz->polling_delay == 0); /* disabled mode stays 0 */
	tz->passive_delay = 1500;
	assert(tz->ops->set_passive_delay(tz, 1500) == 0);
	assert(tz->passive_delay == 0);
	/* Negative signed overflow from u32 clamps to 0 */
	assert(tz->ops->set_polling_delay(tz, -500) == 0);
	assert(fb->base_polling_delay == 0 && tz->polling_delay == 0);
	assert(tz->ops->set_passive_delay(tz, -500) == 0);
	assert(fb->base_passive_delay == 0 && tz->passive_delay == 0);
	assert(tz->ops->set_polling_delay(tz, 3000) == 0);
	assert(tz->ops->set_passive_delay(tz, 1500) == 0);
	mutex_unlock(&tz->lock);
	tz->ops->set_mode(tz, THERMAL_DEVICE_ENABLED);
	assert(tz->polling_delay == 3000 && tz->passive_delay == 1500);

	/* 8. psy_nb filters relevant PSYs & avoids PPS burst storms on battery events */
	{
		struct power_supply_desc bms_desc = { .name = "bms" };
		struct power_supply bms_psy = { .desc = &bms_desc };
		int before_mod = mock_mod_work_calls;
		int before_q = mock_queue_work_calls;

		assert(mock_registered_psy_nb->notifier_call(
			mock_registered_psy_nb, PSY_EVENT_PROP_CHANGED, &bms_psy) == NOTIFY_OK);
		assert(mock_mod_work_calls == before_mod && mock_queue_work_calls == before_q);
		assert(mock_registered_psy_nb->notifier_call(
			mock_registered_psy_nb, 99, &mock_usb_psy) == NOTIFY_OK);
		assert(mock_mod_work_calls == before_mod && mock_queue_work_calls == before_q);

		/* Idle chg_work + battery event -> queues immediately */
		fb->chg_work.pending = false;
		fb->chg_work.delay = 0;
		assert(mock_registered_psy_nb->notifier_call(
			mock_registered_psy_nb, PSY_EVENT_PROP_CHANGED, &mock_batt_psy) == NOTIFY_OK);
		assert(mock_queue_work_calls == before_q + 1 && fb->chg_work.pending == true);
		assert(fb->chg_work.delay == 0);

		/* Already-armed 2s timer + battery PPS burst -> does NOT preempt timer */
		fb->chg_work.pending = true;
		fb->chg_work.delay = FLOW_POLL_MS;
		assert(mock_registered_psy_nb->notifier_call(
			mock_registered_psy_nb, PSY_EVENT_PROP_CHANGED, &mock_batt_psy) == NOTIFY_OK);
		assert(mock_mod_work_calls == before_mod);
		assert(fb->chg_work.delay == FLOW_POLL_MS);

		/* USB plug/unplug event DOES immediately preempt via mod_delayed_work(..., 0) */
		assert(mock_registered_psy_nb->notifier_call(
			mock_registered_psy_nb, PSY_EVENT_PROP_CHANGED, &mock_usb_psy) == NOTIFY_OK);
		assert(mock_mod_work_calls == before_mod + 1);
		assert(fb->chg_work.delay == 0);
	}

	/* Unplugged flow_chg_work_fn does not reschedule */
	fb->chg_work.pending = false;
	mock_usb_present = 0;
	mock_dc_present = 0;
	flow_chg_work_fn(&fb->chg_work.work);
	assert(fb->chg_work.pending == false);

	/* DC present + invalid battery temp preserves stage, valid triggers */
	mock_dc_present = 1;
	mock_batt_temp_decic = 436; /* 43.6 C -> stage 3 (lvl 13) */
	flow_chg_work_fn(&fb->chg_work.work);
	assert(fb->chg_work.pending == true);
	assert(batt.mock_cur_state == 13);
	mock_batt_temp_decic = -600; /* out-of-range open thermistor -> ignored */
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 13);
	mock_batt_temp_decic = 1600; /* out-of-range -> ignored */
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 13);
	mock_dc_present = 0;
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);

	/* 9. battery cdev unbind prevents UAF & stops useless polling when cdev absent */
	tz->ops->unbind(tz, &batt);
	mock_usb_present = 1;
	mock_batt_status = POWER_SUPPLY_STATUS_CHARGING;
	assert(mock_user_set_charging_enabled(1) == 0);
	mock_batt_temp_decic = 470;
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);

	/* 9b. battery cdev transient get_max_state error at bind still captures cdev & recovers */
	{
		struct thermal_cooling_device batt_late;

		init_mock_cdev(&batt_late, "battery", NULL, 16);
		batt_late.mock_get_max_rc = -ENODATA;
		assert(tz->ops->bind(tz, &batt_late) == 0);
		assert(fb->batt_cdev == &batt_late && fb->batt_cdev_max == 0);
		batt_late.mock_get_max_rc = 0;
		mock_usb_present = 1;
		mock_batt_temp_decic = 425;
		assert(flow_chg_eval_once(fb) == true);
		assert(fb->batt_cdev_max == 16 && batt_late.mock_cur_state == 11);
		tz->ops->unbind(tz, &batt_late);
	}

	/* 10. 18W (max_state=10) full end-to-end charging sweep + zero->lazy max_state */
	{
		struct thermal_cooling_device batt18;

		init_mock_cdev(&batt18, "battery", NULL, 0);
		assert(tz->ops->bind(tz, &batt18) == 0);
		batt18.mock_max_state = 10; /* becomes ready later */
		mock_usb_present = 1;
		mock_batt_status = POWER_SUPPLY_STATUS_CHARGING;
		assert(mock_user_set_charging_enabled(1) == 0);
		mock_usr_temp = 35000;

		mock_batt_temp_decic = 390;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 0);
		mock_batt_temp_decic = 405;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 3);
		mock_batt_temp_decic = 420;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 4);
		mock_batt_temp_decic = 435;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 5);
		mock_batt_temp_decic = 450;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 7);
		mock_batt_temp_decic = 465;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 10);
		assert(!mock_hw_charging_enabled()); /* paused at lvl max */
		assert(mock_user_get_charging_enabled() == 1);
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 10); /* stays latched */
		/* Cool down to 39.0 C -> returns cleanly to 0 and hardware re-enables */
		mock_batt_temp_decic = 390;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 0);
		assert(mock_hw_charging_enabled());
		/* PCB 50.0 C pause on 18W -> hits max_state 10 */
		mock_usr_temp = 50000;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 10);
		assert(!mock_hw_charging_enabled());
		mock_usr_temp = 47000;
		assert(flow_chg_eval_once(fb) == true && batt18.mock_cur_state == 0);
		assert(mock_hw_charging_enabled());
		tz->ops->unbind(tz, &batt18);
	}

	/* Verify zero refcount leaks */
	assert(mock_dt_ref_delta == 0);
	assert(mock_psy_ref_delta == 0);

	reset_test_env();
}

static void test_c1_c2_thermal_pause_flow_engine_coexistence(void)
{
	struct thermal_cooling_device batt;
	struct thermal_zone_device *tz;
	struct flow_thermal_fallback *fb;
	int changed_before;

	reset_test_env();
	init_mock_cdev(&batt, "battery", NULL, 16);
	mock_cdevs[0] = &batt;
	mock_num_cdevs = 1;
	assert(flow_thermal_fallback_init() == 0);
	tz = mock_registered_skin_tz;
	fb = tz->devdata;

	mock_usb_present = 1;
	mock_batt_status = POWER_SUPPLY_STATUS_CHARGING;
	mock_usr_temp = 36000;
	mock_batt_temp_decic = 466; /* 46.6 C -> thermal emergency pause */

	/* C1: thermal pause clears hardware bit AND disables 33W PPS CP while charging_enabled stays 1 */
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 16);
	assert(!mock_hw_charging_enabled());
	assert(!mock_hw_cp_switcher_en);
	assert(mock_user_get_charging_enabled() == 1);

	/* Flow-Engine (want_charge=1) sees charging_enabled==1 -> no write needed;
	 * even an explicit sysfs write of 1 MUST NOT override THERMAL_DAEMON_VOTER! */
	changed_before = mock_batt_psy_changed_calls;
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(!mock_hw_charging_enabled());
	assert(!mock_hw_cp_switcher_en);
	assert(mock_user_get_charging_enabled() == 1);
	assert(mock_batt_psy_changed_calls == changed_before); /* no redundant uevent */

	/* C2 (Flow-Engine Bypass / Charge Limit / Cooldown toggled ON mid-pause):
	 * Flow-Engine sees charging_enabled (1) != want_charge (0) and writes 0. */
	changed_before = mock_batt_psy_changed_calls;
	assert(mock_user_set_charging_enabled(0) == 0);
	assert(mock_batt_psy_changed_calls == changed_before + 1);
	assert(mock_user_get_charging_enabled() == 0);
	assert(!mock_hw_charging_enabled());
	assert(!mock_hw_cp_switcher_en);
	/* CP_DISABLE's USER_VOTER (owned by hvdcp_opti / CP_ENABLE) must NOT be clobbered! */
	assert(!is_client_vote_enabled(&mock_cp_disable_votable, USER_VOTER));
	assert(is_client_vote_enabled(&mock_cp_disable_votable, BATT_CHG_DISABLE_VOTER));

	/* flow_thermal_fallback sees charging_enabled==0 even while holding_pause,
	 * immediately drops lvl 16->0 (releasing usb_icl/fcc AND THERMAL_DAEMON_VOTER on CP),
	 * while USER_VOTER + BATT_CHG_DISABLE_VOTER keep BOTH main buck AND 33W PPS CP OFF! */
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);
	assert(fb->arb.owns_vote == false);
	assert(mock_user_get_charging_enabled() == 0);
	assert(!mock_hw_charging_enabled()); /* C2: NEVER resumes main charging! */
	assert(!mock_hw_cp_switcher_en);     /* C2 33W PPS: NEVER resumes Charge Pump! */

	/* Redundant write of 0 does not spam power_supply_changed */
	changed_before = mock_batt_psy_changed_calls;
	assert(mock_user_set_charging_enabled(0) == 0);
	assert(mock_batt_psy_changed_calls == changed_before);
	assert(!mock_hw_charging_enabled());
	assert(!mock_hw_cp_switcher_en);

	/* Turn Bypass OFF while battery is STILL at 46.6 C:
	 * Flow-Engine writes 1 -> power_supply_changed wakes fallback ->
	 * re-engages lvl 16 pause immediately! */
	changed_before = mock_batt_psy_changed_calls;
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_batt_psy_changed_calls == changed_before + 1);
	assert(mock_user_get_charging_enabled() == 1);
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 16);
	assert(!mock_hw_charging_enabled());
	assert(!mock_hw_cp_switcher_en);

	/* Cool down to 44.5 C -> drops to stage 4 (lvl 14), main & CP resume */
	mock_batt_temp_decic = 445;
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 14);
	assert(mock_hw_charging_enabled());
	assert(mock_hw_cp_switcher_en);

	/* Direct 33W PPS Bypass toggle ordering: CP disabled before main buck,
	 * and main buck enabled before CP re-enabled. */
	mock_chg_op_count = 0;
	assert(mock_user_set_charging_enabled(0) == 0);
	assert(!mock_hw_charging_enabled() && !mock_hw_cp_switcher_en);
	assert(mock_chg_op_count == 2 &&
	       mock_chg_op_log[0] == MOCK_OP_CP_DIS &&
	       mock_chg_op_log[1] == MOCK_OP_MAIN_DIS);

	mock_chg_op_count = 0;
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_hw_charging_enabled() && mock_hw_cp_switcher_en);
	assert(mock_chg_op_count == 2 &&
	       mock_chg_op_log[0] == MOCK_OP_MAIN_EN &&
	       mock_chg_op_log[1] == MOCK_OP_CP_EN);

	/* smb1398 -EAGAIN (suspend/early probe) on CP_DISABLE must NOT fail charging_enabled */
	mock_cp_vote_rc = -EAGAIN;
	assert(mock_user_set_charging_enabled(0) == 0);
	assert(!mock_hw_charging_enabled());
	assert(is_client_vote_enabled(&mock_cp_disable_votable, BATT_CHG_DISABLE_VOTER));
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_hw_charging_enabled());
	assert(!is_client_vote_enabled(&mock_cp_disable_votable, BATT_CHG_DISABLE_VOTER));
	mock_cp_vote_rc = 0;
	/* Resync mock_hw_cp_switcher_en after -EAGAIN suppressed callback */
	assert(mock_cp_disable_vote_cb(&mock_cp_disable_votable, &mock_chg, 0, NULL) == 0);
	assert(mock_hw_cp_switcher_en);

	/* C2 with PCB 50.0 C pause + external thermal-engine holding lvl 16:
	 * user writes 0 mid-pause, then external drops lvl 16->0 -> stays disabled */
	mock_batt_temp_decic = 380;
	mock_usr_temp = 50200;
	assert(flow_chg_eval_once(fb) == true);
	assert(batt.mock_cur_state == 16);
	assert(!mock_hw_charging_enabled());
	assert(mock_user_set_charging_enabled(0) == 0);
	/* Even if external daemon releases THERMAL_DAEMON_VOTER directly */
	assert(vote(mock_chg.chg_disable_votable, THERMAL_DAEMON_VOTER, false, 0) == 0);
	assert(!mock_hw_charging_enabled());
	assert(flow_chg_eval_once(fb) == false);
	assert(batt.mock_cur_state == 0);
	assert(!mock_hw_charging_enabled());
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_hw_charging_enabled());

	/* JEITA hardware protection cannot be bypassed by charging_enabled=1,
	 * and releasing JEITA while USER_VOTER=true keeps hardware disabled */
	assert(vote(mock_chg.chg_disable_votable, JEITA_ARB_VOTER, true, 0) == 0);
	assert(!mock_hw_charging_enabled());
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(!mock_hw_charging_enabled());
	assert(mock_user_set_charging_enabled(0) == 0);
	assert(vote(mock_chg.chg_disable_votable, JEITA_ARB_VOTER, false, 0) == 0);
	assert(!mock_hw_charging_enabled());
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_hw_charging_enabled());

	/* Boundary/error checks: invalid values, NULL votable, I2C write failure */
	changed_before = mock_batt_psy_changed_calls;
	assert(mock_user_set_charging_enabled(2) == -EINVAL);
	assert(mock_user_set_charging_enabled(-1) == -EINVAL);
	assert(mock_batt_psy_changed_calls == changed_before);
	assert(mock_hw_charging_enabled());

	mock_hw_write_rc = -EIO;
	assert(mock_user_set_charging_enabled(0) == -EIO);
	assert(mock_batt_psy_changed_calls == changed_before);
	/* Failed disable rolled back BATT_CHG_DISABLE_VOTER on CP_DISABLE */
	assert(!is_client_vote_enabled(&mock_cp_disable_votable, BATT_CHG_DISABLE_VOTER));
	assert(mock_hw_cp_switcher_en);
	mock_hw_write_rc = 0;
	assert(mock_user_set_charging_enabled(1) == 0);

	/* 18W device without CP_DISABLE votable (find_votable returns NULL) */
	mock_cp_present = false;
	mock_chg.cp_disable_votable = NULL;
	assert(mock_user_set_charging_enabled(0) == 0);
	assert(!mock_hw_charging_enabled() && mock_chg.cp_disable_votable == NULL);
	assert(mock_user_set_charging_enabled(1) == 0);
	assert(mock_hw_charging_enabled());

	{
		struct smb_charger no_votable = { 0 };
		union power_supply_propval v = { 1 };

		assert(smblib_get_prop_battery_charging_enabled(&no_votable, &v) == -EINVAL);
		assert(smblib_set_prop_battery_charging_enabled(&no_votable, &v) == -EINVAL);
	}

	assert(mock_dt_ref_delta == 0);
	assert(mock_psy_ref_delta == 0);
	reset_test_env();
}

int main(void)
{
	test_dt_gate_and_of_thermal_calibration();
	test_skin_limits_and_cdev_classification();
	test_skin_stepwise_full_sweep_and_rollback();
	test_charging_hysteresis_and_scaling();
	test_charging_arbitration_and_thermal_engine_coexistence();
	test_idle_silent_bypass_and_lifecycle();
	test_c1_c2_thermal_pause_flow_engine_coexistence();
	printf("flow_thermal_fallback + smb5 C1/C2 extracted-code tests: DT gate, of-thermal calibration, "
	       "step_wise +1.5C skin sweep (Gold/GPU/Silver), 33W/18W/generic charging brake, "
	       "thermal-engine arbitration, Flow-Engine bypass/C1/C2 votable coexistence, and idle-silent Deep Sleep passed\n");
	return 0;
}
