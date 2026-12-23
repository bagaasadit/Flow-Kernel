// SPDX-License-Identifier: GPL-2.0
/*
 * Flow Kernel Zero-DTB thermal fallback for atoll/miatoll ROMs whose stock DTB
 * disables or omits /thermal-zones/quiet-therm-step (e.g. Infinity-X v4.3,
 * Official LineageOS 22.2).
 *
 * Activates automatically ONLY when DT quiet-therm-step is disabled/absent AND
 * quiet-therm-usr is present. Stays completely dormant on ROMs whose stock DTB
 * already enables quiet-therm-step (where of-thermal.c calibrates DT trips).
 *
 * Provides two decoupled thermal protections (+1.5 C tuned Flow profile):
 *  1. CPU/GPU skin brake ("quiet-therm-step", step_wise governor) reading PCB
 *     temperature from quiet-therm-usr and binding thermal-cpufreq-* &
 *     thermal-devfreq-0 cooling devices.
 *  2. Charging thermal brake acting on the "battery" cooling device from
 *     battery temperature (+ 50.0 C PCB emergency pause), active only while
 *     charging, dynamically scaled for 33W (max_state=16), 18W (max_state=10),
 *     and generic variants, without fighting stricter userspace levels.
 *
 * Zero Deep Sleep wakeup regressions: no wake IRQs, no wakeup sources,
 * deferrable freezable workqueues only, idle-silent when screen off and not
 * charging.
 */

#define pr_fmt(fmt) "flow_thermal: " fmt

#include <linux/atomic.h>
#include <linux/bitops.h>
#include <linux/cpumask.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/smp.h>
#include <linux/string.h>
#include <linux/thermal.h>
#include <linux/workqueue.h>

#if IS_BUILTIN(CONFIG_DRM_MSM)
#include <linux/msm_drm_notify.h>
#endif

#define FLOW_POLL_MS			2000

/* CPU/GPU skin trips (milli-Celsius) on quiet-therm-step (+1.5 C profile) */
#define FLOW_SKIN_TRIP_GOLD0		0
#define FLOW_SKIN_TRIP_GPU0		1
#define FLOW_SKIN_TRIP_GOLD1		2
#define FLOW_SKIN_TRIP_SILVER_GPU1	3
#define FLOW_SKIN_TRIP_EMERG		4
#define FLOW_SKIN_NUM_TRIPS		5
#define FLOW_SKIN_TRIP_MASK		((1 << FLOW_SKIN_NUM_TRIPS) - 1)

/* Relative state offsets from max_state (matching atoll-thermal.dtsi) */
#define FLOW_GOLD_STAGE1_OFF		10	/* 1996.8 MHz on 13-OPP Gold */
#define FLOW_GOLD_STAGE2_OFF		7	/* 1708.8 MHz on 13-OPP Gold */
#define FLOW_GOLD_STAGE3_OFF		5	/* 1267.2 MHz on 13-OPP Gold */
#define FLOW_SILVER_STAGE1_OFF		7	/* 1516.8 MHz on 10-OPP Silver */
#define FLOW_SILVER_STAGE2_OFF		5	/* 1248.0 MHz on 10-OPP Silver */
#define FLOW_GPU_STAGE1_OFF		4	/* 650 MHz on 6-OPP GPU */
#define FLOW_GPU_STAGE2_OFF		3	/* 565 MHz on 6-OPP GPU */
#define FLOW_GPU_STAGE3_OFF		2	/* 430 MHz on 6-OPP GPU */

/* Charging brake thresholds (milli-Celsius, +1.5 C profile) */
#define FLOW_CHG_STAGE_NONE		0
#define FLOW_CHG_STAGE_PAUSE		5
#define FLOW_CHG_NUM_BATT_STAGES	5
#define FLOW_CHG_PCB_PAUSE_MC		50000	/* 50.0 C */
#define FLOW_CHG_PCB_CLEAR_MC		47000	/* 47.0 C */
#define FLOW_CHG_RELEASE_MAX_RETRIES	3
#define FLOW_BATT_TEMP_MIN_DECIC	(-500)	/* -50.0 C sanity bound */
#define FLOW_BATT_TEMP_MAX_DECIC	1500	/* 150.0 C sanity bound */

enum flow_cdev_role {
	FLOW_CDEV_OTHER = 0,
	FLOW_CDEV_SILVER,
	FLOW_CDEV_GOLD,
	FLOW_CDEV_GPU,
	FLOW_CDEV_BATTERY,
};

struct flow_skin_trip {
	int temperature;
	int hysteresis;
	enum thermal_trip_type type;
};

struct flow_chg_trip {
	int trip_mc;
	int clear_mc;
};

struct flow_chg_arb_state {
	bool owns_vote;
	unsigned long our_lvl;
	unsigned long saved_ext_lvl;
};

struct flow_thermal_fallback {
	struct thermal_zone_device *usr_tz;
	struct thermal_zone_device *skin_tz;
	struct thermal_zone_device_ops skin_ops;
	struct thermal_zone_params skin_tzp;
	struct flow_skin_trip trips[FLOW_SKIN_NUM_TRIPS];

	enum thermal_device_mode mode;
	int base_polling_delay;
	int base_passive_delay;
	bool skin_active;

	atomic_t screen_on;
	bool initialized;

	/* Protects batt_cdev, batt_cdev_max, batt_stage, pcb_pause, arb */
	struct mutex lock;
	struct thermal_cooling_device *batt_cdev;
	unsigned long batt_cdev_max;
	u8 batt_stage;
	bool pcb_pause;
	u8 release_retries;
	struct flow_chg_arb_state arb;

	struct delayed_work chg_work;
	struct notifier_block psy_nb;
#if IS_BUILTIN(CONFIG_DRM_MSM)
	struct notifier_block drm_nb;
#endif
};

static const struct flow_skin_trip flow_skin_trips_default[FLOW_SKIN_NUM_TRIPS] = {
	[FLOW_SKIN_TRIP_GOLD0] = {
		.temperature = 46500,	/* clear 45.5 C */
		.hysteresis  = 1000,
		.type        = THERMAL_TRIP_PASSIVE,
	},
	[FLOW_SKIN_TRIP_GPU0] = {
		.temperature = 47500,	/* clear 46.5 C */
		.hysteresis  = 1000,
		.type        = THERMAL_TRIP_PASSIVE,
	},
	[FLOW_SKIN_TRIP_GOLD1] = {
		.temperature = 48500,	/* clear 47.5 C */
		.hysteresis  = 1000,
		.type        = THERMAL_TRIP_PASSIVE,
	},
	[FLOW_SKIN_TRIP_SILVER_GPU1] = {
		.temperature = 49500,	/* clear 48.5 C */
		.hysteresis  = 1000,
		.type        = THERMAL_TRIP_PASSIVE,
	},
	[FLOW_SKIN_TRIP_EMERG] = {
		.temperature = 51500,	/* clear 48.5 C */
		.hysteresis  = 3000,
		.type        = THERMAL_TRIP_PASSIVE,
	},
};

static const struct flow_chg_trip flow_chg_batt_trips[FLOW_CHG_NUM_BATT_STAGES] = {
	{ .trip_mc = 40500, .clear_mc = 39500 }, /* Stage 1: 40.5 C / clear 39.5 C */
	{ .trip_mc = 42000, .clear_mc = 41000 }, /* Stage 2: 42.0 C / clear 41.0 C */
	{ .trip_mc = 43500, .clear_mc = 42500 }, /* Stage 3: 43.5 C / clear 42.5 C */
	{ .trip_mc = 45000, .clear_mc = 44000 }, /* Stage 4: 45.0 C / clear 44.0 C */
	{ .trip_mc = 46500, .clear_mc = 44500 }, /* Stage 5: 46.5 C / clear 44.5 C (PAUSE) */
};

/* 33W (joyeuse/excalibur, max_state=16) and 18W (curtana/gram, max_state=10) */
static const unsigned long flow_chg_lvl_33w[FLOW_CHG_STAGE_PAUSE + 1] = {
	0, 6, 11, 13, 14, 16
};

static const unsigned long flow_chg_lvl_18w[FLOW_CHG_STAGE_PAUSE + 1] = {
	0, 3, 4, 5, 7, 10
};

static unsigned long flow_offset_state(unsigned long max_state,
				       unsigned long offset)
{
	return max_state > offset ? max_state - offset : 0;
}

static bool flow_skin_compute_limits(enum flow_cdev_role role,
				     unsigned long max_state,
				     unsigned int stage,
				     unsigned long *lower,
				     unsigned long *upper)
{
	unsigned long lo = 0, hi = 0;

	if (!lower || !upper || max_state == 0)
		return false;

	switch (role) {
	case FLOW_CDEV_GOLD:
		if (stage == 0) {
			lo = 0;
			hi = flow_offset_state(max_state, FLOW_GOLD_STAGE1_OFF);
		} else if (stage == 1) {
			lo = flow_offset_state(max_state, FLOW_GOLD_STAGE1_OFF);
			hi = flow_offset_state(max_state, FLOW_GOLD_STAGE2_OFF);
		} else if (stage == 2) {
			lo = flow_offset_state(max_state, FLOW_GOLD_STAGE2_OFF);
			hi = flow_offset_state(max_state, FLOW_GOLD_STAGE3_OFF);
		} else {
			return false;
		}
		/* Never allow skin throttling to reach core-isolation max_state */
		if (hi >= max_state)
			hi = max_state - 1;
		break;

	case FLOW_CDEV_SILVER:
		if (stage == 0) {
			lo = 0;
			hi = flow_offset_state(max_state, FLOW_SILVER_STAGE1_OFF);
		} else if (stage == 1) {
			lo = flow_offset_state(max_state, FLOW_SILVER_STAGE1_OFF);
			hi = flow_offset_state(max_state, FLOW_SILVER_STAGE2_OFF);
		} else {
			return false;
		}
		if (hi >= max_state)
			hi = max_state - 1;
		break;

	case FLOW_CDEV_GPU:
		if (stage == 0) {
			lo = flow_offset_state(max_state, FLOW_GPU_STAGE1_OFF);
			hi = lo;
		} else if (stage == 1) {
			lo = flow_offset_state(max_state, FLOW_GPU_STAGE2_OFF);
			hi = lo;
		} else if (stage == 2) {
			lo = flow_offset_state(max_state, FLOW_GPU_STAGE3_OFF);
			hi = lo;
		} else {
			return false;
		}
		if (hi > max_state)
			hi = max_state;
		break;

	default:
		return false;
	}

	if (hi == 0)
		return false;
	if (lo > hi)
		lo = hi;

	*lower = lo;
	*upper = hi;
	return true;
}

static u8 flow_chg_update_stages(int batt_temp_mc, bool batt_valid,
				 int pcb_temp_mc, bool pcb_valid,
				 u8 *batt_stage, bool *pcb_pause)
{
	u8 st = *batt_stage;
	bool pause = *pcb_pause;

	if (st > FLOW_CHG_NUM_BATT_STAGES)
		st = FLOW_CHG_NUM_BATT_STAGES;

	if (batt_valid) {
		while (st < FLOW_CHG_NUM_BATT_STAGES &&
		       batt_temp_mc >= flow_chg_batt_trips[st].trip_mc)
			st++;
		while (st > 0 &&
		       batt_temp_mc <= flow_chg_batt_trips[st - 1].clear_mc)
			st--;
	}

	if (pcb_valid) {
		if (!pause && pcb_temp_mc >= FLOW_CHG_PCB_PAUSE_MC)
			pause = true;
		else if (pause && pcb_temp_mc <= FLOW_CHG_PCB_CLEAR_MC)
			pause = false;
	}

	*batt_stage = st;
	*pcb_pause = pause;

	return pause ? FLOW_CHG_STAGE_PAUSE : st;
}

static unsigned long flow_chg_stage_to_level(u8 stage, unsigned long max_state)
{
	unsigned long scaled;

	if (max_state == 0 || stage == FLOW_CHG_STAGE_NONE)
		return 0;

	if (stage >= FLOW_CHG_STAGE_PAUSE)
		return max_state;

	if (max_state == 16)
		return flow_chg_lvl_33w[stage];

	if (max_state == 10)
		return flow_chg_lvl_18w[stage];

	if (max_state == 1)
		return 0;

	if (max_state > (ULONG_MAX - 8UL) / 16UL)
		scaled = (max_state / 16UL) * flow_chg_lvl_33w[stage];
	else
		scaled = DIV_ROUND_CLOSEST(flow_chg_lvl_33w[stage] * max_state,
					   16UL);
	if (scaled < 1)
		scaled = 1;
	if (scaled >= max_state)
		scaled = max_state - 1;

	return scaled;
}

/*
 * Arbitrate desired charging brake level against live hardware state and
 * thermal sysfs request without fighting a stricter userspace thermal-engine.
 *
 * Returns true when caller should write *out_lvl via cdev->ops->set_cur_state.
 * Caller commits *st only after set_cur_state() succeeds.
 */
static bool flow_chg_arbitrate(struct flow_chg_arb_state *st,
			       unsigned long cur,
			       unsigned long sysfs_req,
			       unsigned long desired,
			       unsigned long max_state,
			       unsigned long *out_lvl)
{
	unsigned long ext_floor, target;

	if (!st || !out_lvl || max_state == 0) {
		if (st) {
			st->owns_vote = false;
			st->our_lvl = 0;
			st->saved_ext_lvl = 0;
		}
		return false;
	}

	if (cur > max_state)
		cur = max_state;
	if (sysfs_req > max_state)
		sysfs_req = max_state;
	if (desired > max_state)
		desired = max_state;

	if (!st->owns_vote) {
		ext_floor = max(cur, sysfs_req);
		if (desired == 0 || desired <= ext_floor)
			return false;

		st->saved_ext_lvl = ext_floor;
		st->our_lvl = desired;
		st->owns_vote = true;
		*out_lvl = desired;
		return true;
	}

	/* Detect external writes to system_temp_level or cur_state */
	if (cur != st->our_lvl) {
		ext_floor = max(cur, sysfs_req);
		if (desired == 0 || desired <= ext_floor) {
			st->owns_vote = false;
			st->our_lvl = 0;
			st->saved_ext_lvl = 0;
			return false;
		}
		st->saved_ext_lvl = ext_floor;
		st->our_lvl = desired;
		*out_lvl = desired;
		return true;
	}

	ext_floor = max(st->saved_ext_lvl, sysfs_req);
	if (desired == 0) {
		st->owns_vote = false;
		st->our_lvl = 0;
		st->saved_ext_lvl = 0;
		if (ext_floor != cur) {
			*out_lvl = ext_floor;
			return true;
		}
		return false;
	}

	target = max(desired, ext_floor);
	if (desired < ext_floor) {
		st->owns_vote = false;
		st->our_lvl = 0;
		st->saved_ext_lvl = 0;
		if (target != cur) {
			*out_lvl = target;
			return true;
		}
		return false;
	}

	st->our_lvl = target;
	if (target != cur) {
		*out_lvl = target;
		return true;
	}
	return false;
}

static enum flow_cdev_role
flow_classify_cdev(const struct thermal_cooling_device *cdev)
{
	int cpu;

	if (!cdev || !cdev->type[0])
		return FLOW_CDEV_OTHER;

	if (!strcmp(cdev->type, "battery"))
		return FLOW_CDEV_BATTERY;

	if (cdev->np) {
		if (of_device_is_compatible(cdev->np, "qcom,kgsl-3d0") ||
		    of_device_is_compatible(cdev->np, "qcom,kgsl-3d"))
			return FLOW_CDEV_GPU;
	} else if (!strcmp(cdev->type, "thermal-devfreq-0")) {
		return FLOW_CDEV_GPU;
	}

	if (!strncmp(cdev->type, "thermal-cpufreq-", 16)) {
		if (cdev->np) {
			for_each_possible_cpu(cpu) {
				struct device_node *cpu_np;

				cpu_np = of_cpu_device_node_get(cpu);
				if (!cpu_np)
					continue;
				if (cpu_np == cdev->np) {
					of_node_put(cpu_np);
					return cpu >= 6 ? FLOW_CDEV_GOLD :
							  FLOW_CDEV_SILVER;
				}
				of_node_put(cpu_np);
			}
			return FLOW_CDEV_OTHER;
		}

		if (!kstrtoint(cdev->type + 16, 10, &cpu) && cpu >= 0) {
			if (cpu <= 5)
				return FLOW_CDEV_SILVER;
			if (cpu <= 7)
				return FLOW_CDEV_GOLD;
		}
	}

	return FLOW_CDEV_OTHER;
}

static int flow_skin_bind(struct thermal_zone_device *tz,
			  struct thermal_cooling_device *cdev)
{
	static const int gold_trips[3] = {
		FLOW_SKIN_TRIP_GOLD0,
		FLOW_SKIN_TRIP_GOLD1,
		FLOW_SKIN_TRIP_EMERG,
	};
	static const int silver_trips[2] = {
		FLOW_SKIN_TRIP_SILVER_GPU1,
		FLOW_SKIN_TRIP_EMERG,
	};
	static const int gpu_trips[3] = {
		FLOW_SKIN_TRIP_GPU0,
		FLOW_SKIN_TRIP_SILVER_GPU1,
		FLOW_SKIN_TRIP_EMERG,
	};
	struct flow_thermal_fallback *fb = tz->devdata;
	enum flow_cdev_role role;
	const int *trips = NULL;
	unsigned int nstages = 0, i, bound_mask = 0;
	unsigned long max_state = 0;
	int ret;

	if (!fb || !cdev || !cdev->ops || !cdev->ops->get_max_state)
		return 0;

	role = flow_classify_cdev(cdev);
	if (role == FLOW_CDEV_OTHER)
		return 0;

	ret = cdev->ops->get_max_state(cdev, &max_state);
	if (ret) {
		pr_warn("failed to read max_state for %s: %d\n",
			cdev->type, ret);
		if (role != FLOW_CDEV_BATTERY)
			return ret;
		max_state = 0;
	}

	if (role == FLOW_CDEV_BATTERY) {
		mutex_lock(&fb->lock);
		fb->batt_cdev = cdev;
		fb->batt_cdev_max = max_state;
		mutex_unlock(&fb->lock);

		pr_info("captured battery cooling device (max_state=%lu)\n",
			max_state);
		if (READ_ONCE(fb->initialized))
			mod_delayed_work(system_freezable_power_efficient_wq,
					 &fb->chg_work, 0);
		return 0;
	}

	if (role == FLOW_CDEV_GOLD) {
		trips = gold_trips;
		nstages = ARRAY_SIZE(gold_trips);
	} else if (role == FLOW_CDEV_SILVER) {
		trips = silver_trips;
		nstages = ARRAY_SIZE(silver_trips);
	} else if (role == FLOW_CDEV_GPU) {
		trips = gpu_trips;
		nstages = ARRAY_SIZE(gpu_trips);
	}

	for (i = 0; i < nstages; i++) {
		unsigned long lo = 0, hi = 0;

		if (!flow_skin_compute_limits(role, max_state, i, &lo, &hi))
			continue;

		ret = thermal_zone_bind_cooling_device(tz, trips[i], cdev,
						       hi, lo,
						       THERMAL_WEIGHT_DEFAULT);
		if (ret) {
			unsigned int j;

			for (j = 0; j < i; j++) {
				if (bound_mask & BIT(j))
					thermal_zone_unbind_cooling_device(
						tz, trips[j], cdev);
			}
			return ret;
		}
		bound_mask |= BIT(i);
	}

	return 0;
}

static int flow_skin_unbind(struct thermal_zone_device *tz,
			    struct thermal_cooling_device *cdev)
{
	static const int gold_trips[3] = {
		FLOW_SKIN_TRIP_GOLD0,
		FLOW_SKIN_TRIP_GOLD1,
		FLOW_SKIN_TRIP_EMERG,
	};
	static const int silver_trips[2] = {
		FLOW_SKIN_TRIP_SILVER_GPU1,
		FLOW_SKIN_TRIP_EMERG,
	};
	static const int gpu_trips[3] = {
		FLOW_SKIN_TRIP_GPU0,
		FLOW_SKIN_TRIP_SILVER_GPU1,
		FLOW_SKIN_TRIP_EMERG,
	};
	struct flow_thermal_fallback *fb = tz->devdata;
	enum flow_cdev_role role;
	const int *trips = NULL;
	unsigned int nstages = 0, i;

	if (!fb || !cdev)
		return 0;

	role = flow_classify_cdev(cdev);
	if (role == FLOW_CDEV_BATTERY) {
		mutex_lock(&fb->lock);
		if (fb->batt_cdev == cdev) {
			fb->batt_cdev = NULL;
			fb->batt_cdev_max = 0;
			fb->release_retries = 0;
			fb->arb.owns_vote = false;
			fb->arb.our_lvl = 0;
			fb->arb.saved_ext_lvl = 0;
		}
		mutex_unlock(&fb->lock);
		return 0;
	}

	if (role == FLOW_CDEV_GOLD) {
		trips = gold_trips;
		nstages = ARRAY_SIZE(gold_trips);
	} else if (role == FLOW_CDEV_SILVER) {
		trips = silver_trips;
		nstages = ARRAY_SIZE(silver_trips);
	} else if (role == FLOW_CDEV_GPU) {
		trips = gpu_trips;
		nstages = ARRAY_SIZE(gpu_trips);
	} else {
		return 0;
	}

	for (i = 0; i < nstages; i++)
		thermal_zone_unbind_cooling_device(tz, trips[i], cdev);

	return 0;
}

static int flow_skin_get_temp(struct thermal_zone_device *tz, int *temp)
{
	struct flow_thermal_fallback *fb = tz->devdata;
	int ret, t = 0;

	if (!fb || !fb->usr_tz)
		return -EINVAL;

	if (READ_ONCE(fb->mode) == THERMAL_DEVICE_DISABLED) {
		*temp = THERMAL_TEMP_INVALID;
		return 0;
	}

	ret = thermal_zone_get_temp(fb->usr_tz, &t);
	if (ret)
		return -EAGAIN;

	if (t <= THERMAL_TEMP_INVALID || t >= THERMAL_TEMP_INVALID_LOW)
		return -EAGAIN;

	*temp = t;
	return 0;
}

static int flow_skin_get_mode(struct thermal_zone_device *tz,
			      enum thermal_device_mode *mode)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	*mode = READ_ONCE(fb->mode);
	return 0;
}

static int flow_skin_set_mode(struct thermal_zone_device *tz,
			      enum thermal_device_mode mode)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	mutex_lock(&tz->lock);
	WRITE_ONCE(fb->mode, mode);
	if (mode == THERMAL_DEVICE_ENABLED) {
		tz->polling_delay = fb->skin_active ? fb->base_polling_delay : 0;
		tz->passive_delay = fb->base_passive_delay;
	} else {
		tz->polling_delay = 0;
		tz->passive_delay = 0;
	}
	mutex_unlock(&tz->lock);

	thermal_zone_device_update(tz, THERMAL_EVENT_UNSPECIFIED);
	return 0;
}

static int flow_skin_get_trip_type(struct thermal_zone_device *tz, int trip,
				   enum thermal_trip_type *type)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (trip < 0 || trip >= FLOW_SKIN_NUM_TRIPS)
		return -EDOM;

	*type = READ_ONCE(fb->trips[trip].type);
	return 0;
}

static int flow_skin_get_trip_temp(struct thermal_zone_device *tz, int trip,
				   int *temp)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (trip < 0 || trip >= FLOW_SKIN_NUM_TRIPS)
		return -EDOM;

	*temp = READ_ONCE(fb->trips[trip].temperature);
	return 0;
}

static int flow_skin_set_trip_temp(struct thermal_zone_device *tz, int trip,
				   int temp)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (trip < 0 || trip >= FLOW_SKIN_NUM_TRIPS)
		return -EDOM;

	mutex_lock(&tz->lock);
	WRITE_ONCE(fb->trips[trip].temperature, temp);
	mutex_unlock(&tz->lock);
	return 0;
}

static int flow_skin_get_trip_hyst(struct thermal_zone_device *tz, int trip,
				   int *hyst)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (trip < 0 || trip >= FLOW_SKIN_NUM_TRIPS)
		return -EDOM;

	*hyst = READ_ONCE(fb->trips[trip].hysteresis);
	return 0;
}

static int flow_skin_set_trip_hyst(struct thermal_zone_device *tz, int trip,
				   int hyst)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (trip < 0 || trip >= FLOW_SKIN_NUM_TRIPS)
		return -EDOM;
	if (hyst < 0)
		return -EINVAL;

	mutex_lock(&tz->lock);
	WRITE_ONCE(fb->trips[trip].hysteresis, hyst);
	mutex_unlock(&tz->lock);
	return 0;
}

static bool flow_skin_is_wakeable(struct thermal_zone_device *tz)
{
	/*
	 * Ignore post-suspend thermal_pm_notify re-evaluation (no hardware
	 * wake IRQ is registered; avoids spurious VADC reads on brief wakes
	 * and avoids thermal_zone_device_init() passive-count drift).
	 */
	return true;
}

/* Called with tz->lock held by thermal_sysfs.c polling_delay_store */
static int flow_skin_set_polling_delay(struct thermal_zone_device *tz,
				       int delay)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (delay < 0)
		delay = 0;
	fb->base_polling_delay = delay;
	if (READ_ONCE(fb->mode) != THERMAL_DEVICE_ENABLED || !fb->skin_active)
		tz->polling_delay = 0;
	else
		tz->polling_delay = delay;
	return 0;
}

/* Called with tz->lock held by thermal_sysfs.c passive_delay_store */
static int flow_skin_set_passive_delay(struct thermal_zone_device *tz,
				       int delay)
{
	struct flow_thermal_fallback *fb = tz->devdata;

	if (delay < 0)
		delay = 0;
	fb->base_passive_delay = delay;
	if (READ_ONCE(fb->mode) != THERMAL_DEVICE_ENABLED)
		tz->passive_delay = 0;
	else
		tz->passive_delay = delay;
	return 0;
}

static void flow_sync_skin_polling(struct flow_thermal_fallback *fb,
				   bool active)
{
	struct thermal_zone_device *tz = fb->skin_tz;
	bool need_update = false;
	int desired_poll;

	if (!tz)
		return;

	mutex_lock(&tz->lock);
	fb->skin_active = active;
	if (READ_ONCE(fb->mode) == THERMAL_DEVICE_ENABLED) {
		desired_poll = active ? fb->base_polling_delay : 0;
		if (tz->polling_delay != desired_poll) {
			tz->polling_delay = desired_poll;
			if (desired_poll > 0)
				need_update = true;
			else if (!tz->passive)
				cancel_delayed_work(&tz->poll_queue);
		}
	}
	mutex_unlock(&tz->lock);

	if (need_update)
		thermal_zone_device_update(tz, THERMAL_EVENT_UNSPECIFIED);
}

static int flow_psy_read_prop(const char *psy_name,
			      enum power_supply_property prop, int *out_val)
{
	struct power_supply *psy;
	union power_supply_propval val = { 0, };
	int rc;

	psy = power_supply_get_by_name(psy_name);
	if (!psy)
		return -ENODEV;

	rc = power_supply_get_property(psy, prop, &val);
	power_supply_put(psy);
	if (rc < 0)
		return rc;

	*out_val = val.intval;
	return 0;
}

static bool flow_is_charging_active(bool holding_pause)
{
	int present = 0, val = 0;

	if (!flow_psy_read_prop("usb", POWER_SUPPLY_PROP_PRESENT, &val) && val)
		present = 1;
	if (!present &&
	    !flow_psy_read_prop("dc", POWER_SUPPLY_PROP_PRESENT, &val) && val)
		present = 1;
	if (!present)
		return false;

	/* Yield to Flow-Engine / user input_suspend */
	if (!flow_psy_read_prop("battery", POWER_SUPPLY_PROP_INPUT_SUSPEND,
				&val) && val)
		return false;

	/*
	 * Yield unconditionally to Flow-Engine Bypass Charging / Charge Limit /
	 * Charge Cooldown (which vote USER_VOTER on chg_disable_votable via
	 * battery/charging_enabled=0). Because battery/charging_enabled reports
	 * !USER_VOTER rather than the raw hardware bit, it remains 1 during our
	 * own THERMAL_DAEMON_VOTER pause and drops to 0 immediately when
	 * userspace disables charging even mid-thermal-pause.
	 */
	if (!flow_psy_read_prop("battery", POWER_SUPPLY_PROP_CHARGING_ENABLED,
				&val) && !val)
		return false;

	/*
	 * When not holding our own lvl-max charging pause, go idle-silent once
	 * battery charging has terminated (STATUS_FULL) overnight on charger;
	 * chg_state_change_irq_handler notifies on recharge or resume.
	 */
	if (!holding_pause) {
		if (!flow_psy_read_prop("battery", POWER_SUPPLY_PROP_STATUS,
					&val) &&
		    val == POWER_SUPPLY_STATUS_FULL)
			return false;
	}

	return true;
}

static bool flow_read_batt_temp_mc(int *out_mc)
{
	int decic = 0;

	if (flow_psy_read_prop("battery", POWER_SUPPLY_PROP_TEMP, &decic))
		return false;

	if (decic < FLOW_BATT_TEMP_MIN_DECIC ||
	    decic > FLOW_BATT_TEMP_MAX_DECIC)
		return false;

	*out_mc = decic * 100;
	return true;
}

static bool flow_read_pcb_temp_mc(struct flow_thermal_fallback *fb, int *out_mc)
{
	int t = 0;

	if (!fb || !fb->usr_tz)
		return false;

	if (thermal_zone_get_temp(fb->usr_tz, &t))
		return false;

	if (t <= THERMAL_TEMP_INVALID || t >= THERMAL_TEMP_INVALID_LOW)
		return false;

	*out_mc = t;
	return true;
}

static bool flow_chg_eval_once(struct flow_thermal_fallback *fb)
{
	bool charging_active, screen_on, holding_pause, need_resched = false;
	bool batt_valid = false, pcb_valid = false;
	int batt_mc = 0, pcb_mc = 0;

	mutex_lock(&fb->lock);
	holding_pause = fb->arb.owns_vote && fb->batt_cdev_max > 0 &&
			fb->arb.our_lvl >= fb->batt_cdev_max;
	mutex_unlock(&fb->lock);

	charging_active = flow_is_charging_active(holding_pause);
	screen_on = atomic_read(&fb->screen_on) != 0;

	flow_sync_skin_polling(fb, screen_on || charging_active);

	if (charging_active) {
		batt_valid = flow_read_batt_temp_mc(&batt_mc);
		pcb_valid = flow_read_pcb_temp_mc(fb, &pcb_mc);
	}

	mutex_lock(&fb->lock);
	if (fb->batt_cdev && fb->batt_cdev->ops &&
	    fb->batt_cdev->ops->get_cur_state &&
	    fb->batt_cdev->ops->set_cur_state) {
		struct thermal_cooling_device *cdev = fb->batt_cdev;
		unsigned long max_state = fb->batt_cdev_max;
		unsigned long cur = 0, sysfs_req, desired, out_lvl = 0;
		struct flow_chg_arb_state next_arb;
		bool do_write;
		u8 stage;
		int rc;

		if (max_state == 0 && cdev->ops->get_max_state &&
		    !cdev->ops->get_max_state(cdev, &max_state))
			fb->batt_cdev_max = max_state;

		if (!charging_active) {
			fb->batt_stage = FLOW_CHG_STAGE_NONE;
			fb->pcb_pause = false;
			desired = 0;
		} else {
			fb->release_retries = 0;
			stage = flow_chg_update_stages(batt_mc, batt_valid,
						       pcb_mc, pcb_valid,
						       &fb->batt_stage,
						       &fb->pcb_pause);
			desired = flow_chg_stage_to_level(stage, max_state);
		}

		mutex_lock(&cdev->lock);
		rc = cdev->ops->get_cur_state(cdev, &cur);
		if (!rc) {
			sysfs_req = cdev->sysfs_cur_state_req;
			next_arb = fb->arb;
			do_write = flow_chg_arbitrate(&next_arb, cur, sysfs_req,
						      desired, max_state,
						      &out_lvl);
			if (do_write) {
				rc = cdev->ops->set_cur_state(cdev, out_lvl);
				if (!rc)
					fb->arb = next_arb;
			} else {
				fb->arb = next_arb;
			}
		}
		mutex_unlock(&cdev->lock);

		if (charging_active) {
			need_resched = true;
		} else if (fb->arb.owns_vote &&
			   fb->release_retries < FLOW_CHG_RELEASE_MAX_RETRIES) {
			fb->release_retries++;
			need_resched = true;
		} else {
			fb->release_retries = 0;
		}
	} else {
		if (!charging_active) {
			fb->batt_stage = FLOW_CHG_STAGE_NONE;
			fb->pcb_pause = false;
		}
		fb->release_retries = 0;
	}
	mutex_unlock(&fb->lock);

	return need_resched;
}

static void flow_chg_work_fn(struct work_struct *work)
{
	struct flow_thermal_fallback *fb =
		container_of(work, struct flow_thermal_fallback, chg_work.work);

	if (flow_chg_eval_once(fb))
		queue_delayed_work(system_freezable_power_efficient_wq,
				   &fb->chg_work,
				   msecs_to_jiffies(FLOW_POLL_MS));
}

static int flow_psy_notifier_cb(struct notifier_block *nb,
				unsigned long ev, void *v)
{
	struct power_supply *psy = v;
	struct flow_thermal_fallback *fb =
		container_of(nb, struct flow_thermal_fallback, psy_nb);
	const char *name;

	if (ev != PSY_EVENT_PROP_CHANGED || !psy || !psy->desc ||
	    !psy->desc->name)
		return NOTIFY_OK;

	name = psy->desc->name;
	if (!strcmp(name, "usb") || !strcmp(name, "dc"))
		mod_delayed_work(system_freezable_power_efficient_wq,
				 &fb->chg_work, 0);
	else if (!strcmp(name, "battery"))
		queue_delayed_work(system_freezable_power_efficient_wq,
				   &fb->chg_work, 0);

	return NOTIFY_OK;
}

#if IS_BUILTIN(CONFIG_DRM_MSM)
static int flow_drm_notifier_cb(struct notifier_block *nb,
				unsigned long action, void *data)
{
	struct flow_thermal_fallback *fb =
		container_of(nb, struct flow_thermal_fallback, drm_nb);
	struct msm_drm_notifier *evdata = data;
	int *blank;

	if (action != MSM_DRM_EVENT_BLANK || !evdata || !evdata->data)
		return NOTIFY_OK;

	if (evdata->id != MSM_DRM_PRIMARY_DISPLAY)
		return NOTIFY_OK;

	blank = evdata->data;
	if (*blank == MSM_DRM_BLANK_UNBLANK)
		atomic_set(&fb->screen_on, 1);
	else if (*blank == MSM_DRM_BLANK_POWERDOWN)
		atomic_set(&fb->screen_on, 0);
	else
		return NOTIFY_OK;

	mod_delayed_work(system_freezable_power_efficient_wq, &fb->chg_work, 0);
	return NOTIFY_OK;
}
#endif

static bool flow_dt_quiet_step_available(void)
{
	struct device_node *tz_np, *step_np;
	bool avail = false;

	tz_np = of_find_node_by_name(NULL, "thermal-zones");
	if (!tz_np)
		return false;

	step_np = of_get_child_by_name(tz_np, "quiet-therm-step");
	if (step_np) {
		avail = of_device_is_available(step_np);
		of_node_put(step_np);
	}
	of_node_put(tz_np);

	return avail;
}

static int __init flow_thermal_fallback_init(void)
{
	struct thermal_zone_device *existing, *usr_tz, *skin_tz;
	struct flow_thermal_fallback *fb;
	int rc;

	if (flow_dt_quiet_step_available()) {
		pr_info("DT quiet-therm-step enabled; C fallback dormant\n");
		return 0;
	}

	existing = thermal_zone_get_zone_by_name("quiet-therm-step");
	if (!IS_ERR(existing)) {
		pr_info("quiet-therm-step already registered; C fallback dormant\n");
		return 0;
	}

	usr_tz = thermal_zone_get_zone_by_name("quiet-therm-usr");
	if (IS_ERR(usr_tz)) {
		pr_info("quiet-therm-usr absent (%ld); C fallback dormant\n",
			PTR_ERR(usr_tz));
		return 0;
	}

	fb = kzalloc(sizeof(*fb), GFP_KERNEL);
	if (!fb)
		return -ENOMEM;

	fb->usr_tz = usr_tz;
	memcpy(fb->trips, flow_skin_trips_default, sizeof(fb->trips));
	fb->mode = THERMAL_DEVICE_ENABLED;
	fb->base_polling_delay = FLOW_POLL_MS;
	fb->base_passive_delay = FLOW_POLL_MS;
	fb->skin_active = true;
	atomic_set(&fb->screen_on, 1);
	mutex_init(&fb->lock);
	INIT_DEFERRABLE_WORK(&fb->chg_work, flow_chg_work_fn);

	fb->skin_ops.bind = flow_skin_bind;
	fb->skin_ops.unbind = flow_skin_unbind;
	fb->skin_ops.get_temp = flow_skin_get_temp;
	fb->skin_ops.get_mode = flow_skin_get_mode;
	fb->skin_ops.set_mode = flow_skin_set_mode;
	fb->skin_ops.get_trip_type = flow_skin_get_trip_type;
	fb->skin_ops.get_trip_temp = flow_skin_get_trip_temp;
	fb->skin_ops.set_trip_temp = flow_skin_set_trip_temp;
	fb->skin_ops.get_trip_hyst = flow_skin_get_trip_hyst;
	fb->skin_ops.set_trip_hyst = flow_skin_set_trip_hyst;
	fb->skin_ops.is_wakeable = flow_skin_is_wakeable;
	fb->skin_ops.set_polling_delay = flow_skin_set_polling_delay;
	fb->skin_ops.set_passive_delay = flow_skin_set_passive_delay;

	fb->skin_tzp.no_hwmon = true;
	fb->skin_tzp.slope = 1;
	fb->skin_tzp.offset = 0;
	strlcpy(fb->skin_tzp.governor_name, "step_wise",
		sizeof(fb->skin_tzp.governor_name));

	skin_tz = thermal_zone_device_register("quiet-therm-step",
					       FLOW_SKIN_NUM_TRIPS,
					       FLOW_SKIN_TRIP_MASK,
					       fb,
					       &fb->skin_ops,
					       &fb->skin_tzp,
					       FLOW_POLL_MS,
					       FLOW_POLL_MS);
	if (IS_ERR(skin_tz)) {
		rc = PTR_ERR(skin_tz);
		pr_err("failed to register fallback quiet-therm-step: %d\n",
		       rc);
		kfree(fb);
		return rc;
	}

	fb->skin_tz = skin_tz;

	fb->psy_nb.notifier_call = flow_psy_notifier_cb;
	rc = power_supply_reg_notifier(&fb->psy_nb);
	if (rc)
		pr_warn("power_supply_reg_notifier failed (%d)\n", rc);

#if IS_BUILTIN(CONFIG_DRM_MSM)
	fb->drm_nb.notifier_call = flow_drm_notifier_cb;
	rc = msm_drm_register_client(&fb->drm_nb);
	if (rc)
		pr_warn("msm_drm_register_client failed (%d)\n", rc);
#endif

	smp_wmb();
	WRITE_ONCE(fb->initialized, true);
	mod_delayed_work(system_freezable_power_efficient_wq, &fb->chg_work, 0);

	pr_info("Zero-DTB fallback active: quiet-therm-step (46.5-51.5C) + charging brake (40.5-46.5C / PCB 50.0C)\n");
	return 0;
}
late_initcall(flow_thermal_fallback_init);
