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
#define mutex_lock(l) assert(pthread_mutex_lock(l) == 0)
#define mutex_unlock(l) assert(pthread_mutex_unlock(l) == 0)
#define atomic_read(a) (*(a))
#define atomic_set(a, v) (*(a) = (v))
#define atomic_inc_return(a) (++*(a))
#define wait_event_interruptible(q, condition) (mock_wait(q, !!(condition)))
#define wake_up_interruptible(q) ((void)(q))
#define VIB_FUNC_ENTER()                                                                           \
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
#define MSEC_PER_SEC 1000
#define AW8624_GAIN_FULL 0x80
#define AW8624_GAIN_LIGHT 0x44
#define AW8624_GAIN_MEDIUM 0x6C
#define AW8624_GAIN_STRONG 0x74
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
#define AW8624_BIT_SYSINT_OVI (1 << 6)
#define AW8624_BIT_SYSINT_UVLI (1 << 5)
#define AW8624_BIT_SYSINT_OCDI (1 << 2)
#define AW8624_BIT_SYSINT_OTI (1 << 1)
#define AW8624_MAX_RAM_WAVES 16
#define AW8624_BIT_WAVSEQ2_WAIT (1 << 7)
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
#define AW8624_HAPTIC_CONT_MODE 4
#define AW8624_HAPTIC_RAM_LOOP_MODE 5
#define AW8624_HAPTIC_ACTIVATE_RAM_MODE 0
#define AW8624_HAPTIC_ACTIVATE_CONT_MODE 1
#define AW8624_HAPTIC_ACTIVATE_RTP_MODE 2
#define AW8624_HAPTIC_ACTIVATE_RAM_LOOP_MODE 3
#define AW8624_REG_GLB_STATE 0x01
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
	struct { struct hrtimer timer; struct work_struct work; } haptic_audio;
	struct work_struct vibrator_work, rtp_work, gain_work, recover_work;
	struct delayed_work vbat_work;
	void *work_queue, *dev;
	int effects_count, osc_cali_run, effect_type, effect_id, duration, test_val;
	int activate_mode, state, play_mode, ulevel;
	unsigned int rtp_file_num, rtp_cnt;
	u32 play_generation, last_play_gen;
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
	int wait_q, stop_wait_q;
};
#define AW8624_RTP_NAME_MAX 64
/* EXTRACT_RTP_TABLE */
static struct aw8624_container *aw8624_rtp;
static int mock_copy_from_error, mock_copy_to_error, mock_wait_error;
static int slept_us, start_count, stop_count, wavseq, written_gain;
static int wavseq_slots[4], wavloop_slots[3];
static unsigned int stop_active_reads, stop_reads, stop_sleeps;
static unsigned int stop_fast_sleeps, stop_slow_sleeps;
static int stop_read_error;
static int upload_lra_calls, upload_lra_last_mode, upload_lra_error;
static int get_vbat_calls, get_vbat_error, vbat_work_mod_calls, vbat_work_canceled;
static unsigned int get_vbat_next;
static unsigned long vbat_work_last_delay;
static bool timer_fires_on_cancel, rearm_timer_on_cancel_work;
static bool play_arrives_during_stop, preempt_during_repeat_start, stop_during_repeat_start;
static int play_during_stop_slot, hrtimer_start_event_lock_depth;
static int wake_active, relaxed, rtp_result, preload_streaming;
static int fw_error, fw_delay_ms, fw_action, fail_vmalloc, fw_calls;
static bool replace_before_request;
static u8 fw_data[200] = {1, 2, 3};
static struct firmware valid_fw = {.size = sizeof(fw_data), .data = fw_data};
static ktime_t fake_clock;
static struct aw8624 *fw_device;
static unsigned long jiffies;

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
	assert(ms == 2);
	stop_sleeps++;
}
static void play(int slot, int value);
static int aw8624_i2c_read(struct aw8624 *a, unsigned char reg, unsigned char *value)
{
	assert(reg == AW8624_REG_GLB_STATE);
	assert(event_lock_depth == 0);
	stop_reads++;
	if (play_arrives_during_stop) {
		play_arrives_during_stop = false;
		play(play_during_stop_slot, 1);
	}
	if (stop_read_error)
		return stop_read_error;
	*value = stop_reads <= stop_active_reads ? 1 : 0;
	(void)a;
	return 0;
}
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
	vbat_work_mod_calls++;
	vbat_work_last_delay = delay;
	return true;
}
static bool cancel_delayed_work_sync(struct delayed_work *dw)
{
	bool was = dw->queued > 0;

	dw->queued = 0;
	vbat_work_canceled++;
	return was;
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
static void aw8624_haptic_set_wav_seq(struct aw8624 *a, int which, int id)
{
	(void)a;
	if (!which)
		wavseq = id;
	if (which >= 0 && which < 4)
		wavseq_slots[which] = id;
}
static void aw8624_haptic_set_wav_loop(struct aw8624 *a, int n, int v)
{
	(void)a;
	if (n >= 0 && n < 3)
		wavloop_slots[n] = v;
}
static int aw8624_haptic_play_mode(struct aw8624 *a, int mode)
{
	a->play_mode = mode;
	return 0;
}
static int aw8624_haptic_play_go(struct aw8624 *a, bool on)
{
	(void)a;
	(void)on;
	return 0;
}
static void aw8624_haptic_set_repeat_wav_seq(struct aw8624 *a, int seq)
{
	(void)a;
	wavseq = seq;
}
static void aw8624_haptic_play_repeat_seq(struct aw8624 *a, bool on)
{
	if (on) {
		a->play_mode = AW8624_HAPTIC_RAM_LOOP_MODE;
		start_count++;
		if (preempt_during_repeat_start) {
			preempt_during_repeat_start = false;
			a->play_generation++;
		}
		if (stop_during_repeat_start) {
			stop_during_repeat_start = false;
			WRITE_ONCE(a->state, 0);
			a->play_generation++;
		}
	}
}
static void aw8624_haptic_start(struct aw8624 *a)
{
	(void)a;
	start_count++;
}
static int aw8624_haptic_upload_lra(struct aw8624 *a, int mode)
{
	upload_lra_calls++;
	upload_lra_last_mode = mode;
	if (replace_before_request) {
		replace_before_request = false;
		a->play_generation++;
	}
	return upload_lra_error;
}
static int aw8624_haptic_get_vbat(struct aw8624 *a)
{
	get_vbat_calls++;
	if (get_vbat_error)
		return get_vbat_error;
	a->vbat = get_vbat_next ? get_vbat_next : 4050;
	return 0;
}
static void aw8624_haptic_cont(struct aw8624 *a)
{
	a->play_mode = AW8624_HAPTIC_CONT_MODE;
	start_count++;
}
static void aw8624_haptic_set_rtp_aei(struct aw8624 *a, bool on)
{
	(void)a;
	(void)on;
}
static void aw8624_interrupt_clear(struct aw8624 *a)
{
	(void)a;
}
static int aw8624_haptic_rtp_init(struct aw8624 *a)
{
	a->rtp_init = preload_streaming;
	return rtp_result;
}

/* EXTRACT aw8624_recover_delay_ms */
/* EXTRACT aw8624_fault_status */
/* EXTRACT aw8624_haptic_stop_delay */
/* EXTRACT aw8624_schedule_recovery */
/* EXTRACT aw8624_haptic_stop */
/* EXTRACT aw8624_haptic_set_level */
static void aw8624_haptic_set_gain(struct aw8624 *a, u8 gain)
{
	a->applied_gain = gain;
	written_gain = aw8624_haptic_set_level(a, gain);
}
/* EXTRACT aw8624_haptic_apply_vbat_comp */
/* EXTRACT aw8624_vbat_work_routine */
/* EXTRACT aw8624_haptic_ram_vbat_comp */
/* EXTRACT aw8624_haptic_effect_strength */
/* EXTRACT aw8624_pick_ram_wave */
/* EXTRACT aw8624_resolve_ram_effect */
/* EXTRACT aw8624_haptic_play_ram */
/* EXTRACT aw8624_haptic_play_seq */
/* EXTRACT aw8624_haptic_play_effect_seq */
/* EXTRACT aw8624_next_play_gen */
/* EXTRACT aw8624_haptics_upload_effect */
/* EXTRACT aw8624_haptics_playback */
/* EXTRACT aw8624_haptics_erase */
/* EXTRACT aw8624_haptics_set_gain */
/* EXTRACT aw8624_activate_test_store */
/* EXTRACT aw8624_activate_store */
/* EXTRACT aw8624_block_new_effects */
/* EXTRACT aw8624_quiesce */
/* EXTRACT aw8624_vibrator_work_routine */
/* EXTRACT aw8624_gain_work_routine */
/* EXTRACT aw8624_rtp_work_routine */

static struct ff_device ff = {.max_effects = 32};
static struct input_dev input;
static struct aw8624 a;
static struct predefined pre[11];
static struct aw8624_ff_effect slots[32];
static void setup(void)
{
	memset(&a, 0, sizeof(a));
	memset(&input, 0, sizeof(input));
	memset(slots, 0, sizeof(slots));
	memset(pre, 0, sizeof(pre));
	assert(!pthread_mutex_init(&a.lock, NULL));
	assert(!pthread_mutex_init(&a.rtp_lock, NULL));
	assert(!pthread_mutex_init(&input.event_lock, NULL));
	a.input_dev = &input;
	a.work_queue = &a;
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
	get_vbat_next = 0;
	vbat_work_last_delay = 0;
	jiffies = 0;
	fw_error = fw_delay_ms = fw_action = fake_clock = rtp_result = preload_streaming =
	    fail_vmalloc = fw_calls = 0;
	replace_before_request = false;
	play_arrives_during_stop = preempt_during_repeat_start = stop_during_repeat_start = false;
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

	a.vbat = 3700;
	aw8624_haptic_play_ram(&a, 0, AW8624_MEDIUM_MAGNITUDE);
	assert(written_gain == DIV_ROUND_CLOSEST(AW8624_GAIN_MEDIUM * 4200, 3700));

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
	a.vbat_work.queued = 1;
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

	/* Stopping active RAM calls stop once, skips TRIM_LRA; duplicate stop is a no-op. */
	play(0, 0);
	aw8624_vibrator_work_routine(&a.vibrator_work);
	assert(stop_reads == 1 && upload_lra_calls == 0 &&
	       a.play_mode == AW8624_HAPTIC_STANDBY_MODE);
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
	test_timed_playback();
	test_firmware_worker();
	test_quiesce();
	test_constant_and_stale_stop();
	puts("AW8624 extracted-code tests: routing, slots, gain, timer, fast-path, durations, vbat and RTP fallback passed");
	return 0;
}
