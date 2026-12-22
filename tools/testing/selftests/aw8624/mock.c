// SPDX-License-Identifier: GPL-2.0
/*
 * Userspace harness: run.py inserts the real driver functions below.
 * Hardware, input, and synchronization APIs are mocks; this is not a phone test.
 */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <linux/input.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int16_t s16;
typedef int64_t s64;
typedef int64_t ktime_t;
typedef int atomic_t;
#define READ_ONCE(x) __atomic_load_n(&(x), __ATOMIC_SEQ_CST)
#define WRITE_ONCE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_SEQ_CST)
#define smp_rmb() __atomic_thread_fence(__ATOMIC_ACQUIRE)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define min_t(type, a, b) min((type)(a), (type)(b))
#define clamp(x, l, h) ((x) < (l) ? (l) : (x) > (h) ? (h) : (x))
#define DIV_ROUND_CLOSEST(x, y) (((x) + ((y) / 2)) / (y))
#define DIV_ROUND_UP_ULL(x, y) (((x) + (y) - 1) / (y))
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
static int event_lock_depth;
#define spin_lock_irq(l)                                                                           \
	do {                                                                                       \
		assert(pthread_mutex_lock(l) == 0);                                                \
		event_lock_depth++;                                                                \
	} while (0)
#define spin_unlock_irq(l)                                                                         \
	do {                                                                                       \
		event_lock_depth--;                                                                \
		assert(pthread_mutex_unlock(l) == 0);                                              \
	} while (0)
#define spin_lock_irqsave(l, flags)                                                                \
	do {                                                                                       \
		(flags) = 0;                                                                       \
		assert(pthread_mutex_lock(l) == 0);                                                \
		event_lock_depth++;                                                                \
	} while (0)
#define spin_unlock_irqrestore(l, flags)                                                           \
	do {                                                                                       \
		(void)(flags);                                                                     \
		event_lock_depth--;                                                                \
		assert(pthread_mutex_unlock(l) == 0);                                              \
	} while (0)
#define mutex_lock(l)                                                                              \
	do {                                                                                       \
		assert(pthread_mutex_lock(l) == 0);                                                \
		if ((l) == &a.lock)                                                                \
			aw8624_lock_depth++;                                                       \
	} while (0)
#define mutex_unlock(l)                                                                            \
	do {                                                                                       \
		if ((l) == &a.lock)                                                                \
			aw8624_lock_depth--;                                                       \
		assert(pthread_mutex_unlock(l) == 0);                                              \
	} while (0)
#define atomic_read(a) (*(a))
#define atomic_set(a, v) (*(a) = (v))
#define atomic_inc_return(a) (++*(a))
#define atomic_xchg(a, v)                                                                          \
	({                                                                                         \
		int __old = *(a);                                                                  \
		*(a) = (v);                                                                        \
		__old;                                                                             \
	})
#define wait_event_interruptible(q, condition) (mock_wait(q, !!(condition)))
#define wait_event_timeout(q, condition, timeout) ((void)(q), (void)(timeout), (condition) ? 1 : 0)
#define wake_up_interruptible(q) ((void)(q))
#define VIB_FUNC_ENTER()                                                                           \
	do {                                                                                       \
	} while (0)
#define VIB_FUNC_EXIT()                                                                            \
	do {                                                                                       \
	} while (0)
#define VIB_DEBUG(...)                                                                             \
	do {                                                                                       \
	} while (0)
#define pr_debug(...)                                                                              \
	do {                                                                                       \
	} while (0)
#define pr_err(...)                                                                                \
	do {                                                                                       \
	} while (0)
#define dev_err(...)                                                                               \
	do {                                                                                       \
	} while (0)
#define dev_warn(...)                                                                              \
	do {                                                                                       \
	} while (0)
#define MSEC_PER_SEC 1000
/* EXTRACT_GAIN_DEFINES */
#define AW8624_VBAT_REFER 4200
#define AW8624_VBAT_MIN 3000
#define AW8624_VBAT_MAX 4500
#define AW8624_HAPTIC_RAM_VBAT_COMP_DISABLE 0
#define AW8624_HAPTIC_RAM_VBAT_COMP_ENABLE 1
/* EXTRACT_PLAYBACK_DEFAULT */
/* EXTRACT_HEADER_DEFINES */
#define AW8624_LIGHT_MAGNITUDE 0x3fff
#define AW8624_MEDIUM_MAGNITUDE 0x5fff
#define AW8624_STRONG_MAGNITUDE 0x7fff
#define AW8624_RECOVER_INTERVAL_MS 5000
#define AW8624_RECOVER_MAX_BACKOFF_SHIFT 6
#define AW8624_RECOVER_FIRMWARE_TIMEOUT_MS 2000
#define AW8624_BIT_SYSINT_OVI (1 << 6)
#define AW8624_BIT_SYSINT_UVLI (1 << 5)
#define AW8624_BIT_SYSINT_FF_AEI (1 << 4)
#define AW8624_BIT_SYSINT_FF_AFI (1 << 3)
#define AW8624_BIT_SYSINT_OCDI (1 << 2)
#define AW8624_BIT_SYSINT_OTI (1 << 1)
#define AW8624_BIT_SYSINT_DONEI (1 << 0)
#define AW8624_MAX_RAM_WAVES 16
#define AW8624_SEQUENCER_SIZE 8
#define AW8624_BIT_WAVSEQ2_WAIT (1 << 7)
#define IRQ_HANDLED 1
typedef int irqreturn_t;
#define msecs_to_jiffies(ms) ((unsigned long)(ms))
#define time_before(a, b) ((long)((a) - (b)) < 0)
#define time_after_eq(a, b) ((long)((a) - (b)) >= 0)
#define AW8624_RTP_EFFECT_BASE 20
#define AW8624_RTP_FIRST_EFFECT_ID 21
#define AW8624_FALLBACK_MAX_DELAY_MS 250
#define AW8624_RTP_MIN_SAMPLE_RATE 12000
#define AW8624_RTP_WAKE_MARGIN_MS 1000
#define AW8624_HAPTIC_STANDBY_MODE 0
#define AW8624_HAPTIC_RAM_MODE 1
#define AW8624_HAPTIC_RTP_MODE 2
#define AW8624_HAPTIC_TRIG_MODE 3
#define AW8624_HAPTIC_CONT_MODE 4
#define AW8624_HAPTIC_RAM_LOOP_MODE 5
#define AW8624_HAPTIC_ACTIVATE_RAM_MODE 0
#define AW8624_HAPTIC_ACTIVATE_CONT_MODE 1
#define AW8624_HAPTIC_ACTIVATE_RTP_MODE 2
#define AW8624_HAPTIC_ACTIVATE_RAM_LOOP_MODE 3
#define AW8624_HAPTIC_CMD_ENABLE 1
#define AW8624_HAPTIC_PLAY_ENABLE 1
#define AW8624_HAPTIC_PLAY_STOP 2
#define AW8624_HAPTIC_PLAY_GAIN 8
#define AW8624_REG_ID 0x00
#define AW8624_REG_SYSST 0x01
#define AW8624_REG_SYSINT 0x02
#define AW8624_REG_SYSINTM 0x03
#define AW8624_REG_SYSCTRL 0x04
#define AW8624_REG_GO 0x05
#define AW8624_REG_RTP_DATA 0x06
#define AW8624_REG_WAVSEQ1 0x07
#define AW8624_REG_WAVSEQ2 0x08
#define AW8624_REG_WAVSEQ3 0x09
#define AW8624_REG_WAVSEQ4 0x0a
#define AW8624_REG_WAVLOOP1 0x0f
#define AW8624_REG_WAVLOOP2 0x10
#define AW8624_REG_DBGSTAT 0x30
#define AW8624_REG_DATDBG 0x3b
#define AW8624_REG_GLB_STATE 0x47
#define AW8624_BIT_SYSINTM_UVLO_MASK (~(1 << 5))
#define AW8624_BIT_SYSINTM_UVLO_OFF (1 << 5)
#define AW8624_BIT_SYSINTM_UVLO_EN (0 << 5)
#define AW8624_BIT_SYSCTRL_PLAY_MODE_MASK (~(3 << 2))
#define AW8624_BIT_SYSCTRL_PLAY_MODE_CONT (2 << 2)
#define AW8624_BIT_SYSCTRL_PLAY_MODE_RTP (1 << 2)
#define AW8624_BIT_SYSCTRL_PLAY_MODE_RAM (0 << 2)
#define AW8624_BIT_SYSCTRL_WORK_MODE_MASK (~(1 << 0))
#define AW8624_BIT_SYSCTRL_STANDBY (1 << 0)
#define AW8624_BIT_SYSCTRL_ACTIVE (0 << 0)
#define AW8624_BIT_GO_MASK (~(1 << 0))
#define AW8624_BIT_GO_ENABLE (1 << 0)
#define AW8624_BIT_GO_DISABLE (0 << 0)
#define AW8624_BIT_WAVLOOP_SEQN_MASK (~(15 << 4))
#define AW8624_BIT_WAVLOOP_SEQNP1_MASK (~(15 << 0))
#define AW8624_BIT_WAVLOOP_INIFINITELY (15 << 0)
#define CUSTOM_DATA_LEN 3
#define OSC_CALI 1
#define F0_CALI 0
#define HRTIMER_MODE_REL 0

struct work_struct {
	int queued;
};
struct delayed_work {
	struct work_struct work;
	int queued;
	unsigned long delay;
};
struct hrtimer {
	bool active;
	s64 remaining_us;
};
struct ff_device {
	int max_effects;
};
struct device {
	void *drvdata;
};
struct device_attribute {
	int dummy;
};
struct input_dev {
	struct ff_device *ff;
	pthread_mutex_t event_lock;
	void *drvdata;
};
struct predefined {
	int play_rate_us;
	u8 level;
};
struct aw8624_ff_effect {
	int effect_type, effect_id, duration;
	u8 activate_mode;
	u16 vmax_mv;
};
struct aw8624_container {
	int len;
	u8 data[];
};
struct firmware {
	size_t size;
	const u8 *data;
};
struct haptic_ctr {
	unsigned char cmd;
	unsigned char play;
	unsigned char wavseq;
	unsigned char loop;
	unsigned char gain;
};
/* EXTRACT_RAM_CACHE_STRUCT */
struct aw8624 {
	pthread_mutex_t lock, rtp_lock;
	struct input_dev *input_dev;
	struct aw8624_ff_effect *ff_effects;
	struct predefined *predefined;
	struct {
		int effect_id_boundary, effect_max, gain_flag;
		unsigned int rtp_time[175];
	} info;
	struct {
		u16 vmax_mv;
	} play;
	struct {
		int base_addr;
	} ram;
	struct hrtimer timer, stop_timer, hap_disable_timer;
	struct {
		pthread_mutex_t lock;
		struct hrtimer timer;
		struct work_struct work;
		unsigned char cnt;
		struct haptic_ctr data[256];
		struct haptic_ctr ctr;
	} haptic_audio;
	struct work_struct vibrator_work, rtp_work, gain_work, recover_work;
	struct delayed_work idle_standby_work, vbat_work;
	void *work_queue, *dev;
	int effects_count, osc_cali_run, effect_type, effect_id, duration, test_val;
	int activate_mode, state, play_mode, ulevel, gain, index;
	int irq_gpio;
	bool irq_requested;
	unsigned char seq[AW8624_SEQUENCER_SIZE];
	unsigned char loop[AW8624_SEQUENCER_SIZE];
	unsigned int rtp_file_num, rtp_cnt;
	u32 play_generation, last_play_gen;
	struct aw8624_ram_cache ram_cache;
	atomic_t ram_cache_stale;
	bool ram_warm_idle;
	bool lra_trim_dirty;
	ktime_t play_requested_at;
	u16 ff_gain;
	u16 ram_wave_valid_mask;
	u16 ram_wave_dur_ms[AW8624_MAX_RAM_WAVES];
	u8 level, applied_gain, rtp_init, ram_init;
	unsigned char ram_vbat_comp;
	unsigned int vbat;
	unsigned long vbat_updated_at;
	bool suspended, shutting_down;
	unsigned long recover_after;
	atomic_t recover_attempts;
	atomic_t exit_in_rtp_loop, is_in_irq, recovering;
	int wait_q, stop_wait_q, firmware_wait;
};
#define AW8624_RTP_NAME_MAX 64
/* EXTRACT_RTP_TABLE */
static struct aw8624_container *aw8624_rtp;
static struct aw8624_container *aw8624_ram_fw;
struct i2c_event {
	bool is_write;
	u8 reg;
	u8 val;
};
static u8 mock_regs[256];
static unsigned int reg_read_count[256], reg_write_count[256];
static unsigned int i2c_read_total, i2c_write_total;
static struct i2c_event i2c_log[256];
static unsigned int i2c_log_len;
static int i2c_fail_write_reg, i2c_fail_read_reg, i2c_fail_err;
static int mock_copy_from_error, mock_copy_to_error, mock_wait_error;
static int slept_us, start_count, stop_count, wavseq, written_gain;
static int wavseq_slots[4], wavloop_slots[3];
static unsigned int stop_active_reads, stop_reads, stop_sleeps;
static unsigned int stop_fast_sleeps, stop_slow_sleeps;
static int stop_read_error;
static int upload_lra_calls, upload_lra_last_mode, upload_lra_error;
static int get_vbat_calls, get_vbat_error, vbat_work_mod_calls, vbat_work_canceled;
static int idle_standby_mod_calls, idle_standby_canceled, idle_standby_canceled_sync;
static unsigned int get_vbat_next;
static unsigned long vbat_work_last_delay, idle_standby_last_delay;
static int recover_read_chipid_calls, recover_chip_init_calls, recover_container_calls;
static int recover_read_chipid_err, irq_disable_calls, irq_enable_calls;
static int aw8624_lock_depth;
static bool timer_fires_on_cancel, rearm_timer_on_cancel_work;
static bool play_arrives_during_stop, suspend_arrives_during_stop;
static bool preempt_during_repeat_start, stop_during_repeat_start;
static int play_during_stop_slot, hrtimer_start_event_lock_depth;
static int wake_active, relaxed, rtp_result, preload_streaming;
static int fw_error, fw_delay_ms, fw_action, fail_vmalloc, fw_calls;
static bool replace_before_request;
static u8 fw_data[200] = {1, 2, 3};
static struct firmware valid_fw = {.size = sizeof(fw_data), .data = fw_data};
static ktime_t fake_clock;
static struct aw8624 *fw_device;
static unsigned long jiffies;
static struct aw8624 a;

enum { FW_NONE, FW_STOP, FW_REPLACE, FW_SUSPEND };
static void *input_get_drvdata(struct input_dev *d)
{
	return d->drvdata;
}
static void *dev_get_drvdata(struct device *d)
{
	return d->drvdata;
}
static int kstrtouint(const char *s, unsigned int base, unsigned int *res)
{
	char *end = NULL;
	unsigned long val = strtoul(s, &end, (int)base);

	if (end == s)
		return -EINVAL;
	*res = (unsigned int)val;
	return 0;
}
static int copy_from_user(void *dst, const void *src, size_t n)
{
	if (mock_copy_from_error || !src)
		return 1;
	memcpy(dst, src, n);
	return 0;
}
static int copy_to_user(void *dst, const void *src, size_t n)
{
	if (mock_copy_to_error || !dst)
		return 1;
	memcpy(dst, src, n);
	return 0;
}
static ktime_t ktime_set(s64 sec, unsigned long nsec)
{
	return sec * 1000000 + nsec / 1000;
}
static void hrtimer_start(struct hrtimer *t, ktime_t expires, int mode)
{
	assert(mode == HRTIMER_MODE_REL);
	hrtimer_start_event_lock_depth = event_lock_depth;
	t->remaining_us = expires;
	t->active = true;
}
static int hrtimer_active(struct hrtimer *t)
{
	return t->active;
}
static s64 hrtimer_get_remaining(struct hrtimer *t)
{
	return t->remaining_us;
}
static s64 ktime_to_us(s64 k)
{
	return k;
}
static void usleep_range(s64 min, s64 max)
{
	assert(max >= min + 100);
	if (min == 200 && max == 350) {
		stop_fast_sleeps++;
		stop_sleeps++;
	} else if (min == 1000 && max == 1500) {
		stop_slow_sleeps++;
		stop_sleeps++;
	} else {
		slept_us = min;
	}
}
static void msleep(unsigned int ms)
{
	assert(ms == 1 || ms == 2);
	if (ms == 2)
		stop_sleeps++;
}
static void play(int slot, int value);
static void reset_i2c_stats(void)
{
	memset(reg_read_count, 0, sizeof(reg_read_count));
	memset(reg_write_count, 0, sizeof(reg_write_count));
	i2c_read_total = i2c_write_total = i2c_log_len = 0;
}
static int aw8624_i2c_read(struct aw8624 *dev, unsigned char reg, unsigned char *value)
{
	assert(event_lock_depth == 0);
	i2c_read_total++;
	reg_read_count[reg]++;
	if (i2c_log_len < ARRAY_SIZE(i2c_log))
		i2c_log[i2c_log_len++] = (struct i2c_event){false, reg, mock_regs[reg]};
	if (reg == AW8624_REG_GLB_STATE) {
		stop_reads++;
		if (play_arrives_during_stop) {
			play_arrives_during_stop = false;
			play(play_during_stop_slot, 1);
		}
		if (suspend_arrives_during_stop) {
			suspend_arrives_during_stop = false;
			WRITE_ONCE(dev->suspended, true);
		}
		if (stop_read_error)
			return stop_read_error;
		*value = stop_reads <= stop_active_reads ? 1 : 0;
		return 0;
	}
	if (i2c_fail_read_reg == (int)reg)
		return i2c_fail_err ? i2c_fail_err : -EIO;
	*value = mock_regs[reg];
	return 0;
}
static int aw8624_i2c_write(struct aw8624 *dev, unsigned char reg, unsigned char val)
{
	assert(event_lock_depth == 0);
	i2c_write_total++;
	reg_write_count[reg]++;
	if (i2c_log_len < ARRAY_SIZE(i2c_log))
		i2c_log[i2c_log_len++] = (struct i2c_event){true, reg, val};
	if (i2c_fail_write_reg == (int)reg)
		return i2c_fail_err ? i2c_fail_err : -EIO;
	mock_regs[reg] = val;
	if (reg == AW8624_REG_DATDBG) {
		written_gain = val;
	} else if (reg >= AW8624_REG_WAVSEQ1 && reg <= AW8624_REG_WAVSEQ4) {
		wavseq_slots[reg - AW8624_REG_WAVSEQ1] = val;
		if (reg == AW8624_REG_WAVSEQ1)
			wavseq = val;
	} else if (reg == AW8624_REG_WAVLOOP1) {
		wavloop_slots[0] = (val >> 4) & 0x0f;
		wavloop_slots[1] = val & 0x0f;
	} else if (reg == AW8624_REG_WAVLOOP2) {
		wavloop_slots[2] = (val >> 4) & 0x0f;
	} else if (reg == AW8624_REG_GO && val == AW8624_BIT_GO_ENABLE) {
		start_count++;
		if (dev->play_mode == AW8624_HAPTIC_RAM_LOOP_MODE) {
			if (preempt_during_repeat_start) {
				preempt_during_repeat_start = false;
				dev->play_generation++;
			}
			if (stop_during_repeat_start) {
				stop_during_repeat_start = false;
				WRITE_ONCE(dev->state, 0);
				dev->play_generation++;
			}
		}
	}
	return 0;
}
/* EXTRACT aw8624_i2c_write_bits */
static int hrtimer_cancel(struct hrtimer *t)
{
	int was = t->active;

	if (timer_fires_on_cancel) {
		timer_fires_on_cancel = false;
		WRITE_ONCE(fw_device->state, 0);
	}
	t->active = false;
	return was;
}
static void cancel_work_sync(struct work_struct *work)
{
	work->queued = 0;
	if (rearm_timer_on_cancel_work) {
		rearm_timer_on_cancel_work = false;
		fw_device->timer.active = true;
	}
}
static bool mod_delayed_work(void *q, struct delayed_work *dw, unsigned long delay)
{
	(void)q;
	dw->queued++;
	dw->delay = delay;
	if (dw == &a.idle_standby_work) {
		idle_standby_mod_calls++;
		idle_standby_last_delay = delay;
	} else {
		vbat_work_mod_calls++;
		vbat_work_last_delay = delay;
	}
	return true;
}
static bool cancel_delayed_work(struct delayed_work *dw)
{
	bool was = dw->queued > 0;

	dw->queued = 0;
	if (dw == &a.idle_standby_work)
		idle_standby_canceled++;
	else
		vbat_work_canceled++;
	return was;
}
static bool cancel_delayed_work_sync(struct delayed_work *dw)
{
	bool was = dw->queued > 0;

	/* Never synchronously flush a delayed work while holding aw8624->lock. */
	assert(aw8624_lock_depth == 0);
	dw->queued = 0;
	if (dw == &a.idle_standby_work) {
		idle_standby_canceled++;
		idle_standby_canceled_sync++;
	} else {
		vbat_work_canceled++;
	}
	return was;
}
static bool gpio_is_valid(int gpio)
{
	return gpio >= 0;
}
static int gpio_to_irq(int gpio)
{
	return gpio + 100;
}
static void disable_irq(int irq)
{
	(void)irq;
	irq_disable_calls++;
}
static void enable_irq(int irq)
{
	(void)irq;
	irq_enable_calls++;
}
static int mock_wait(int q, int condition)
{
	(void)q;
	return condition ? 0 : mock_wait_error;
}
static bool queue_work(void *q, struct work_struct *w)
{
	(void)q;
	w->queued++;
	return true;
}
static void *vmalloc(size_t n)
{
	return fail_vmalloc ? NULL : malloc(n);
}
static void vfree(void *p)
{
	free(p);
}
static ktime_t ktime_get(void)
{
	return fake_clock;
}
static s64 ktime_ms_delta(ktime_t end, ktime_t start)
{
	return end - start;
}
static void pm_stay_awake(void *dev)
{
	(void)dev;
	wake_active = 1;
}
static void pm_wakeup_event(void *dev, u64 ms)
{
	(void)dev;
	assert(ms >= 1000);
	wake_active = 1;
}
static void pm_relax(void *dev)
{
	(void)dev;
	relaxed++;
	wake_active = 0;
}
static void release_firmware(const struct firmware *fw)
{
	(void)fw;
}
static int request_firmware(const struct firmware **fw, const char *name, void *dev)
{
	(void)name;
	(void)dev;
	fw_calls++;
	fake_clock += fw_delay_ms;
	if (fw_action == FW_STOP) {
		WRITE_ONCE(fw_device->state, 0);
		fw_device->play_generation++;
	}
	if (fw_action == FW_REPLACE) {
		WRITE_ONCE(fw_device->state, 1);
		fw_device->play_generation++;
	}
	if (fw_action == FW_SUSPEND)
		WRITE_ONCE(fw_device->suspended, true);
	if (fw_error)
		return fw_error;
	*fw = &valid_fw;
	return 0;
}
static int aw8624_haptic_upload_lra(struct aw8624 *dev, int mode)
{
	upload_lra_calls++;
	upload_lra_last_mode = mode;
	if (replace_before_request) {
		replace_before_request = false;
		dev->play_generation++;
	}
	return upload_lra_error;
}
static int aw8624_haptic_get_vbat(struct aw8624 *dev)
{
	get_vbat_calls++;
	if (get_vbat_error)
		return get_vbat_error;
	dev->vbat = get_vbat_next ? get_vbat_next : 4050;
	return 0;
}
static void aw8624_haptic_set_rtp_aei(struct aw8624 *dev, bool on)
{
	(void)dev;
	(void)on;
}
static int aw8624_haptic_rtp_init(struct aw8624 *dev)
{
	dev->rtp_init = preload_streaming;
	return rtp_result;
}
static unsigned char aw8624_haptic_rtp_get_fifo_afi(struct aw8624 *dev)
{
	(void)dev;
	return 1;
}
static int aw8624_i2c_writes(struct aw8624 *dev, unsigned char reg_addr,
			     unsigned char *buf, unsigned int len)
{
	(void)dev;
	(void)reg_addr;
	(void)buf;
	return (int)len + 1;
}
static void aw8624_interrupt_clear(struct aw8624 *dev);
static int aw8624_haptic_play_mode(struct aw8624 *dev, unsigned char play_mode);
static int aw8624_haptic_play_go(struct aw8624 *dev, bool flag);
static void aw8624_haptic_cont(struct aw8624 *dev)
{
	if (aw8624_haptic_play_mode(dev, AW8624_HAPTIC_CONT_MODE) < 0)
		return;
	aw8624_haptic_play_go(dev, true);
}

/* EXTRACT aw8624_ram_cache_invalidate */
/* EXTRACT aw8624_ram_cache_sync */
/* EXTRACT aw8624_interrupt_clear */
/* EXTRACT aw8624_haptic_softreset */
/* EXTRACT aw8624_haptic_active */
/* EXTRACT aw8624_haptic_play_mode */
/* EXTRACT aw8624_haptic_play_go */
/* EXTRACT aw8624_recover_delay_ms */
/* EXTRACT aw8624_fault_status */
/* EXTRACT aw8624_haptic_stop_delay */
/* EXTRACT aw8624_schedule_recovery */
/* EXTRACT aw8624_haptic_stop_motor */
/* EXTRACT aw8624_haptic_stop */
/* EXTRACT aw8624_haptic_start */
/* EXTRACT aw8624_haptic_set_wav_seq */
/* EXTRACT aw8624_haptic_set_wav_loop */
/* EXTRACT aw8624_haptic_set_repeat_wav_seq */
/* EXTRACT aw8624_haptic_set_level */
/* EXTRACT aw8624_haptic_set_gain */
/* EXTRACT aw8624_haptic_play_repeat_seq */
/* EXTRACT aw8624_haptic_apply_vbat_comp */
/* EXTRACT aw8624_vbat_work_routine */
/* EXTRACT aw8624_haptic_ram_vbat_comp */
/* EXTRACT aw8624_haptic_effect_strength */
/* EXTRACT aw8624_pick_ram_wave */
/* EXTRACT aw8624_resolve_ram_effect */
/* EXTRACT aw8624_haptic_wake_ram */
/* EXTRACT aw8624_ram_write_seq */
/* EXTRACT aw8624_ram_write_loop */
/* EXTRACT aw8624_ram_write_gain */
/* EXTRACT aw8624_haptic_play_ram */
/* EXTRACT aw8624_haptic_play_seq */
/* EXTRACT aw8624_haptic_play_effect_seq */
/* EXTRACT aw8624_haptic_audio_work_routine */
/* EXTRACT aw8624_next_play_gen */
/* EXTRACT aw8624_haptics_upload_effect */
/* EXTRACT aw8624_haptics_playback */
/* EXTRACT aw8624_haptics_erase */
/* EXTRACT aw8624_haptics_set_gain */
/* EXTRACT aw8624_activate_test_store */
/* EXTRACT aw8624_activate_store */
/* EXTRACT aw8624_i2c_reg_store */
/* EXTRACT aw8624_index_store */
/* EXTRACT aw8624_gain_store */
/* EXTRACT aw8624_ulevel_store */
/* EXTRACT aw8624_seq_store */
/* EXTRACT aw8624_loop_store */
/* EXTRACT aw8624_block_new_effects */
/* EXTRACT aw8624_quiesce */
/* EXTRACT aw8624_idle_standby_work_routine */
/* EXTRACT aw8624_vibrator_work_routine */
/* EXTRACT aw8624_gain_work_routine */
/* EXTRACT aw8624_rtp_work_routine */
/* EXTRACT aw8624_irq */

static int aw8624_read_chipid(struct aw8624 *dev)
{
	recover_read_chipid_calls++;
	if (!recover_read_chipid_err)
		aw8624_haptic_softreset(dev);
	return recover_read_chipid_err;
}
static int aw8624_haptic_chip_init(struct aw8624 *dev)
{
	recover_chip_init_calls++;
	mutex_lock(&dev->lock);
	dev->ram_warm_idle = false;
	aw8624_ram_cache_invalidate(dev);
	aw8624_haptic_play_mode(dev, AW8624_HAPTIC_STANDBY_MODE);
	mutex_unlock(&dev->lock);
	return 0;
}
static bool aw8624_container_update(struct aw8624 *dev, struct aw8624_container *cont)
{
	(void)cont;
	recover_container_calls++;
	mutex_lock(&dev->lock);
	aw8624_ram_cache_invalidate(dev);
	mutex_unlock(&dev->lock);
	return true;
}
static int aw8624_ram_update(struct aw8624 *dev)
{
	dev->ram_init = 1;
	return 0;
}
/* EXTRACT aw8624_recover_work */

static struct ff_device ff = {.max_effects = 32};
static struct input_dev input;
static struct predefined pre[11];
static struct aw8624_ff_effect slots[32];
static void setup(void)
{
	memset(&a, 0, sizeof(a));
	memset(&input, 0, sizeof(input));
	memset(slots, 0, sizeof(slots));
	memset(pre, 0, sizeof(pre));
	memset(mock_regs, 0, sizeof(mock_regs));
	mock_regs[AW8624_REG_SYSCTRL] = 0x41; /* WAVDAT_MODE_1X | PLAY_MODE_RAM | STANDBY */
	reset_i2c_stats();
	i2c_fail_write_reg = i2c_fail_read_reg = -1;
	i2c_fail_err = -EIO;
	assert(!pthread_mutex_init(&a.lock, NULL));
	assert(!pthread_mutex_init(&a.rtp_lock, NULL));
	assert(!pthread_mutex_init(&a.haptic_audio.lock, NULL));
	assert(!pthread_mutex_init(&input.event_lock, NULL));
	a.input_dev = &input;
	a.work_queue = &a;
	a.irq_gpio = -1;
	input.drvdata = &a;
	input.ff = &ff;
	a.ff_effects = slots;
	a.predefined = pre;
	a.effects_count = 11;
	a.info.effect_id_boundary = 10;
	a.info.effect_max = 170;
	a.info.gain_flag = 1;
	a.ulevel = 128;
	a.ff_gain = 0xffff;
	a.ram_init = 1;
	a.ram.base_addr = 64;
	fw_device = &a;
	for (int i = 0; i < 11; i++) {
		pre[i].play_rate_us = (i + 1) * 1000;
		pre[i].level = 0x80;
	}
	for (int i = 0; i < 175; i++)
		a.info.rtp_time[i] = 1234 + i;
	mock_copy_from_error = mock_copy_to_error = mock_wait_error = 0;
	slept_us = start_count = stop_count = written_gain = wake_active = relaxed = 0;
	stop_active_reads = stop_reads = stop_sleeps = 0;
	stop_fast_sleeps = stop_slow_sleeps = 0;
	stop_read_error = 0;
	upload_lra_calls = 0;
	upload_lra_last_mode = -1;
	upload_lra_error = 0;
	get_vbat_calls = get_vbat_error = vbat_work_mod_calls = vbat_work_canceled = 0;
	idle_standby_mod_calls = idle_standby_canceled = idle_standby_canceled_sync = 0;
	get_vbat_next = 0;
	vbat_work_last_delay = idle_standby_last_delay = 0;
	recover_read_chipid_calls = recover_chip_init_calls = recover_container_calls = 0;
	recover_read_chipid_err = irq_disable_calls = irq_enable_calls = 0;
	aw8624_lock_depth = 0;
	jiffies = 0;
	fw_error = fw_delay_ms = fw_action = fake_clock = rtp_result = preload_streaming =
	    fail_vmalloc = fw_calls = 0;
	replace_before_request = false;
	play_arrives_during_stop = suspend_arrives_during_stop = false;
	preempt_during_repeat_start = stop_during_repeat_start = false;
	play_during_stop_slot = 0;
	event_lock_depth = 0;
	hrtimer_start_event_lock_depth = 0;
	valid_fw.size = sizeof(fw_data);
	wavseq = -1;
	for (int i = 0; i < 4; i++)
		wavseq_slots[i] = -1;
	for (int i = 0; i < 3; i++)
		wavloop_slots[i] = -1;
	timer_fires_on_cancel = false;
	rearm_timer_on_cancel_work = false;
}
static void cleanup(void)
{
	free(aw8624_rtp);
	aw8624_rtp = NULL;
	free(aw8624_ram_fw);
	aw8624_ram_fw = NULL;
	assert(aw8624_lock_depth == 0);
	assert(!pthread_mutex_destroy(&a.haptic_audio.lock));
	assert(!pthread_mutex_destroy(&a.lock));
	assert(!pthread_mutex_destroy(&a.rtp_lock));
	assert(!pthread_mutex_destroy(&input.event_lock));
}
static int upload(int slot, int wave, u16 mag, s16 out[3])
{
	struct ff_effect e = {.type = FF_PERIODIC, .id = slot};

	out[0] = wave;
	out[1] = out[2] = -1;
	e.u.periodic.custom_data = out;
	e.u.periodic.magnitude = mag;
	return aw8624_haptics_upload_effect(&input, &e, NULL);
}
static void play(int slot, int value)
{
	pthread_mutex_lock(&input.event_lock);
	assert(aw8624_haptics_playback(&input, slot, value) == 0);
	pthread_mutex_unlock(&input.event_lock);
}
static void test_stop_delay(void)
{
	setup();
	stop_active_reads = 2;
	assert(aw8624_haptic_stop(&a) == 0);
	assert(stop_reads == 3 && stop_sleeps == 2 &&
	       stop_fast_sleeps == 2 && stop_slow_sleeps == 0);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE);

	stop_reads = stop_sleeps = stop_fast_sleeps = stop_slow_sleeps = 0;
	stop_active_reads = 1000;
	assert(aw8624_haptic_stop(&a) == -ETIMEDOUT);
	assert(stop_reads == AW8624_STOP_MAX_POLLS &&
	       stop_fast_sleeps == AW8624_STOP_FAST_POLLS &&
	       stop_slow_sleeps == AW8624_STOP_MAX_POLLS - 1 - AW8624_STOP_FAST_POLLS &&
	       stop_sleeps == AW8624_STOP_MAX_POLLS - 1);
	/* Preserve full ~300 ms minimum wait before declaring standby timeout. */
	assert(stop_fast_sleeps * 200U + stop_slow_sleeps * 1000U == 299000U);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE);
	/* A missed standby must ask for exactly one rebuild. */
	assert(a.recover_work.queued == 1);

	/* Inside the rate-limit window a second failure must not queue again. */
	assert(aw8624_haptic_stop(&a) == -ETIMEDOUT);
	assert(a.recover_work.queued == 1);
	jiffies += AW8624_RECOVER_INTERVAL_MS;
	assert(aw8624_haptic_stop(&a) == -ETIMEDOUT);
	assert(a.recover_work.queued == 2);

	/* An I2C error inside the same window is suppressed as well. */
	stop_reads = stop_sleeps = 0;
	stop_read_error = -EIO;
	assert(aw8624_haptic_stop(&a) == -EIO);
	assert(stop_reads == 1 && stop_sleeps == 0);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE);
	assert(a.recover_work.queued == 2);
	stop_read_error = 0;

	assert(aw8624_recover_delay_ms(0) == 5000);
	assert(aw8624_recover_delay_ms(1) == 5000);
	assert(aw8624_recover_delay_ms(2) == 10000);
	assert(aw8624_recover_delay_ms(7) == 320000);
	assert(aw8624_recover_delay_ms(100) == 320000);
	assert(!aw8624_fault_status(0));
	assert(aw8624_fault_status(AW8624_BIT_SYSINT_OVI));
	assert(aw8624_fault_status(AW8624_BIT_SYSINT_UVLI));
	assert(aw8624_fault_status(AW8624_BIT_SYSINT_OCDI));
	assert(aw8624_fault_status(AW8624_BIT_SYSINT_OTI));

	/* A later successful stop restores the base retry window. */
	stop_read_error = 0;
	stop_reads = 0;
	stop_active_reads = 0;
	a.recover_attempts = 7;
	assert(aw8624_haptic_stop(&a) == 0);
	assert(atomic_read(&a.recover_attempts) == 0);
	cleanup();
}
static void test_routing(void)
{
	s16 data[3];

	setup();
	assert(ARRAY_SIZE(aw8624_rtp_name) == 123);
	assert(!strcmp(aw8624_rtp_name[0], "osc_rtp_24K_5s.bin"));
	assert(strstr(aw8624_rtp_name[65], "screenshot"));
	for (int id = 0; id <= 170; id++) {
		assert(upload(4, id, AW8624_STRONG_MAGNITUDE, data) == 0);
		struct aw8624_ff_effect *slot = &slots[4];

		if (id <= 10) {
			assert(slot->effect_id == id &&
			       slot->activate_mode == AW8624_HAPTIC_ACTIVATE_RAM_MODE);
			assert(data[1] == 0 && data[2] == id + 1);
		} else if (id <= 20 || id >= 143) {
			assert(slot->effect_id == 0 &&
			       slot->activate_mode == AW8624_HAPTIC_ACTIVATE_RAM_MODE);
			assert(data[1] == 0 && data[2] == 1);
		} else {
			assert(slot->effect_id == id &&
			       slot->activate_mode == AW8624_HAPTIC_ACTIVATE_RTP_MODE);
			assert(data[1] == (1234 + id) / 1000 && data[2] == (1234 + id) % 1000);
		}
	}
	assert(upload(4, -1, 0x7fff, data) == -EINVAL);
	assert(upload(4, 171, 0x7fff, data) == -EINVAL);
	assert(upload(32, 0, 0x7fff, data) == -EINVAL);
	a.effects_count = 3;
	assert(upload(4, 10, 0x7fff, data) == 0 && slots[4].effect_id == 2 && data[2] == 3);
	a.effects_count = 0;
	assert(upload(4, 0, 0x7fff, data) == 0 && slots[4].effect_id == 0 &&
	       slots[4].activate_mode == AW8624_HAPTIC_ACTIVATE_RAM_MODE &&
	       data[1] == 0 && data[2] == 25);
	a.effects_count = 11;
	mock_copy_from_error = 1;
	assert(upload(4, 1, 0x7fff, data) == -EFAULT);
	mock_copy_from_error = 0;
	struct aw8624_ff_effect before = slots[4];

	mock_copy_to_error = 1;
	assert(upload(4, 1, 0x7fff, data) == -EFAULT);
	mock_copy_to_error = 0;
	assert(!memcmp(&before, &slots[4], sizeof(before)));
	/* Active timer must never stall metadata-only effect uploads. */
	a.timer.active = true;
	a.timer.remaining_us = 5000000;
	slept_us = 0;
	assert(upload(4, 0, 0x7fff, data) == 0 && slept_us == 0);
	a.timer.remaining_us = 1234;
	assert(upload(4, 0, 0x7fff, data) == 0 && slept_us == 0);
	a.exit_in_rtp_loop = 1;
	mock_wait_error = -EINTR;
	assert(upload(4, 0, 0x7fff, data) == -EINTR);
	a.exit_in_rtp_loop = 0;
	a.suspended = true;
	assert(upload(4, 0, 0x7fff, data) == -EBUSY);
	cleanup();
}
static void test_gain_and_slots(void)
{
	s16 data[3];

	setup();
	unsigned int previous = 0;

	for (int m = 0; m <= UINT16_MAX; m++) {
		aw8624_haptic_effect_strength(&a, m);
		assert(a.level >= previous && a.level <= AW8624_GAIN_FULL);
		previous = a.level;
	}
	/* HAL strengths stay ordered without exceeding the software reference. */
	assert(AW8624_GAIN_FULL == 0x80);
	assert(AW8624_GAIN_LIGHT == 0x49);
	assert(AW8624_GAIN_MEDIUM == 0x74);
	assert(AW8624_GAIN_STRONG == 0x7C);
	assert(AW8624_GAIN_LIGHT < AW8624_GAIN_MEDIUM &&
	       AW8624_GAIN_MEDIUM < AW8624_GAIN_STRONG &&
	       AW8624_GAIN_STRONG <= AW8624_GAIN_FULL);
	aw8624_haptic_effect_strength(&a, AW8624_LIGHT_MAGNITUDE);
	assert(a.level == AW8624_GAIN_LIGHT);
	aw8624_haptic_effect_strength(&a, AW8624_MEDIUM_MAGNITUDE);
	assert(a.level == AW8624_GAIN_MEDIUM);
	aw8624_haptic_effect_strength(&a, AW8624_STRONG_MAGNITUDE);
	assert(a.level == AW8624_GAIN_STRONG);
	for (int u = 0; u <= 128; u++)
		for (int g = 0; g <= 255; g++)
			for (int i = 0; i < 4; i++) {
				unsigned int gains[] = {0, 0x3fff, 0x7fff, 0xffff};

				a.ulevel = u;
				a.ff_gain = gains[i];
				unsigned int expect = ((u * g / 128) * gains[i]) / 65535;

				assert(aw8624_haptic_set_level(&a, g) == expect);
			}
	a.ulevel = 128;
	a.ff_gain = 0xffff;
	assert(upload(1, 10, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(upload(7, 85, AW8624_LIGHT_MAGNITUDE, data) == 0);
	play(7, 1);
	assert(a.effect_id == 85 && a.play.vmax_mv == AW8624_LIGHT_MAGNITUDE);
	assert(a.rtp_work.queued == 1 && a.state == 1);
	timer_fires_on_cancel = true;
	play(1, 1);
	assert(a.state == 1 && a.effect_id == 10 && a.play.vmax_mv == AW8624_STRONG_MAGNITUDE);
	assert(a.vibrator_work.queued == 1);
	pre[10].level = 64;
	aw8624_haptic_play_effect_seq(&a, true);
	/* DT per-effect scaling still applies to the bounded strong level. */
	assert(wavseq == 11 &&
	       written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_STRONG * 64, AW8624_GAIN_FULL) &&
	       start_count == 1);
	play(7, 0);
	assert(a.state == 0 && a.exit_in_rtp_loop == 1);
	a.exit_in_rtp_loop = 0;
	assert(aw8624_haptics_erase(&input, 7) == 0 && slots[7].effect_type == 0);
	aw8624_haptics_set_gain(&input, 0x4000);
	assert(a.ff_gain == 0x8001 && a.gain_work.queued == 1);
	a.applied_gain = 0x80;
	aw8624_gain_work_routine(&a.gain_work);
	assert(written_gain == 0x40);
	aw8624_haptics_set_gain(&input, 0x7fff);
	assert(a.ff_gain == 0xffff && a.gain_work.queued == 2);
	aw8624_gain_work_routine(&a.gain_work);
	assert(written_gain == 0x80);
	aw8624_block_new_effects(&a);
	assert(a.suspended && a.state == 0);
	aw8624_haptics_set_gain(&input, 0);
	aw8624_gain_work_routine(&a.gain_work);
	assert(written_gain == 0x80);
	assert(a.ff_gain == 0 && a.gain_work.queued == 2);
	cleanup();
}
static void test_ram_gain(void)
{
	const u16 magnitudes[] = {0, AW8624_LIGHT_MAGNITUDE,
		AW8624_MEDIUM_MAGNITUDE, AW8624_STRONG_MAGNITUDE, UINT16_MAX};
	const int expected[] = {0, AW8624_GAIN_LIGHT,
		AW8624_GAIN_MEDIUM, AW8624_GAIN_STRONG, AW8624_GAIN_STRONG};
	s16 data[3];

	setup();
	for (int i = 0; i < (int)ARRAY_SIZE(magnitudes); i++) {
		aw8624_haptic_play_ram(&a, 0, magnitudes[i]);
		assert(written_gain == expected[i]);
	}
	/* Stale FF_GAIN must never attenuate FF_PERIODIC RAM effects. */
	pre[0].level = 64;
	a.ff_gain = 0x7fff;
	aw8624_haptic_play_ram(&a, 0, AW8624_STRONG_MAGNITUDE);
	assert(written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_STRONG * 64, AW8624_GAIN_FULL) &&
	       a.ff_gain == 0xffff);

	/* Active FF_PERIODIC playback must ignore late gain_work writes. */
	a.state = 1;
	a.effect_type = FF_PERIODIC;
	a.ff_gain = 0x0202;
	a.applied_gain = 0x80;
	aw8624_gain_work_routine(&a.gain_work);
	assert(written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_STRONG * 64, AW8624_GAIN_FULL));

	/* Empty vendor SRAM slots remap TICK/POP and synthesize DOUBLE_CLICK. */
	pre[0].level = 0x80;
	pre[1].play_rate_us = 40000;
	pre[7].play_rate_us = 40000;
	a.ram_wave_valid_mask =
		(1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) |
		(1u << 8) | (1u << 9) | (1u << 10);
	assert(upload(0, 1, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 85);
	aw8624_haptic_play_ram(&a, 1, AW8624_MEDIUM_MAGNITUDE);
	assert(wavseq_slots[0] == 10);
	assert(wavseq_slots[1] == (AW8624_BIT_WAVSEQ2_WAIT | 2));
	assert(wavseq_slots[2] == 10 && wavseq_slots[3] == 0);
	assert(wavloop_slots[0] == 0 && wavloop_slots[1] == 0 &&
	       wavloop_slots[2] == 0);
	assert(written_gain == AW8624_GAIN_MEDIUM);

	assert(upload(0, 7, AW8624_LIGHT_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 85);
	aw8624_haptic_play_ram(&a, 7, AW8624_LIGHT_MAGNITUDE);
	assert(wavseq_slots[0] == 10 &&
	       wavseq_slots[1] == (AW8624_BIT_WAVSEQ2_WAIT | 2) &&
	       wavseq_slots[2] == 10 && wavseq_slots[3] == 0 &&
	       written_gain == AW8624_GAIN_LIGHT);

	aw8624_haptic_play_ram(&a, 2, AW8624_LIGHT_MAGNITUDE);
	assert(wavseq_slots[0] == 7 && wavseq_slots[1] == 0 &&
	       written_gain == AW8624_GAIN_LIGHT);

	aw8624_haptic_play_ram(&a, 4, AW8624_STRONG_MAGNITUDE);
	assert(wavseq_slots[0] == 10 && wavseq_slots[1] == 0 &&
	       written_gain == AW8624_GAIN_STRONG);

	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(wavseq_slots[0] == 1 && wavseq_slots[1] == 0 &&
	       written_gain == AW8624_GAIN_MEDIUM);

	/* Battery voltage compensation scales consistently without clipping. */
	a.ram_vbat_comp = AW8624_HAPTIC_RAM_VBAT_COMP_DISABLE;
	a.vbat = 3700;
	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(written_gain == AW8624_GAIN_MEDIUM);

	a.ram_vbat_comp = AW8624_HAPTIC_RAM_VBAT_COMP_ENABLE;
	a.vbat = AW8624_VBAT_REFER;
	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(written_gain == AW8624_GAIN_MEDIUM);

	a.vbat = 3900;
	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_MEDIUM * 4200, 3900) &&
	       written_gain < AW8624_GAIN_FULL);

	a.vbat = 3700;
	aw8624_haptic_play_ram(&a, 0, AW8624_LIGHT_MAGNITUDE);
	assert(written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_LIGHT * 4200, 3700) &&
	       written_gain < AW8624_GAIN_FULL);

	a.vbat = 3700;
	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(written_gain == AW8624_GAIN_FULL);

	a.vbat = 3200;
	aw8624_haptic_play_ram(&a, 0, AW8624_STRONG_MAGNITUDE);
	assert(written_gain == AW8624_GAIN_FULL);

	a.vbat = 4350;
	aw8624_haptic_play_ram(&a, 0, AW8624_STRONG_MAGNITUDE);
	assert(written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_STRONG * 4200, 4350));
	a.ram_vbat_comp = AW8624_HAPTIC_RAM_VBAT_COMP_DISABLE;
	cleanup();
}

static void test_timed_playback(void)
{
	const int requested[] = {0, 1, 20, 49, 50, 1000, 65535};
	const int expected[] = {50, 1, 20, 49, 50, 1000, 65535};
	const int modes[] = {AW8624_HAPTIC_ACTIVATE_RAM_LOOP_MODE,
		AW8624_HAPTIC_ACTIVATE_CONT_MODE};

	setup();
	a.effect_id = a.info.effect_id_boundary;
	for (int mode = 0; mode < (int)ARRAY_SIZE(modes); mode++) {
		for (int i = 0; i < (int)ARRAY_SIZE(requested); i++) {
			a.state = 1;
			a.activate_mode = modes[mode];
			a.duration = requested[i];
			a.timer.active = false;
			start_count = 0;
			aw8624_vibrator_work_routine(&a.vibrator_work);
			assert(start_count == 1 && a.timer.active);
			assert(a.duration == expected[i]);
			assert(a.timer.remaining_us == (s64)expected[i] * 1000);
		}
	}
	/* A normal RAM waveform is not lengthened with a timer. */
	a.state = 1;
	a.activate_mode = AW8624_HAPTIC_ACTIVATE_RAM_MODE;
	a.duration = 1;
	a.timer.active = false;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(!a.timer.active && a.duration == 1);
	/* Suspension must not start a new timed effect. */
	a.suspended = true;
	a.activate_mode = AW8624_HAPTIC_ACTIVATE_RAM_LOOP_MODE;
	a.timer.active = false;
	start_count = 0;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(!a.timer.active && start_count == 0);
	cleanup();
}

static void test_firmware_worker(void)
{
	s16 data[3];

	setup();
	assert(upload(2, 85, AW8624_STRONG_MAGNITUDE, data) == 0);
	play(2, 1);
	replace_before_request = true;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(fw_calls == 0 && start_count == 0);
	play(2, 1);
	fw_error = -ENOENT;
	fw_delay_ms = 10;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(wavseq == 1 && start_count == 1 && a.effect_id == 85 &&
	       a.activate_mode == AW8624_HAPTIC_ACTIVATE_RTP_MODE);
	assert(!wake_active && a.rtp_file_num == 65 && written_gain == AW8624_GAIN_STRONG);
	start_count = 0;
	wavseq = -1;
	fw_action = FW_STOP;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	play(2, 1);
	fw_action = FW_REPLACE;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	fw_action = FW_NONE;
	fw_delay_ms = 251;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	play(2, 1);
	fake_clock += 300;
	fw_delay_ms = 0;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	fw_error = 0;
	fw_delay_ms = 5;
	fw_action = FW_REPLACE;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && aw8624_rtp == NULL);
	fw_action = FW_NONE;
	preload_streaming = 0;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 1 && aw8624_rtp && aw8624_rtp->len == 200 && !wake_active);
	assert(a.rtp_file_num == 65 && a.play_mode == AW8624_HAPTIC_RTP_MODE &&
	       written_gain == AW8624_GAIN_STRONG);
	start_count = 0;
	preload_streaming = 1;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 1 && wake_active);
	pm_relax(a.dev);
	preload_streaming = 0;
	start_count = 0;
	valid_fw.size = 0;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	valid_fw.size = (size_t)INT_MAX;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	valid_fw.size = sizeof(fw_data);
	fail_vmalloc = 1;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	fail_vmalloc = 0;
	fw_action = FW_SUSPEND;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	a.suspended = false;
	fw_action = FW_NONE;
	a.effect_id = 20;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(start_count == 0 && !wake_active);
	cleanup();
}
static void test_quiesce(void)
{
	s16 data[3];

	setup();
	assert(upload(3, 85, AW8624_STRONG_MAGNITUDE, data) == 0);
	play(3, 1);
	a.timer.active = true;
	a.stop_timer.active = true;
	a.hap_disable_timer.active = true;
	a.haptic_audio.timer.active = true;
	a.haptic_audio.work.queued = 1;
	a.gain_work.queued = 1;
	a.idle_standby_work.queued = 1;
	a.vbat_work.queued = 1;
	a.play_mode = AW8624_HAPTIC_RAM_MODE;
	a.ram_warm_idle = true;
	a.ram_cache.valid = 0xff;
	a.last_play_gen = 9;
	a.rtp_init = 1;
	a.rtp_cnt = 10;
	wake_active = 1;
	rearm_timer_on_cancel_work = true;
	aw8624_quiesce(&a);
	assert(a.suspended && !a.state && !a.rtp_init && !a.rtp_cnt && !a.last_play_gen);
	assert(!a.exit_in_rtp_loop && !wake_active);
	assert(!a.timer.active && !a.stop_timer.active && !a.hap_disable_timer.active);
	assert(!a.haptic_audio.timer.active && !a.haptic_audio.work.queued);
	assert(!a.rtp_work.queued && !a.gain_work.queued && !a.vbat_work.queued &&
	       vbat_work_canceled == 1);
	assert(!a.idle_standby_work.queued && idle_standby_canceled_sync == 1);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle);
	assert(a.ram_cache.valid == 0);
	assert((mock_regs[AW8624_REG_SYSCTRL] & AW8624_BIT_SYSCTRL_STANDBY) != 0);
	assert((mock_regs[AW8624_REG_SYSINTM] & AW8624_BIT_SYSINTM_UVLO_OFF) != 0);
	assert(stop_reads == 1);
	assert(upload(3, 85, AW8624_STRONG_MAGNITUDE, data) == -EBUSY);
	play(3, 1);
	assert(!a.state && !a.rtp_work.queued);
	cleanup();
}
static void test_constant_and_stale_stop(void)
{
	struct ff_effect c = {
		.type = FF_CONSTANT,
		.id = 6,
		.replay.length = 45,
		.u.constant.level = 0x3fff,
	};
	s16 data[3];

	setup();
	pre[10].level = 0x80;
	assert(aw8624_haptics_upload_effect(&input, &c, NULL) == 0);
	assert(slots[6].activate_mode == AW8624_HAPTIC_ACTIVATE_RAM_LOOP_MODE);
	assert(slots[6].vmax_mv == AW8624_STRONG_MAGNITUDE &&
	       slots[6].duration == 45);
	play(6, 1);
	assert(a.play.vmax_mv == AW8624_STRONG_MAGNITUDE);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	/* First timed keypress starts at unity despite stale constant.level. */
	assert(start_count == 1 && written_gain == AW8624_GAIN_STRONG);

	/* Explicit FF_GAIN updates rescale HAL [0..0x7fff] onto full range. */
	aw8624_haptics_set_gain(&input, 0x4000);
	aw8624_gain_work_routine(&a.gain_work);
	assert(written_gain == ((128 * AW8624_GAIN_STRONG / 128) * 0x8001) / 65535);
	aw8624_haptics_set_gain(&input, 0x7fff);
	aw8624_gain_work_routine(&a.gain_work);
	assert(written_gain == AW8624_GAIN_STRONG);

	/* Stopping playback clears leftover FF_GAIN back to unity. */
	play(6, 0);
	assert(a.ff_gain == 0xffff);

	/* Starting FF_PERIODIC also resets any stale FF_GAIN. */
	a.ff_gain = 0x0202;
	assert(upload(1, 0, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	play(1, 1);
	assert(a.ff_gain == 0xffff);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(written_gain == AW8624_GAIN_MEDIUM);

	/* Stale queued rtp_work must not stop a newer active RAM playback. */
	assert(upload(2, 85, AW8624_STRONG_MAGNITUDE, data) == 0);
	play(2, 1);
	replace_before_request = true;
	stop_reads = 0;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(fw_calls == 0 && start_count == 2 && stop_reads == 0);
	cleanup();
}

static void test_ram_durations(void)
{
	s16 data[3];

	setup();
	assert(AW8624_RAM_DUR_MARGIN_MS == 1U);
	assert(AW8624_RAM_DOUBLE_WAIT_MS == 43U);
	/*
	 * DTBO reports 40 ms for CLICK/DOUBLE_CLICK/TICK; verify realistic
	 * stock SRAM durations (24 kHz) report exact tight timings and keep
	 * stock CLICK (37 ms wave -> 38 ms) strictly below DTBO 40 ms.
	 */
	pre[0].play_rate_us = 40000;
	pre[1].play_rate_us = 40000;
	pre[2].play_rate_us = 40000;
	pre[7].play_rate_us = 25000;
	a.ram_wave_valid_mask =
		(1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) |
		(1u << 8) | (1u << 9) | (1u << 10);
	a.ram_wave_dur_ms[0] = 37; /* CLICK: 874 samples / 24 = 36.42 ms -> 37 ms */
	a.ram_wave_dur_ms[3] = 23; /* THUD */
	a.ram_wave_dur_ms[5] = 31; /* HEAVY_CLICK */
	a.ram_wave_dur_ms[6] = 20; /* TICK (remapped from empty slot 2) */
	a.ram_wave_dur_ms[9] = 17; /* POP / DOUBLE_CLICK pulse */

	/* Direct RAM CLICK (eid 0): 37 ms + 1 ms margin = 38 ms (< 40 ms DTBO). */
	assert(upload(0, 0, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 38 && data[2] < 40);

	/* Empty SRAM TICK (eid 2 -> resolved wave 6): 20 ms + 1 ms = 21 ms. */
	assert(upload(0, 2, AW8624_LIGHT_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 21);

	/* THUD (eid 3 -> wave 3): 23 ms + 1 ms = 24 ms. */
	assert(upload(0, 3, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 24);

	/* Empty SRAM POP (eid 4 -> resolved wave 9): 17 ms + 1 ms = 18 ms. */
	assert(upload(0, 4, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 18);

	/* HEAVY_CLICK (eid 5 -> wave 5): 31 ms + 1 ms = 32 ms. */
	assert(upload(0, 5, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 32);

	/* Synthesized DOUBLE_CLICK (eid 1 -> wave 9 + 43 ms WAIT + wave 9 + 1 ms = 78 ms). */
	assert(upload(0, 1, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 78);

	/* Second DOUBLE_CLICK alias (eid 7) also gets full wait + 2x pulse = 78 ms. */
	assert(upload(0, 7, AW8624_LIGHT_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 78);

	/* Shorter custom SRAM waves also honor the exact 1 ms margin. */
	a.ram_wave_dur_ms[0] = 12;
	a.ram_wave_dur_ms[6] = 8;
	a.ram_wave_dur_ms[9] = 10;
	assert(upload(0, 0, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 13);
	assert(upload(0, 2, AW8624_LIGHT_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 9);
	assert(upload(0, 1, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 64);

	/* When SRAM durations are not yet loaded (0), fall back to DTBO play_rate_us. */
	memset(a.ram_wave_dur_ms, 0, sizeof(a.ram_wave_dur_ms));
	assert(upload(0, 0, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 40);
	assert(upload(0, 1, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 85);
	/* Sub-millisecond DT play_rate_us must never report 0 ms to HAL. */
	pre[0].play_rate_us = 500;
	assert(upload(0, 0, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 25);
	cleanup();
}

static void *upload_while_locked_worker(void *arg)
{
	struct ff_effect c = {
		.type = FF_CONSTANT,
		.id = 5,
		.replay.length = 18,
		.u.constant.level = 0x1000,
	};
	s16 data[3];

	(void)arg;
	assert(upload(3, 0, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(data[1] == 0 && data[2] == 13);
	assert(aw8624_haptics_upload_effect(&input, &c, NULL) == 0);
	return NULL;
}

static void test_nonblocking_upload_under_lock(void)
{
	pthread_t uploader;

	setup();
	a.ram_wave_valid_mask = 1u << 0;
	a.ram_wave_dur_ms[0] = 12;
	a.timer.active = true;
	a.timer.remaining_us = 15000;
	/* Hold aw8624->lock to simulate an in-flight I2C worker; upload must not stall. */
	assert(!pthread_mutex_lock(&a.lock));
	assert(!pthread_create(&uploader, NULL, upload_while_locked_worker, NULL));
	assert(!pthread_join(uploader, NULL));
	assert(!pthread_mutex_unlock(&a.lock));
	assert(slept_us == 0);
	assert(slots[3].effect_type == FF_PERIODIC && slots[3].effect_id == 0 &&
	       slots[3].vmax_mv == AW8624_MEDIUM_MAGNITUDE);
	assert(slots[5].effect_type == FF_CONSTANT && slots[5].duration == 18 &&
	       slots[5].vmax_mv == AW8624_STRONG_MAGNITUDE);
	cleanup();
}

static void test_fast_path_and_rapid_transitions(void)
{
	struct ff_effect c = {
		.type = FF_CONSTANT,
		.id = 4,
		.replay.length = 22,
		.u.constant.level = 0x3fff,
	};
	s16 data[3];

	setup();
	/* Starting from standby skips redundant stop and TRIM_LRA writes. */
	assert(upload(0, 0, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(upload(1, 5, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(upload(2, 85, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(aw8624_haptics_upload_effect(&input, &c, NULL) == 0);
	a.play_mode = AW8624_HAPTIC_STANDBY_MODE;
	a.lra_trim_dirty = false;
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 1 && stop_reads == 0 && upload_lra_calls == 0);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE);

	/*
	 * Stopping active RAM stops the motor immediately, keeps RAM_MODE warm
	 * for 500 ms (duplicate stop is a true no-op that does NOT reset the
	 * 500 ms deadline), then drops cleanly to STANDBY.
	 */
	idle_standby_mod_calls = idle_standby_canceled = 0;
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && upload_lra_calls == 0 &&
	       a.play_mode == AW8624_HAPTIC_RAM_MODE && a.ram_warm_idle &&
	       a.idle_standby_work.queued == 1 &&
	       idle_standby_mod_calls == 1 &&
	       idle_standby_last_delay == AW8624_IDLE_STANDBY_DELAY_MS);
	int cancels_before_dup = idle_standby_canceled;
	int mods_before_dup = idle_standby_mod_calls;

	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && upload_lra_calls == 0 &&
	       a.play_mode == AW8624_HAPTIC_RAM_MODE && a.ram_warm_idle &&
	       a.idle_standby_work.queued == 1 &&
	       idle_standby_canceled == cancels_before_dup &&
	       idle_standby_mod_calls == mods_before_dup);
	aw8624_idle_standby_work_routine(&a.idle_standby_work.work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && upload_lra_calls == 0);

	/* RTP marks TRIM_LRA dirty; I2C failure preserves dirty flag until write succeeds. */
	play(2, 1);
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(a.lra_trim_dirty && upload_lra_calls == 1 &&
	       upload_lra_last_mode == OSC_CALI);
	upload_lra_error = -EIO;
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.lra_trim_dirty && upload_lra_calls == 2 &&
	       upload_lra_last_mode == F0_CALI);
	upload_lra_error = 0;
	play(1, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(!a.lra_trim_dirty && upload_lra_calls == 3 &&
	       upload_lra_last_mode == F0_CALI);
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(upload_lra_calls == 3);

	/* Missing-RTP fallback restores F0_CALI before playing RAM click. */
	play(2, 1);
	fw_error = -ENOENT;
	fw_delay_ms = 10;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(!a.lra_trim_dirty && upload_lra_last_mode == F0_CALI);
	fw_error = 0;
	fw_delay_ms = 0;

	/*
	 * Rapid val=0 -> val=1 arriving mid-stop: first worker starts slot 1,
	 * second queued worker for the same play_generation must NOT double-fire.
	 */
	start_count = 0;
	stop_reads = 0;
	play(0, 0);
	play_arrives_during_stop = true;
	play_during_stop_slot = 1;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 1 && stop_reads == 1 && a.effect_id == 5);
	/* Simulate the re-queued worker firing immediately after. */
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 1 && stop_reads == 1);

	/*
	 * Sysfs activate_store & activate_test_store after FF playback must
	 * advance play_generation so deduplication never drops sysfs plays.
	 */
	struct device sysdev = { .drvdata = &a };
	struct device_attribute sysattr = { 0 };

	assert(a.play_generation > 0 && a.last_play_gen == a.play_generation);
	start_count = 0;
	assert(aw8624_activate_store(&sysdev, &sysattr, "1", 1) == 1);
	assert(a.play_generation != a.last_play_gen);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 1 && a.last_play_gen == a.play_generation);

	start_count = 0;
	a.timer.active = false;
	assert(aw8624_activate_test_store(&sysdev, &sysattr, "35", 2) == 2);
	assert(a.play_generation != a.last_play_gen);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 1 && a.timer.active && a.timer.remaining_us == 35000);

	/*
	 * Timed FF_CONSTANT preempted mid-start by a newer play_generation must
	 * not arm a stale hrtimer; if stopped mid-start, stop runs outside event_lock.
	 */
	a.timer.active = false;
	play(4, 1);
	preempt_during_repeat_start = true;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(!a.timer.active && a.play_mode == AW8624_HAPTIC_RAM_LOOP_MODE);

	a.timer.active = false;
	stop_reads = 0;
	play(4, 1);
	stop_during_repeat_start = true;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(!a.timer.active && stop_reads >= 1 &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE && a.last_play_gen == 0);

	/* Normal FF_CONSTANT arms timer under event_lock; timer expiry stops cleanly. */
	hrtimer_start_event_lock_depth = 0;
	play(4, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.timer.active && hrtimer_start_event_lock_depth == 1 &&
	       a.timer.remaining_us == 22000 && a.last_play_gen == a.play_generation);
	a.state = 0; /* Simulates aw8624_vibrator_timer_func() without incrementing play_generation. */
	stop_reads = 0;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && a.play_mode == AW8624_HAPTIC_STANDBY_MODE &&
	       a.last_play_gen == 0);

	/* play_generation wraparound skips 0 sentinel in both playback & block_new_effects. */
	a.play_generation = UINT_MAX;
	play(0, 1);
	assert(a.play_generation == 1);
	a.play_generation = UINT_MAX;
	aw8624_block_new_effects(&a);
	assert(a.play_generation == 1);
	cleanup();
}

static void test_vbat_async_cache(void)
{
	setup();
	assert(AW8624_VBAT_CACHE_MS == 60000);
	assert(AW8624_VBAT_REFRESH_DELAY_MS >= 1000);
	a.ram_vbat_comp = AW8624_HAPTIC_RAM_VBAT_COMP_ENABLE;
	a.vbat = 4100;
	a.vbat_updated_at = 0;

	/* Fresh cache (< 60 s): zero ADC polls and zero deferred work. */
	jiffies = 0;
	aw8624_haptic_ram_vbat_comp(&a, true);
	jiffies = AW8624_VBAT_CACHE_MS - 1;
	aw8624_haptic_ram_vbat_comp(&a, true);
	assert(get_vbat_calls == 0 && vbat_work_mod_calls == 0);

	/* Stale cache (>= 60 s): defer to vbat_work instead of blocking typing. */
	jiffies = AW8624_VBAT_CACHE_MS;
	aw8624_haptic_ram_vbat_comp(&a, true);
	assert(get_vbat_calls == 0 && vbat_work_mod_calls == 1 &&
	       vbat_work_last_delay == AW8624_VBAT_REFRESH_DELAY_MS);

	/* vbat_work skips while playing, active mode, or suspended. */
	a.state = 1;
	a.play_mode = AW8624_HAPTIC_STANDBY_MODE;
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 0);

	a.state = 0;
	a.play_mode = AW8624_HAPTIC_RAM_MODE;
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 0);

	a.play_mode = AW8624_HAPTIC_STANDBY_MODE;
	a.suspended = true;
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 0);
	a.suspended = false;

	/* Transient I2C error inside vbat_work must NOT advance vbat_updated_at. */
	get_vbat_error = -EIO;
	jiffies = AW8624_VBAT_CACHE_MS + 500;
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 1 && a.vbat == 4100 && a.vbat_updated_at == 0);
	get_vbat_error = 0;

	/* Idle standby: vbat_work refreshes vbat and updates cache timestamp. */
	get_vbat_next = 3850;
	jiffies = AW8624_VBAT_CACHE_MS + 1000;
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 2 && a.vbat == 3850 &&
	       a.vbat_updated_at == AW8624_VBAT_CACHE_MS + 1000);

	/* Subsequent plays within 60 s do not reschedule vbat_work. */
	jiffies = a.vbat_updated_at + AW8624_VBAT_CACHE_MS - 1;
	aw8624_haptic_ram_vbat_comp(&a, true);
	assert(vbat_work_mod_calls == 1);

	/* Uninitialized vbat (0) also defers instead of blocking playback. */
	a.vbat = 0;
	aw8624_haptic_ram_vbat_comp(&a, true);
	assert(get_vbat_calls == 2 && vbat_work_mod_calls == 2);
	cleanup();
}

static void test_i2c_fast_path_ops(void)
{
	setup();
	/*
	 * play_mode() must combine PLAY_MODE and ACTIVE into ONE SYSCTRL RMW
	 * while preserving unrelated upper bits (e.g. WAVDAT_MODE = 0x40).
	 */
	mock_regs[AW8624_REG_SYSCTRL] = 0x41; /* 1X | RAM | STANDBY */
	mock_regs[AW8624_REG_SYSINTM] = AW8624_BIT_SYSINTM_UVLO_OFF;
	reset_i2c_stats();
	aw8624_haptic_play_mode(&a, AW8624_HAPTIC_RAM_MODE);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE && !a.ram_warm_idle);
	assert(reg_read_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_SYSCTRL] == 1);
	assert(mock_regs[AW8624_REG_SYSCTRL] == 0x40);
	assert((a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) &&
	       a.ram_cache.sysctrl == 0x40);
	assert(reg_read_count[AW8624_REG_SYSINT] == 1);
	assert(reg_read_count[AW8624_REG_SYSINTM] == 1 &&
	       reg_write_count[AW8624_REG_SYSINTM] == 1);
	assert((mock_regs[AW8624_REG_SYSINTM] & AW8624_BIT_SYSINTM_UVLO_OFF) == 0);

	/* start() when already active must NOT re-run active() or read GO. */
	reset_i2c_stats();
	start_count = 0;
	aw8624_haptic_start(&a);
	assert(start_count == 1);
	assert(i2c_read_total == 0 && i2c_write_total == 1);
	assert(reg_write_count[AW8624_REG_GO] == 1 &&
	       mock_regs[AW8624_REG_GO] == AW8624_BIT_GO_ENABLE);

	/* play_go(false) uses a direct 1-byte write with zero reads. */
	reset_i2c_stats();
	assert(aw8624_haptic_play_go(&a, false) == 0);
	assert(i2c_read_total == 0 && i2c_write_total == 1);
	assert(reg_write_count[AW8624_REG_GO] == 1 &&
	       mock_regs[AW8624_REG_GO] == AW8624_BIT_GO_DISABLE);

	/* RTP, CONT, TRIG, RAM_LOOP each set PLAY_MODE | ACTIVE in 1 SYSCTRL RMW
	 * and clear AW8624_RAM_CACHE_SYSCTRL.
	 */
	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, AW8624_HAPTIC_RTP_MODE) == 0);
	assert(reg_read_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       mock_regs[AW8624_REG_SYSCTRL] == (0x40 | AW8624_BIT_SYSCTRL_PLAY_MODE_RTP) &&
	       (a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) == 0);

	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, AW8624_HAPTIC_CONT_MODE) == 0);
	assert(reg_read_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       mock_regs[AW8624_REG_SYSCTRL] == (0x40 | AW8624_BIT_SYSCTRL_PLAY_MODE_CONT) &&
	       (a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) == 0);

	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, AW8624_HAPTIC_TRIG_MODE) == 0);
	assert(reg_read_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       mock_regs[AW8624_REG_SYSCTRL] == 0x40 &&
	       (a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) == 0);

	/* STANDBY sets UVLO_OFF, sets SYSCTRL STANDBY, and clears SYSCTRL cache. */
	a.ram_cache.valid |= AW8624_RAM_CACHE_SYSCTRL;
	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, AW8624_HAPTIC_STANDBY_MODE) == 0);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE);
	assert((a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) == 0);
	assert((mock_regs[AW8624_REG_SYSINTM] & AW8624_BIT_SYSINTM_UVLO_OFF) != 0);
	assert(mock_regs[AW8624_REG_SYSCTRL] == 0x41);

	/* STANDBY on SYSCTRL read failure must NOT clobber WAVDAT_MODE to 0. */
	mock_regs[AW8624_REG_SYSCTRL] = 0x40;
	i2c_fail_read_reg = AW8624_REG_SYSCTRL;
	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, AW8624_HAPTIC_STANDBY_MODE) < 0);
	assert(reg_write_count[AW8624_REG_SYSCTRL] == 0 && mock_regs[AW8624_REG_SYSCTRL] == 0x40);
	i2c_fail_read_reg = -1;
	mock_regs[AW8624_REG_SYSCTRL] = 0x41;

	/* start() called directly from STANDBY still wakes via active() first. */
	reset_i2c_stats();
	start_count = 0;
	aw8624_haptic_start(&a);
	assert(start_count == 1);
	assert(reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       mock_regs[AW8624_REG_SYSCTRL] == 0x40);
	assert(reg_read_count[AW8624_REG_SYSINT] == 1);
	assert(reg_write_count[AW8624_REG_SYSINTM] == 1);
	assert(reg_read_count[AW8624_REG_GO] == 0 && reg_write_count[AW8624_REG_GO] == 1);

	/* SYSCTRL read failure must NOT overwrite SYSCTRL, claim active, or unmask UVLO. */
	a.play_mode = AW8624_HAPTIC_STANDBY_MODE;
	a.ram_cache.valid = AW8624_RAM_CACHE_SYSCTRL;
	mock_regs[AW8624_REG_SYSCTRL] = 0x41;
	mock_regs[AW8624_REG_SYSINTM] = AW8624_BIT_SYSINTM_UVLO_OFF;
	i2c_fail_read_reg = AW8624_REG_SYSCTRL;
	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, AW8624_HAPTIC_RAM_MODE) < 0);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE);
	assert(reg_write_count[AW8624_REG_SYSCTRL] == 0);
	assert(mock_regs[AW8624_REG_SYSCTRL] == 0x41);
	assert((mock_regs[AW8624_REG_SYSINTM] & AW8624_BIT_SYSINTM_UVLO_OFF) != 0);
	assert((a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) == 0);

	/* Failed wake in play_ram / rtp_work / RAM_LOOP / CONT aborts before GO=1 or hrtimer. */
	reset_i2c_stats();
	start_count = 0;
	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(start_count == 0 && reg_write_count[AW8624_REG_GO] == 0 &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE);

	s16 data[3];
	assert(upload(2, 85, AW8624_STRONG_MAGNITUDE, data) == 0);
	play(2, 1);
	reset_i2c_stats();
	start_count = 0;
	fw_calls = 0;
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(fw_calls == 1 && start_count == 0 &&
	       mock_regs[AW8624_REG_GO] == AW8624_BIT_GO_DISABLE &&
	       !wake_active && a.play_mode == AW8624_HAPTIC_STANDBY_MODE);

	a.state = 1;
	a.activate_mode = AW8624_HAPTIC_ACTIVATE_RAM_LOOP_MODE;
	a.effect_id = a.info.effect_id_boundary;
	a.duration = 25;
	a.timer.active = false;
	a.play_generation++;
	start_count = 0;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 0 && !a.timer.active &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE);

	a.activate_mode = AW8624_HAPTIC_ACTIVATE_CONT_MODE;
	a.play_generation++;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(start_count == 0 && !a.timer.active &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE);
	i2c_fail_read_reg = -1;

	/* Invalid play_mode returns -EINVAL and does not touch hardware registers. */
	reset_i2c_stats();
	assert(aw8624_haptic_play_mode(&a, 99) == -EINVAL);
	assert(i2c_read_total == 0 && i2c_write_total == 0);
	cleanup();
}

static void test_ram_cache_and_invalidation(void)
{
	struct ff_effect c = {
		.type = FF_CONSTANT,
		.id = 4,
		.replay.length = 20,
		.u.constant.level = 0x3fff,
	};
	struct device sysdev = {.drvdata = &a};
	struct device_attribute sysattr = {0};
	s16 data[3];

	setup();
	a.ram_wave_valid_mask =
		(1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 9);
	assert(upload(0, 0, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(upload(1, 5, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(upload(2, 1, AW8624_STRONG_MAGNITUDE, data) == 0); /* double click */
	assert(upload(3, 0, AW8624_LIGHT_MAGNITUDE, data) == 0);
	assert(aw8624_haptics_upload_effect(&input, &c, NULL) == 0);

	/* Cold RAM play: SYSCTRL wake MUST precede WAVSEQ/WAVLOOP/DATDBG, GO=1 LAST. */
	reset_i2c_stats();
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(i2c_log_len >= 9);
	int sysctrl_idx = -1, seq0_idx = -1, gain_idx = -1, go_idx = -1;

	for (unsigned int i = 0; i < i2c_log_len; i++) {
		if (!i2c_log[i].is_write)
			continue;
		if (i2c_log[i].reg == AW8624_REG_SYSCTRL && sysctrl_idx < 0)
			sysctrl_idx = (int)i;
		if (i2c_log[i].reg == AW8624_REG_WAVSEQ1 && seq0_idx < 0)
			seq0_idx = (int)i;
		if (i2c_log[i].reg == AW8624_REG_DATDBG && gain_idx < 0)
			gain_idx = (int)i;
		if (i2c_log[i].reg == AW8624_REG_GO)
			go_idx = (int)i;
	}
	assert(sysctrl_idx >= 0 && seq0_idx > sysctrl_idx &&
	       gain_idx > seq0_idx && go_idx == (int)i2c_log_len - 1);
	assert(reg_write_count[AW8624_REG_WAVSEQ1] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ2] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ3] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ4] == 0);
	assert(reg_write_count[AW8624_REG_WAVLOOP1] == 1 &&
	       reg_write_count[AW8624_REG_WAVLOOP2] == 1 &&
	       reg_read_count[AW8624_REG_WAVLOOP1] == 0 &&
	       reg_read_count[AW8624_REG_WAVLOOP2] == 0);
	assert(reg_write_count[AW8624_REG_DATDBG] == 1 &&
	       mock_regs[AW8624_REG_DATDBG] == AW8624_GAIN_MEDIUM);

	/* Warm repeat of identical effect & gain: ONLY 2 I2C writes (SYSCTRL + GO). */
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.play_mode == AW8624_HAPTIC_RAM_MODE);
	reset_i2c_stats();
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(i2c_read_total == 0 && i2c_write_total == 2);
	assert(reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       mock_regs[AW8624_REG_SYSCTRL] == 0x40);
	assert(reg_write_count[AW8624_REG_GO] == 1 &&
	       mock_regs[AW8624_REG_GO] == AW8624_BIT_GO_ENABLE);

	/* Warm play with DIFFERENT single effect (same gain): ONLY SYSCTRL + WAVSEQ1 + GO. */
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	reset_i2c_stats();
	play(1, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(i2c_read_total == 0 && i2c_write_total == 3);
	assert(reg_write_count[AW8624_REG_WAVSEQ1] == 1 &&
	       mock_regs[AW8624_REG_WAVSEQ1] == 6);
	assert(reg_write_count[AW8624_REG_WAVSEQ2] == 0 &&
	       reg_write_count[AW8624_REG_WAVSEQ3] == 0 &&
	       reg_write_count[AW8624_REG_WAVLOOP1] == 0 &&
	       reg_write_count[AW8624_REG_WAVLOOP2] == 0 &&
	       reg_write_count[AW8624_REG_DATDBG] == 0);

	/* Warm play with DIFFERENT gain (same effect): ONLY SYSCTRL + WAVSEQ1 + DATDBG + GO. */
	play(1, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	reset_i2c_stats();
	play(3, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(i2c_read_total == 0 && i2c_write_total == 4);
	assert(reg_write_count[AW8624_REG_WAVSEQ1] == 1 &&
	       reg_write_count[AW8624_REG_DATDBG] == 1 &&
	       mock_regs[AW8624_REG_DATDBG] == AW8624_GAIN_LIGHT);

	/* Double click caches WAVSEQ1..4; subsequent double click hits all 7 regs. */
	play(3, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	reset_i2c_stats();
	play(2, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(mock_regs[AW8624_REG_WAVSEQ1] == 10 &&
	       mock_regs[AW8624_REG_WAVSEQ2] == (AW8624_BIT_WAVSEQ2_WAIT | 2) &&
	       mock_regs[AW8624_REG_WAVSEQ3] == 10 &&
	       mock_regs[AW8624_REG_WAVSEQ4] == 0 &&
	       mock_regs[AW8624_REG_DATDBG] == AW8624_GAIN_STRONG);
	assert(reg_write_count[AW8624_REG_WAVSEQ4] == 1);
	play(2, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	reset_i2c_stats();
	play(2, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(i2c_read_total == 0 && i2c_write_total == 2);

	/* Single -> Double again reuses cached WAVSEQ4 == 0 (never rewrites WAVSEQ4). */
	play(2, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	reset_i2c_stats();
	play(2, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(reg_write_count[AW8624_REG_WAVSEQ1] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ2] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ3] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ4] == 0);

	/* Transient I2C write errors must NOT poison cache (next play retries). */
	play(2, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	i2c_fail_write_reg = AW8624_REG_DATDBG;
	play(3, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert((a.ram_cache.valid & AW8624_RAM_CACHE_GAIN) == 0);
	assert(mock_regs[AW8624_REG_DATDBG] == AW8624_GAIN_STRONG);
	i2c_fail_write_reg = -1;
	play(3, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	reset_i2c_stats();
	play(3, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(reg_write_count[AW8624_REG_DATDBG] == 1 &&
	       mock_regs[AW8624_REG_DATDBG] == AW8624_GAIN_LIGHT &&
	       (a.ram_cache.valid & AW8624_RAM_CACHE_GAIN));

	/* SYSCTRL warm wake write error clears SYSCTRL cache and falls back cleanly. */
	play(3, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	i2c_fail_write_reg = AW8624_REG_SYSCTRL;
	start_count = 0;
	play(3, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert((a.ram_cache.valid & AW8624_RAM_CACHE_SYSCTRL) == 0 &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE && start_count == 0);
	i2c_fail_write_reg = -1;

	/* Verify complete cache invalidation on EVERY required trigger. */
	/* 1. RAM_LOOP_MODE */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0);
	play(4, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_RAM_LOOP_MODE && a.ram_cache.valid == 0);

	/* 2. haptic_audio PLAY_ENABLE & PLAY_GAIN */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert((a.ram_cache.valid & (AW8624_RAM_CACHE_SEQ0 | AW8624_RAM_CACHE_LOOP0 |
				     AW8624_RAM_CACHE_GAIN)) ==
	       (AW8624_RAM_CACHE_SEQ0 | AW8624_RAM_CACHE_LOOP0 | AW8624_RAM_CACHE_GAIN));
	a.haptic_audio.cnt = 0;
	a.haptic_audio.data[0] = (struct haptic_ctr){
		.cmd = AW8624_HAPTIC_CMD_ENABLE,
		.play = AW8624_HAPTIC_PLAY_ENABLE,
		.wavseq = 3,
		.loop = 1,
		.gain = 0x50,
	};
	aw8624_haptic_audio_work_routine(&a.haptic_audio.work);
	assert((a.ram_cache.valid & (AW8624_RAM_CACHE_SEQ0 | AW8624_RAM_CACHE_LOOP0 |
				     AW8624_RAM_CACHE_GAIN)) == 0);
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid & AW8624_RAM_CACHE_GAIN);
	a.haptic_audio.cnt = 0;
	a.haptic_audio.data[0] = (struct haptic_ctr){
		.cmd = AW8624_HAPTIC_CMD_ENABLE,
		.play = AW8624_HAPTIC_PLAY_GAIN,
		.gain = 0x30,
	};
	aw8624_haptic_audio_work_routine(&a.haptic_audio.work);
	assert((a.ram_cache.valid & AW8624_RAM_CACHE_GAIN) == 0);

	/* 3. sysfs reg_store drops warm-idle cleanly into STANDBY before raw write. */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0 && a.ram_warm_idle && a.idle_standby_work.queued == 1);
	assert(aw8624_i2c_reg_store(&sysdev, &sysattr, "07 02", 5) == 5);
	assert(a.ram_cache.valid == 0 && !a.ram_warm_idle && !a.idle_standby_work.queued &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE &&
	       (mock_regs[AW8624_REG_SYSCTRL] & AW8624_BIT_SYSCTRL_STANDBY) != 0 &&
	       (mock_regs[AW8624_REG_SYSINTM] & AW8624_BIT_SYSINTM_UVLO_OFF) != 0 &&
	       mock_regs[AW8624_REG_WAVSEQ1] == 0x02);

	/* Raw write to SYSCTRL itself while warm-idle still takes effect after STANDBY. */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.idle_standby_work.queued == 1);
	assert(aw8624_i2c_reg_store(&sysdev, &sysattr, "04 40", 5) == 5);
	assert(a.ram_cache.valid == 0 && !a.ram_warm_idle && !a.idle_standby_work.queued &&
	       mock_regs[AW8624_REG_SYSCTRL] == 0x40);

	/* 4. sysfs seq_store */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0);
	assert(aw8624_seq_store(&sysdev, &sysattr, "0 3", 3) == 3);
	assert(a.ram_cache.valid == 0);

	/* 5. sysfs loop_store */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0);
	assert(aw8624_loop_store(&sysdev, &sysattr, "0 2", 3) == 3);
	assert(a.ram_cache.valid == 0);

	/* 6. sysfs gain_store */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0);
	assert(aw8624_gain_store(&sysdev, &sysattr, "0x55", 4) == 4);
	assert(a.ram_cache.valid == 0);

	/* 7. sysfs ulevel_store */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0);
	assert(aw8624_ulevel_store(&sysdev, &sysattr, "96", 2) == 2);
	assert(a.ram_cache.valid == 0 && a.ulevel == 96);
	assert(aw8624_ulevel_store(&sysdev, &sysattr, "128", 3) == 3);

	/* 8. sysfs index_store */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0);
	assert(aw8624_index_store(&sysdev, &sysattr, "2", 1) == 1);
	assert(a.ram_cache.valid == 0);

	/* 9. softreset */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0 && a.ram_warm_idle && a.idle_standby_work.queued == 1);
	aw8624_haptic_softreset(&a);
	assert(a.ram_cache.valid == 0 && !a.ram_warm_idle && !a.idle_standby_work.queued &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE &&
	       mock_regs[AW8624_REG_ID] == 0xAA);

	/* 10. recover_work (both success and read_chipid failure paths) */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0 && a.ram_warm_idle && a.idle_standby_work.queued == 1);
	aw8624_recover_work(&a.recover_work);
	assert(!a.idle_standby_work.queued && !a.ram_warm_idle &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE && a.ram_cache.valid == 0 &&
	       recover_read_chipid_calls == 1 && recover_chip_init_calls == 1);

	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	recover_read_chipid_err = -EINVAL;
	aw8624_recover_work(&a.recover_work);
	assert(!a.idle_standby_work.queued && !a.ram_warm_idle &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE && a.ram_cache.valid == 0);
	recover_read_chipid_err = 0;

	/* 11. Rate-limited fault IRQ invalidates cache lock-free (no recover_work needed). */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_cache.valid != 0 && a.ram_warm_idle);
	/* Place recover_after in the future so aw8624_schedule_recovery skips queueing. */
	a.recover_work.queued = 0;
	a.recover_after = jiffies + AW8624_RECOVER_INTERVAL_MS;
	mock_regs[AW8624_REG_SYSINT] = AW8624_BIT_SYSINT_UVLI;
	/* Must not take aw8624->lock (simulate lock held by rtp_work). */
	mutex_lock(&a.lock);
	assert(aw8624_irq(0, &a) == IRQ_HANDLED);
	mutex_unlock(&a.lock);
	mock_regs[AW8624_REG_SYSINT] = 0;
	assert(a.recover_work.queued == 0 && atomic_read(&a.ram_cache_stale) == 1);

	/* Next play consumes ram_cache_stale, skips warm shortcut, rewrites all RAM regs. */
	reset_i2c_stats();
	stop_reads = 0;
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(atomic_read(&a.ram_cache_stale) == 0 && stop_reads == 1);
	assert(reg_read_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_WAVSEQ1] == 1 &&
	       reg_write_count[AW8624_REG_WAVLOOP1] == 1 &&
	       reg_write_count[AW8624_REG_DATDBG] == 1 &&
	       reg_write_count[AW8624_REG_GO] == 2);

	/* Fault IRQ during warm-idle + stop drops immediately to STANDBY (no warm re-arm). */
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.idle_standby_work.queued == 1);
	mock_regs[AW8624_REG_SYSINT] = AW8624_BIT_SYSINT_UVLI;
	assert(aw8624_irq(0, &a) == IRQ_HANDLED);
	mock_regs[AW8624_REG_SYSINT] = 0;
	idle_standby_mod_calls = 0;
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       a.ram_cache.valid == 0 && idle_standby_mod_calls == 0);

	/* Fault IRQ during warm-idle + idle_standby_work enters STANDBY and wipes cache. */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.ram_cache.valid != 0);
	mock_regs[AW8624_REG_SYSINT] = AW8624_BIT_SYSINT_UVLI;
	assert(aw8624_irq(0, &a) == IRQ_HANDLED);
	mock_regs[AW8624_REG_SYSINT] = 0;
	aw8624_idle_standby_work_routine(&a.idle_standby_work.work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       a.ram_cache.valid == 0 && atomic_read(&a.ram_cache_stale) == 0);
	cleanup();
}

static void test_warm_standby_grace_window_and_races(void)
{
	struct ff_effect c = {
		.type = FF_CONSTANT,
		.id = 4,
		.replay.length = 25,
		.u.constant.level = 0x3fff,
	};
	s16 data[3];

	setup();
	assert(AW8624_IDLE_STANDBY_DELAY_MS == 500);
	assert(AW8624_IDLE_STANDBY_DELAY_MS < AW8624_VBAT_REFRESH_DELAY_MS);
	a.ram_vbat_comp = AW8624_HAPTIC_RAM_VBAT_COMP_ENABLE;
	a.vbat = 4200;
	a.vbat_updated_at = 0;
	assert(upload(0, 0, AW8624_MEDIUM_MAGNITUDE, data) == 0);
	assert(upload(1, 5, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(upload(2, 85, AW8624_STRONG_MAGNITUDE, data) == 0);
	assert(aw8624_haptics_upload_effect(&input, &c, NULL) == 0);

	/* Typing burst: Tap 1 (cold), Off 1 (warm-idle 500ms), Tap 2 (2-write fast path). */
	jiffies = AW8624_VBAT_CACHE_MS;
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE && !a.ram_warm_idle);
	assert(vbat_work_mod_calls == 1 && vbat_work_last_delay == AW8624_VBAT_REFRESH_DELAY_MS);

	reset_i2c_stats();
	stop_reads = 0;
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && reg_write_count[AW8624_REG_GO] == 1 &&
	       mock_regs[AW8624_REG_GO] == AW8624_BIT_GO_DISABLE);
	assert(reg_write_count[AW8624_REG_SYSCTRL] == 0 &&
	       reg_write_count[AW8624_REG_SYSINTM] == 0);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE && a.ram_warm_idle);
	assert(a.idle_standby_work.queued == 1 &&
	       idle_standby_last_delay == AW8624_IDLE_STANDBY_DELAY_MS);

	/* Tap 2 within 500 ms cancels idle_standby_work and uses 2-byte fast path. */
	reset_i2c_stats();
	stop_reads = 0;
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(!a.idle_standby_work.queued && !a.ram_warm_idle && stop_reads == 0);
	assert(i2c_read_total == 0 && i2c_write_total == 2);

	/* Back-to-back Tap 3 (val=1 without val=0) stops motor without standby toggle. */
	reset_i2c_stats();
	stop_reads = 0;
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && reg_write_count[AW8624_REG_SYSINTM] == 0 &&
	       reg_read_count[AW8624_REG_SYSINT] == 0 &&
	       reg_write_count[AW8624_REG_SYSCTRL] == 1 &&
	       reg_write_count[AW8624_REG_GO] == 2);

	/* Off 3 arms 500 ms grace window; duplicate stop must NOT reset deadline. */
	idle_standby_mod_calls = idle_standby_canceled = 0;
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.play_mode == AW8624_HAPTIC_RAM_MODE &&
	       idle_standby_mod_calls == 1);
	int warm_cancels = idle_standby_canceled;

	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.play_mode == AW8624_HAPTIC_RAM_MODE &&
	       idle_standby_mod_calls == 1 && idle_standby_canceled == warm_cancels);
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 0);

	/* Redundant stop after suspended=true cancels warm-idle and forces STANDBY. */
	a.suspended = true;
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       !a.idle_standby_work.queued);
	a.suspended = false;

	/* Re-enter warm-idle so subsequent standby & vbat tests run cleanly. */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.play_mode == AW8624_HAPTIC_RAM_MODE);

	/* Race guards on idle_standby_work: active state, suspended, shutting_down skip. */
	a.state = 1;
	aw8624_idle_standby_work_routine(&a.idle_standby_work.work);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE && a.ram_warm_idle);
	a.state = 0;
	a.suspended = true;
	aw8624_idle_standby_work_routine(&a.idle_standby_work.work);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE && a.ram_warm_idle);
	a.suspended = false;
	a.shutting_down = true;
	aw8624_idle_standby_work_routine(&a.idle_standby_work.work);
	assert(a.play_mode == AW8624_HAPTIC_RAM_MODE && a.ram_warm_idle);
	a.shutting_down = false;

	/* At 500 ms, idle_standby_work transitions to STANDBY while keeping seq/loop/gain cache. */
	reset_i2c_stats();
	aw8624_idle_standby_work_routine(&a.idle_standby_work.work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle);
	assert((mock_regs[AW8624_REG_SYSCTRL] & AW8624_BIT_SYSCTRL_STANDBY) != 0);
	assert((mock_regs[AW8624_REG_SYSINTM] & AW8624_BIT_SYSINTM_UVLO_OFF) != 0);
	assert((a.ram_cache.valid & (AW8624_RAM_CACHE_SEQ0 | AW8624_RAM_CACHE_LOOP0 |
				     AW8624_RAM_CACHE_GAIN)) ==
	       (AW8624_RAM_CACHE_SEQ0 | AW8624_RAM_CACHE_LOOP0 | AW8624_RAM_CACHE_GAIN));

	/* At 1000 ms, vbat_work sees STANDBY and refreshes vbat cleanly. */
	get_vbat_next = 3900;
	aw8624_vbat_work_routine(&a.vbat_work.work);
	assert(get_vbat_calls == 1 && a.vbat == 3900);

	/* Cold Tap 4 after standby still hits WAVSEQ/WAVLOOP cache, updates only DATDBG for new vbat. */
	reset_i2c_stats();
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(reg_write_count[AW8624_REG_WAVSEQ1] == 0 &&
	       reg_write_count[AW8624_REG_WAVLOOP1] == 0 &&
	       reg_write_count[AW8624_REG_DATDBG] == 1 &&
	       reg_write_count[AW8624_REG_GO] == 1);

	/* Stop failure (-ETIMEDOUT) during RAM off must NOT keep warm-idle; forces STANDBY + recover. */
	stop_reads = 0;
	stop_active_reads = 1000;
	a.recover_work.queued = 0;
	jiffies += AW8624_RECOVER_INTERVAL_MS;
	idle_standby_mod_calls = 0;
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       a.ram_cache.valid == 0 && idle_standby_mod_calls == 0 &&
	       a.recover_work.queued == 1);
	stop_active_reads = 0;

	/* Suspend arriving mid-stop_motor() forces immediate STANDBY, never arms idle_standby_work. */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	idle_standby_mod_calls = 0;
	play(0, 0);
	suspend_arrives_during_stop = true;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       idle_standby_mod_calls == 0);
	a.suspended = false;

	/* Non-RAM modes (RAM_LOOP, CONT, RTP) NEVER enter warm-standby on stop. */
	idle_standby_mod_calls = 0;
	play(4, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_RAM_LOOP_MODE);
	play(4, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       idle_standby_mod_calls == 0);

	a.state = 1;
	a.activate_mode = AW8624_HAPTIC_ACTIVATE_CONT_MODE;
	a.duration = 20;
	a.play_generation++;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_CONT_MODE);
	a.state = 0;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       idle_standby_mod_calls == 0);

	/* Out-of-range effect_id or unknown mode arriving while warm-idle forces STANDBY (no leak). */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.idle_standby_work.queued == 1);
	a.state = 1;
	a.activate_mode = AW8624_HAPTIC_ACTIVATE_RAM_MODE;
	a.effect_id = 999;
	a.play_generation++;
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.play_mode == AW8624_HAPTIC_STANDBY_MODE && !a.ram_warm_idle &&
	       !a.idle_standby_work.queued);

	/* RTP play arriving while warm-idle cleanly exits warm-idle without double motor stop. */
	play(0, 1);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(a.ram_warm_idle && a.idle_standby_work.queued == 1);
	stop_reads = 0;
	play(2, 1);
	aw8624_rtp_work_routine(&a.rtp_work);
	assert(a.play_mode == AW8624_HAPTIC_RTP_MODE && !a.ram_warm_idle &&
	       !a.idle_standby_work.queued && stop_reads == 0);
	cleanup();
}

int main(void)
{
	test_stop_delay();
	test_routing();
	test_gain_and_slots();
	test_ram_gain();
	test_ram_durations();
	test_nonblocking_upload_under_lock();
	test_fast_path_and_rapid_transitions();
	test_vbat_async_cache();
	test_i2c_fast_path_ops();
	test_ram_cache_and_invalidation();
	test_warm_standby_grace_window_and_races();
	test_timed_playback();
	test_firmware_worker();
	test_quiesce();
	test_constant_and_stale_stop();
	puts("AW8624 extracted-code tests: routing, slots, gain, timer, fast-path, cache, warm-standby, durations, vbat and RTP fallback passed");
	return 0;
}
