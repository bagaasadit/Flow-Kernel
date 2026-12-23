// SPDX-License-Identifier: GPL-2.0
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <linux/input.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DRV2624_REG_ID 0x00
#define DRV2624_REG_MODE 0x07
#define WORKMODE_MASK 0x03
#define MODE_RTP 0x00
#define MODE_CALIBRATION 0x03
#define DRV2624_REG_GO 0x0c
#define DRV2624_REG_CONTROL2 0x0d
#define DRV2624_REG_RTP_INPUT 0x0e
#define DRV2624_REG_SEQUENCER_1 0x0f
#define DRV2624_REG_SEQ_LOOP_1 0x17
#define DRV2624_REG_RAM_ADDR_UPPER 0xfd
#define DRV2624_REG_RAM_ADDR_LOWER 0xfe
#define DRV2624_REG_RAM_DATA 0xff
#define DRV2624_GO_BIT_MASK 0x01
#define SCALE_MASK 0x03
#define GO_BIT_CHECK_INTERVAL 5
#define GO_BIT_MAX_RETRY_CNT 20
#define GO 1
#define STOP 0
#define YES 1
#define NO 0
#define OVERCURRENT_MASK 0x01
#define OVERTEMPRATURE_MASK 0x02
#define ULVO_MASK 0x04
#define PRG_ERR_MASK 0x10
#define DRV2624_MAGIC 0x2624
#define STRONG_MAGNITUDE 0x7fff
#define MEDIUM_MAGNITUDE 0x5fff
#define LIGHT_MAGNITUDE 0x3fff
#define DRV2624_RAM_SIZE 1024
#define EFFECT_MAX_NUM 32
#define DRV2624_SEQUENCER_SIZE 8
#define MSEC_PER_SEC 1000
#define NSEC_PER_MSEC 1000000ULL
#define HRTIMER_MODE_REL 0
#define RTP_HEAD_SIZE 16
#define INDEX_NUM 512
#define INVALID 1
#define SUCCESS 0
#define GFP_KERNEL 0

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t s64;
typedef int64_t ktime_t;
typedef unsigned int uint;

static int err_log_count, info_log_count;
#define dev_dbg(...) do {} while (0)
#define pr_debug(...) do {} while (0)
#define pr_info(...) do {} while (0)
#define dev_err(...) do { err_log_count++; } while (0)
#define dev_info(...) do { info_log_count++; } while (0)

#define DEFINE_SPINLOCK(x) pthread_mutex_t x = PTHREAD_MUTEX_INITIALIZER
#define spin_lock(l) assert(pthread_mutex_lock(l) == 0)
#define spin_unlock(l) assert(pthread_mutex_unlock(l) == 0)

#define READ_ONCE(x) __atomic_load_n(&(x), __ATOMIC_SEQ_CST)
#define WRITE_ONCE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_SEQ_CST)
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#define mutex_lock(l) assert(pthread_mutex_lock(l) == 0)
#define mutex_unlock(l) assert(pthread_mutex_unlock(l) == 0)
static _Thread_local int event_lock_depth;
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
#define min(a, b) ((a) < (b) ? (a) : (b))
#define min_t(type, a, b) min((type)(a), (type)(b))
#define clamp_t(type, val, lo, hi) \
	((type)(val) < (type)(lo) ? (type)(lo) : \
	 (type)(val) > (type)(hi) ? (type)(hi) : (type)(val))
#define DIV_ROUND_CLOSEST(x, y) (((x) + ((y) / 2)) / (y))

typedef enum {
	DRV2624_RTP_MODE = 0x00,
	DRV2624_RAM_MODE,
	DRV2624_WAVE_SEQ_MODE = DRV2624_RAM_MODE,
	DRV2624_DIAG_MODE,
	DRV2624_CALIBRATION_MODE,
	DRV2624_NEW_RTP_MODE,
} drv2624_mode_t;

enum wave_main_scale { PERCENTAGE_100, PERCENTAGE_75, PERCENTAGE_50, PERCENTAGE_25 };
enum haptics_custom_effect_param {
	CUSTOM_DATA_EFFECT_IDX,
	CUSTOM_DATA_TIMEOUT_SEC_IDX,
	CUSTOM_DATA_TIMEOUT_MSEC_IDX,
	CUSTOM_DATA_LEN,
};

struct work_struct { int queued; };
struct hrtimer { bool active; u64 expires_ns; };
struct drv2624_waveform { unsigned char mnEffect; unsigned char mnLoop; };
struct drv2624_waveform_sequencer { struct drv2624_waveform msWaveform[DRV2624_SEQUENCER_SIZE]; };
struct drv2624_fw_header { int fw_magic, fw_size, fw_date, fw_chksum, fw_effCount; };
struct drv2624_constant_playinfo {
	int effect_count, effect_id, length, magnitude;
	unsigned char rtp_input;
};
struct drv2624_data {
	struct input_dev *input_dev;
	void *dev;
	pthread_mutex_t lock;
	unsigned char mnDeviceID;
	struct drv2624_waveform_sequencer msWaveformSequencer;
	volatile int mnVibratorPlaying;
	volatile char mnWorkMode;
	struct hrtimer haptics_timer;
	bool mbIRQUsed;
	struct drv2624_fw_header fw_header;
	int mnEffectType;
	unsigned char mnFwRam[DRV2624_RAM_SIZE];
	unsigned int mnEffectTimems[EFFECT_MAX_NUM];
	struct drv2624_constant_playinfo play;
	struct work_struct haptics_playback_work;
	struct work_struct haptics_set_gain_work;
	u16 ff_gain;
	bool mbPlayRequested;
	u32 play_generation;
	u32 last_play_gen;
};
struct input_dev {
	pthread_mutex_t event_lock;
	struct drv2624_data *drvdata;
};

static struct drv2624_data *input_get_drvdata(struct input_dev *dev) { return dev->drvdata; }

enum {
	OP_STOP = 1,
	OP_SET_SCALE,
	OP_SET_WAVEFORM,
	OP_PLAY_EFFECT,
};
struct rtp_head {
	uint32_t magic_num;
	uint32_t ver;
	uint16_t effect_num;
	uint16_t reserve1;
	uint16_t reserve2;
	uint16_t reserve3;
};

struct idx_element {
	uint16_t offset;
	uint16_t length;
	uint16_t duration;
};

/* Extracted real parse_rtp.c implementation (spinlock + >= bounds check) */
/* EXTRACT_PARSE_RTP_BODY */

static int write_error, read_error_at, mismatch_reads, reads, delays;
static int gain_works, playback_works;
static int stop_calls, play_effect_calls, change_mode_calls;
static int hw_reset_calls, init_calls, ram_reload_bytes;
static int rtp_writes, scale_writes, copy_from_err, copy_to_err;
static int timer_cancels, timer_starts, sleep_calls;
static int set_waveform_calls, fail_reg, hrtimer_start_event_lock_depth;
static int op_log[32], op_count;
static unsigned char rtp_log[64];
static int rtp_log_count;
static int sleep_ms_log[32], sleep_ms_count;
static bool fail_reg_once, play_arrives_during_stop, preempt_during_go, stop_during_go;
static bool rtp_stress_mode;
static unsigned char requested, last_rtp_input, last_ram_scale, last_hw_mode;
static unsigned char hw_seq[DRV2624_SEQUENCER_SIZE], hw_loop[2];
static struct input_dev *active_idev;
static void (*usleep_hook)(int ms);
static pthread_mutex_t hw_mock_lock = PTHREAD_MUTEX_INITIALIZER;

static void record_op(int op)
{
	if (op_count < (int)(sizeof(op_log) / sizeof(op_log[0])))
		op_log[op_count++] = op;
}

struct firmware {
	size_t size;
	const u8 *data;
};
static int release_firmware_calls;
static void release_firmware(const struct firmware *fw)
{
	if (fw)
		release_firmware_calls++;
}
static void *kmemdup(const void *src, size_t len, int gfp)
{
	void *p;

	(void)gfp;
	p = malloc(len);
	if (p)
		memcpy(p, src, len);
	return p;
}
static void kfree(const void *p) { free((void *)p); }
static unsigned char *rtp_data;
static int drv2624_recover(struct drv2624_data *pDRV2624);
static int drv2624_haptics_playback(struct input_dev *dev, int effect_id, int val);

static ktime_t ns_to_ktime(u64 ns) { return (ktime_t)ns; }
static int hrtimer_active(struct hrtimer *t) { return t->active; }
static int hrtimer_cancel(struct hrtimer *t)
{
	int was = t->active;
	t->active = false;
	timer_cancels++;
	return was;
}
static void hrtimer_start(struct hrtimer *t, ktime_t exp, int mode)
{
	assert(mode == HRTIMER_MODE_REL);
	hrtimer_start_event_lock_depth = event_lock_depth;
	t->active = true;
	t->expires_ns = (u64)exp;
	timer_starts++;
}
static void usleep_range(s64 lo, s64 hi)
{
	int ms = (int)(lo / 1000);

	(void)hi;
	assert(pthread_mutex_lock(&hw_mock_lock) == 0);
	sleep_calls++;
	if (sleep_ms_count < (int)(sizeof(sleep_ms_log) / sizeof(sleep_ms_log[0])))
		sleep_ms_log[sleep_ms_count++] = ms;
	assert(pthread_mutex_unlock(&hw_mock_lock) == 0);
	if (usleep_hook)
		usleep_hook(ms);
}
static int copy_from_user(void *dst, const void *src, size_t n)
{
	if (copy_from_err || !src)
		return 1;
	memcpy(dst, src, n);
	return 0;
}
static int copy_to_user(void *dst, const void *src, size_t n)
{
	if (copy_to_err || !dst)
		return 1;
	memcpy(dst, src, n);
	return 0;
}
static void drv2624_queue_work(struct drv2624_data *d, struct work_struct *w)
{
	w->queued++;
	if (w == &d->haptics_set_gain_work)
		gain_works++;
	else if (w == &d->haptics_playback_work)
		playback_works++;
	else
		assert(0);
}
static int drv2624_reg_write(struct drv2624_data *d, unsigned char reg, unsigned char val)
{
	if (fail_reg >= 0 && reg == (unsigned char)fail_reg) {
		if (fail_reg_once) {
			fail_reg = -1;
			fail_reg_once = false;
		}
		if (reg == DRV2624_REG_SEQUENCER_1) {
			assert(d->mnVibratorPlaying == NO);
			record_op(OP_SET_WAVEFORM);
			set_waveform_calls++;
		}
		return -EIO;
	}
	if (reg == DRV2624_REG_GO) {
		requested = val;
		if (val == GO && preempt_during_go) {
			preempt_during_go = false;
			d->play_generation++;
		}
		if (val == GO && stop_during_go) {
			stop_during_go = false;
			WRITE_ONCE(d->mbPlayRequested, false);
			d->play_generation++;
		}
		return write_error;
	}
	if (reg >= DRV2624_REG_SEQUENCER_1 &&
	    reg < DRV2624_REG_SEQUENCER_1 + DRV2624_SEQUENCER_SIZE) {
		/* Sequencer registers must never be written while hardware is vibrating. */
		assert(d->mnVibratorPlaying == NO);
		if (reg == DRV2624_REG_SEQUENCER_1) {
			record_op(OP_SET_WAVEFORM);
			set_waveform_calls++;
		}
		hw_seq[reg - DRV2624_REG_SEQUENCER_1] = val;
		return write_error;
	}
	if (reg == DRV2624_REG_SEQ_LOOP_1 || reg == DRV2624_REG_SEQ_LOOP_1 + 1) {
		assert(d->mnVibratorPlaying == NO);
		hw_loop[reg - DRV2624_REG_SEQ_LOOP_1] = val;
		return write_error;
	}
	if (reg == DRV2624_REG_RAM_ADDR_UPPER || reg == DRV2624_REG_RAM_ADDR_LOWER) {
		ram_reload_bytes = 0;
		return write_error;
	}
	if (reg == DRV2624_REG_RAM_DATA) {
		ram_reload_bytes++;
		return write_error;
	}
	assert(reg == DRV2624_REG_RTP_INPUT);
	assert(pthread_mutex_lock(&hw_mock_lock) == 0);
	rtp_writes++;
	last_rtp_input = val;
	if (rtp_log_count < (int)(sizeof(rtp_log) / sizeof(rtp_log[0])))
		rtp_log[rtp_log_count++] = val;
	if (rtp_stress_mode)
		assert(val == 0 || val == 0x40 || val == 0x20 ||
		       val == 0x60 || val == 0x10 || val == 0x50);
	assert(pthread_mutex_unlock(&hw_mock_lock) == 0);
	return write_error;
}
static int drv2624_bulk_write(struct drv2624_data *d, unsigned char reg,
			      const u8 *buf, unsigned int count)
{
	unsigned int i;

	assert(count > 0);
	if (reg == DRV2624_REG_SEQUENCER_1) {
		assert(count <= DRV2624_SEQUENCER_SIZE);
		assert(d->mnVibratorPlaying == NO);
		record_op(OP_SET_WAVEFORM);
		set_waveform_calls++;
	} else if (reg == DRV2624_REG_SEQ_LOOP_1) {
		assert(count <= 2);
		assert(d->mnVibratorPlaying == NO);
	} else {
		assert(0);
	}
	if (fail_reg >= 0 &&
	    (unsigned char)fail_reg >= reg &&
	    (unsigned char)fail_reg < reg + count) {
		if (fail_reg_once) {
			fail_reg = -1;
			fail_reg_once = false;
		}
		return -EIO;
	}
	if (write_error < 0)
		return write_error;
	for (i = 0; i < count; i++) {
		if (reg == DRV2624_REG_SEQUENCER_1)
			hw_seq[i] = buf[i];
		else
			hw_loop[i] = buf[i];
	}
	return 0;
}
static int drv2624_reg_read(struct drv2624_data *d, unsigned char reg)
{
	if (reg == DRV2624_REG_ID)
		return d->mnDeviceID;
	assert(reg == DRV2624_REG_GO);
	reads++;
	if (reads == read_error_at)
		return -EIO;
	return reads <= mismatch_reads ? !requested : requested;
}
static void drv2624_set_mode_reg(struct drv2624_data *d, char mode)
{
	(void)d;
	assert((unsigned char)mode <= MODE_CALIBRATION);
}
static int drv2624_set_bits(struct drv2624_data *d, unsigned char reg,
			    unsigned char mask, unsigned char val)
{
	(void)d;
	if (reg == DRV2624_REG_MODE) {
		assert(mask == WORKMODE_MASK);
		assert(val <= MODE_CALIBRATION);
		last_hw_mode = val;
		change_mode_calls++;
		if (fail_reg >= 0 && reg == (unsigned char)fail_reg) {
			if (fail_reg_once) {
				fail_reg = -1;
				fail_reg_once = false;
			}
			return -EIO;
		}
		return write_error;
	}
	assert(reg == DRV2624_REG_CONTROL2 && mask == SCALE_MASK);
	record_op(OP_SET_SCALE);
	scale_writes++;
	last_ram_scale = val;
	if (fail_reg >= 0 && reg == (unsigned char)fail_reg) {
		if (fail_reg_once) {
			fail_reg = -1;
			fail_reg_once = false;
		}
		return -EIO;
	}
	return write_error;
}
static void mdelay(unsigned int ms) { assert(ms == GO_BIT_CHECK_INTERVAL); delays++; }
static void drv2624_disableIRQ(struct drv2624_data *d) { (void)d; }
static void drv2624_set_stopflag(struct drv2624_data *d) { d->mnVibratorPlaying = NO; }
static int drv2624_hw_reset(struct drv2624_data *d)
{
	(void)d;
	hw_reset_calls++;
	memset(hw_seq, 0, sizeof(hw_seq));
	memset(hw_loop, 0, sizeof(hw_loop));
	return 0;
}
static void drv2624_init(struct drv2624_data *d)
{
	(void)d;
	init_calls++;
}
static int drv2624_stop(struct drv2624_data *d)
{
	assert(event_lock_depth == 0);
	record_op(OP_STOP);
	stop_calls++;
	if (play_arrives_during_stop) {
		unsigned long flags;

		play_arrives_during_stop = false;
		spin_lock_irqsave(&active_idev->event_lock, flags);
		assert(drv2624_haptics_playback(active_idev, 0, 1) == 0);
		spin_unlock_irqrestore(&active_idev->event_lock, flags);
	}
	if (d->mnVibratorPlaying == YES) {
		if (hrtimer_active(&d->haptics_timer))
			hrtimer_cancel(&d->haptics_timer);
		d->mnVibratorPlaying = NO;
	}
	return 0;
}
static void config_effect_playing(struct drv2624_data *d) { (void)d; }
static int drv2624_playEffect(struct drv2624_data *d)
{
	record_op(OP_PLAY_EFFECT);
	play_effect_calls++;
	d->mnVibratorPlaying = YES;
	return 0;
}
static int drv2624_enableIRQ(struct drv2624_data *d, unsigned char rtp)
{
	(void)d;
	(void)rtp;
	return 0;
}

/* EXTRACT drv2624_change_mode */
/* EXTRACT get_command_str */
/* EXTRACT drv2624_load_rtp_1 */
/* EXTRACT drv2624_scale_gain */
/* EXTRACT drv2624_next_play_gen */
/* EXTRACT drv2624_calc_rtp_input */
/* EXTRACT drv2624_calc_ram_scale */
/* EXTRACT drv2624_set_go_bit */
/* EXTRACT drv2624_fault_status */
/* EXTRACT drv2624_set_waveform */
/* EXTRACT drv2624_recover */
/* EXTRACT drv2624_haptics_upload_effect */
/* EXTRACT haptics_playback_work_routine */
/* EXTRACT drv2624_haptics_playback */
/* EXTRACT drv2624_haptics_erase */
/* EXTRACT haptics_set_gain_work_routine */
/* EXTRACT drv2624_haptics_set_gain */

static void reset(void)
{
	write_error = read_error_at = mismatch_reads = reads = delays = requested = 0;
	gain_works = playback_works = 0;
	stop_calls = play_effect_calls = change_mode_calls = 0;
	hw_reset_calls = init_calls = ram_reload_bytes = 0;
	rtp_writes = scale_writes = copy_from_err = copy_to_err = 0;
	timer_cancels = timer_starts = sleep_calls = 0;
	set_waveform_calls = 0;
	fail_reg = -1;
	fail_reg_once = false;
	hrtimer_start_event_lock_depth = event_lock_depth = 0;
	memset(op_log, 0, sizeof(op_log));
	op_count = 0;
	memset(rtp_log, 0, sizeof(rtp_log));
	rtp_log_count = 0;
	memset(sleep_ms_log, 0, sizeof(sleep_ms_log));
	sleep_ms_count = 0;
	play_arrives_during_stop = preempt_during_go = stop_during_go = false;
	rtp_stress_mode = false;
	usleep_hook = NULL;
	last_rtp_input = 0;
	last_ram_scale = 0xff;
	last_hw_mode = 0xff;
	memset(hw_seq, 0xff, sizeof(hw_seq));
	memset(hw_loop, 0xff, sizeof(hw_loop));
	err_log_count = info_log_count = 0;
	(void)rtp_parse(NULL, 0);
}

static void init_dev(struct drv2624_data *d, struct input_dev *idev)
{
	memset(d, 0, sizeof(*d));
	memset(idev, 0, sizeof(*idev));
	assert(!pthread_mutex_init(&d->lock, NULL));
	assert(!pthread_mutex_init(&idev->event_lock, NULL));
	d->input_dev = idev;
	d->mnDeviceID = 0x03;
	d->ff_gain = 0xffff;
	d->fw_header.fw_magic = DRV2624_MAGIC;
	d->fw_header.fw_size = (int)sizeof(struct drv2624_fw_header) + 16;
	d->fw_header.fw_effCount = 10;
	for (int i = 0; i < 16; i++)
		d->mnFwRam[i] = (unsigned char)(0x10 + i);
	for (int i = 0; i < 10; i++)
		d->mnEffectTimems[i] = 15 + i;
	idev->drvdata = d;
	active_idev = idev;
}

static void destroy_dev(struct drv2624_data *d, struct input_dev *idev)
{
	assert(event_lock_depth == 0);
	assert(!pthread_mutex_destroy(&idev->event_lock));
	assert(!pthread_mutex_destroy(&d->lock));
}

static int play_locked(struct input_dev *idev, int id, int val)
{
	unsigned long flags;
	int rc;

	spin_lock_irqsave(&idev->event_lock, flags);
	rc = drv2624_haptics_playback(idev, id, val);
	spin_unlock_irqrestore(&idev->event_lock, flags);
	return rc;
}

static int upload_periodic(struct input_dev *idev, u16 wave_idx, int16_t mag, u16 out[3])
{
	struct ff_effect eff = {
		.type = FF_PERIODIC,
		.id = 0,
		.u.periodic = {
			.waveform = FF_CUSTOM,
			.magnitude = mag,
			.custom_data = (int16_t *)out,
		},
	};

	out[CUSTOM_DATA_EFFECT_IDX] = wave_idx;
	out[CUSTOM_DATA_TIMEOUT_SEC_IDX] = 0;
	out[CUSTOM_DATA_TIMEOUT_MSEC_IDX] = 0;
	return drv2624_haptics_upload_effect(idev, &eff, NULL);
}

static int upload_constant(struct input_dev *idev, u16 length_ms, int16_t level)
{
	struct ff_effect eff = {
		.type = FF_CONSTANT,
		.id = 0,
		.replay.length = length_ms,
		.u.constant.level = level,
	};

	return drv2624_haptics_upload_effect(idev, &eff, NULL);
}

static void test_ram_magnitude_and_stale_gain(void)
{
	struct drv2624_data d;
	struct input_dev idev;
	u16 data[3];

	reset();
	init_dev(&d, &idev);

	/* Simulate weak SystemUI FF_CONSTANT leaving stale low ff_gain. */
	assert(upload_constant(&idev, 22, 0x1234) == 0);
	/* FF_CONSTANT must ignore stale constant.level and use STRONG_MAGNITUDE. */
	assert(d.play.magnitude == STRONG_MAGNITUDE && d.play.length == 22);
	drv2624_haptics_set_gain(&idev, 0x0800);
	assert(d.ff_gain < 0x4000);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(d.mnVibratorPlaying == YES && d.haptics_timer.active);
	assert(hrtimer_start_event_lock_depth == 1);
	assert(d.haptics_timer.expires_ns == 22ULL * NSEC_PER_MSEC);

	/*
	 * Prebaked FF_PERIODIC (HEAVY_CLICK STRONG) uploaded while previous
	 * timer is active must NOT sleep under mutex, must cancel timer cleanly,
	 * must queue an async stop (mbPlayRequested=false) in case playback()
	 * does not follow, must clear stale play.length, must reset ff_gain to
	 * 0xffff, and must drive RAM scale from play->magnitude (PERCENTAGE_100).
	 */
	playback_works = 0;
	set_waveform_calls = 0;
	assert(upload_periodic(&idev, 5, STRONG_MAGNITUDE, data) == 0);
	assert(sleep_calls == 0 && !d.haptics_timer.active && timer_cancels == 1);
	assert(!d.mbPlayRequested && playback_works == 1 && set_waveform_calls == 0);
	assert(d.ff_gain == 0xffff && d.play.length == 0);
	assert(data[CUSTOM_DATA_TIMEOUT_MSEC_IDX] == 20);

	/* Even if a stale low ff_gain sneaks in before playback, RAM uses magnitude. */
	d.ff_gain = 0x0400;
	scale_writes = 0;
	timer_starts = 0;
	op_count = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	assert(d.ff_gain == 0xffff && d.mbPlayRequested);
	d.ff_gain = 0x0400;
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(scale_writes == 1 && last_ram_scale == PERCENTAGE_100);
	assert(set_waveform_calls == 1 && hw_seq[0] == 6 &&
	       hw_seq[1] == 0 && hw_loop[0] == 0);
	assert(op_count == 4 && op_log[0] == OP_STOP && op_log[1] == OP_SET_SCALE &&
	       op_log[2] == OP_SET_WAVEFORM && op_log[3] == OP_PLAY_EFFECT);
	assert(d.ff_gain == 0xffff && play_effect_calls == 1);
	/* RAM mode must NOT re-arm haptics_timer from stale constant length. */
	assert(timer_starts == 0 && !d.haptics_timer.active);

	/* Late haptics_set_gain_work while FF_PERIODIC is active must be ignored. */
	d.ff_gain = 0x0400;
	haptics_set_gain_work_routine(&d.haptics_set_gain_work);
	assert(scale_writes == 1 && last_ram_scale == PERCENTAGE_100);

	/* MEDIUM and LIGHT prebaked magnitudes map to 75% and 50%, respectively. */
	assert(upload_periodic(&idev, 0, MEDIUM_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(last_ram_scale == PERCENTAGE_75 && hw_seq[0] == 1 && hw_seq[1] == 0);

	assert(upload_periodic(&idev, 2, LIGHT_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(last_ram_scale == PERCENTAGE_50 && hw_seq[0] == 3 && hw_seq[1] == 0);

	/* Negative or zero magnitude clamps safely without UB. */
	assert(upload_periodic(&idev, 0, -100, data) == 0);
	assert(d.play.magnitude == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(last_ram_scale == PERCENTAGE_25 && hw_seq[0] == 1 && hw_seq[1] == 0);

	/* Zero dmesg dev_err/dev_info spam across all routine operations. */
	assert(err_log_count == 0 && info_log_count == 0);
	destroy_dev(&d, &idev);
}

static void test_upload_error_and_playback_stop(void)
{
	struct drv2624_data d;
	struct input_dev idev;
	u16 data[3];

	reset();
	init_dev(&d, &idev);

	/* Start FF_CONSTANT timed play; verify live set_gain_work updates RTP input. */
	assert(upload_constant(&idev, 50, 0x0000) == 0);
	assert(d.play.magnitude == STRONG_MAGNITUDE);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(d.mnVibratorPlaying == YES && d.haptics_timer.active);
	assert(last_rtp_input == 0x7f);

	drv2624_haptics_set_gain(&idev, 0x3fff);
	haptics_set_gain_work_routine(&d.haptics_set_gain_work);
	assert(last_rtp_input == 0x3f);

	/* A failed upload must NOT cancel the running timer or corrupt state. */
	copy_from_err = 1;
	assert(upload_periodic(&idev, 0, STRONG_MAGNITUDE, data) == -EFAULT);
	copy_from_err = 0;
	assert(d.haptics_timer.active && d.mnEffectType == FF_CONSTANT &&
	       d.mnWorkMode == DRV2624_RTP_MODE && d.play.length == 50);

	/*
	 * Uploading while FF_CONSTANT is vibrating WITHOUT calling playback()
	 * must cancel the timer and asynchronously stop hardware (no infinite buzz).
	 */
	playback_works = 0;
	stop_calls = 0;
	assert(upload_periodic(&idev, 0, STRONG_MAGNITUDE, data) == 0);
	assert(!d.haptics_timer.active && !d.mbPlayRequested && playback_works == 1);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && d.mnVibratorPlaying == NO && play_effect_calls == 0);

	/* Even if haptics_timer just expired (active=false) while RTP is still playing, upload queues stop. */
	assert(upload_constant(&idev, 40, 0) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(d.mnVibratorPlaying == YES && d.haptics_timer.active);
	d.haptics_timer.active = false;
	playback_works = 0;
	stop_calls = 0;
	assert(upload_periodic(&idev, 1, STRONG_MAGNITUDE, data) == 0);
	assert(!d.mbPlayRequested && playback_works == 1);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && d.mnVibratorPlaying == NO);

	/* playback(val <= 0) must reset ff_gain, cancel timer, and stop hardware. */
	assert(upload_constant(&idev, 50, 0) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(d.mnVibratorPlaying == YES && d.haptics_timer.active);
	playback_works = 0;
	stop_calls = 0;
	rtp_writes = 0;
	assert(play_locked(&idev, 0, 0) == 0);
	assert(d.ff_gain == 0xffff && !d.mbPlayRequested && !d.haptics_timer.active);
	assert(playback_works == 1);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && d.mnVibratorPlaying == NO && rtp_writes == 0);

	/* Rapid val=0 -> val=1 arriving mid-stop: start once, second queued work skips! */
	assert(upload_periodic(&idev, 0, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	play_effect_calls = 0;
	stop_calls = 0;
	assert(play_locked(&idev, 0, 0) == 0);
	play_arrives_during_stop = true;
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && play_effect_calls == 1 &&
	       d.last_play_gen == d.play_generation);
	/* Re-queued worker for the same play_generation must NOT stop/double-fire. */
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && play_effect_calls == 1);

	/* Timed FF_CONSTANT preempted mid-GO must not arm a stale timer. */
	assert(upload_constant(&idev, 30, 0) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	timer_starts = 0;
	preempt_during_go = true;
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(timer_starts == 0 && !d.haptics_timer.active);

	/* Timed FF_CONSTANT stopped mid-GO must stop cleanly outside event_lock. */
	assert(play_locked(&idev, 0, 1) == 0);
	timer_starts = 0;
	stop_calls = 0;
	stop_during_go = true;
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(timer_starts == 0 && !d.haptics_timer.active &&
	       stop_calls == 2 && d.mnVibratorPlaying == NO && d.last_play_gen == 0);

	/* erase() also resets ff_gain and clears play request cleanly. */
	d.ff_gain = 0x1000;
	d.mbPlayRequested = true;
	assert(drv2624_haptics_erase(&idev, 0) == 0);
	assert(d.ff_gain == 0xffff && !d.mbPlayRequested && d.mnEffectType == 0 &&
	       d.last_play_gen == 0);
	assert(err_log_count == 0 && info_log_count == 0);

	/* Missing-RTP FF_PERIODIC fallback must reset stale ff_gain before click. */
	d.ff_gain = 0x0400;
	(void)rtp_parse(NULL, 0);
	assert(upload_periodic(&idev, 25, LIGHT_MAGNITUDE, data) == 0);
	assert(d.ff_gain == 0xffff && d.play.rtp_input == 0x3f &&
	       data[CUSTOM_DATA_TIMEOUT_MSEC_IDX] == 25);

	/* play_generation wraparound skips 0 sentinel. */
	d.play_generation = UINT_MAX;
	assert(play_locked(&idev, 0, 1) == 0);
	assert(d.play_generation == 1);

	assert(sleep_calls == 0);
	assert(err_log_count == 0 && info_log_count == 0);
	destroy_dev(&d, &idev);
}

static void test_ram_ordering_and_waveform_error(void)
{
	struct drv2624_data d;
	struct input_dev idev;
	struct drv2624_waveform_sequencer seq;
	u16 data[3];

	reset();
	init_dev(&d, &idev);

	/*
	 * Seed hardware with a prior RAM effect (wave_idx 1 -> 1-based mnEffect 2)
	 * so any stale sequencer reuse would be immediately caught.
	 */
	assert(upload_periodic(&idev, 1, LIGHT_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(hw_seq[0] == 2 && hw_seq[1] == 0 && d.mnVibratorPlaying == YES);

	/*
	 * Regression: rapid playback(0) -> upload(RAM wave_idx 5, mnEffect 6) ->
	 * playback(1) coalesces onto a single haptics_playback_work run that must
	 * execute drv2624_stop() -> drv2624_set_bits() -> drv2624_set_waveform(6) ->
	 * drv2624_playEffect() in exact order with zero stale-sequencer race.
	 */
	op_count = 0;
	stop_calls = set_waveform_calls = play_effect_calls = 0;
	assert(play_locked(&idev, 0, 0) == 0);
	assert(upload_periodic(&idev, 5, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	assert(set_waveform_calls == 0 && play_effect_calls == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && set_waveform_calls == 1 && play_effect_calls == 1);
	assert(op_count == 4 &&
	       op_log[0] == OP_STOP &&
	       op_log[1] == OP_SET_SCALE &&
	       op_log[2] == OP_SET_WAVEFORM &&
	       op_log[3] == OP_PLAY_EFFECT);
	assert(hw_seq[0] == 6 && hw_seq[1] == 0 && hw_loop[0] == 0);
	assert(last_ram_scale == PERCENTAGE_100);
	assert(d.mnVibratorPlaying == YES && d.last_play_gen == d.play_generation);
	assert(err_log_count == 0 && info_log_count == 0);

	/*
	 * Preempting an active FF_CONSTANT RTP effect with RAM upload + playback(1)
	 * must never write sequencer registers while GO == 1 (mnVibratorPlaying == YES);
	 * drv2624_stop() clears active playback before drv2624_set_waveform() runs.
	 */
	assert(upload_constant(&idev, 40, 0) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(d.mnVibratorPlaying == YES && d.haptics_timer.active);
	op_count = 0;
	stop_calls = set_waveform_calls = play_effect_calls = 0;
	assert(upload_periodic(&idev, 4, MEDIUM_MAGNITUDE, data) == 0);
	assert(set_waveform_calls == 0 && !d.haptics_timer.active && !d.mbPlayRequested);
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(op_count == 4 &&
	       op_log[0] == OP_STOP &&
	       op_log[1] == OP_SET_SCALE &&
	       op_log[2] == OP_SET_WAVEFORM &&
	       op_log[3] == OP_PLAY_EFFECT);
	assert(hw_seq[0] == 5 && hw_seq[1] == 0 && hw_loop[0] == 0);
	assert(last_ram_scale == PERCENTAGE_75 && d.mnVibratorPlaying == YES);
	assert(err_log_count == 0 && info_log_count == 0);

	/*
	 * Real drv2624_set_waveform() I2C failure on write #1 (SEQUENCER_1 = 0x0f),
	 * even when subsequent writes (LOOP_1 / 0x10) would succeed, must NOT be
	 * swallowed: abort before drv2624_playEffect(), invoke real drv2624_recover()
	 * (hw_reset + init + RAM firmware reload), and preserve FF_PERIODIC/RAM_MODE.
	 */
	assert(upload_periodic(&idev, 3, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	op_count = 0;
	stop_calls = set_waveform_calls = play_effect_calls = 0;
	hw_reset_calls = init_calls = ram_reload_bytes = err_log_count = 0;
	fail_reg = DRV2624_REG_SEQUENCER_1;
	fail_reg_once = true;
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && set_waveform_calls == 1 && play_effect_calls == 0);
	assert(hw_reset_calls == 1 && init_calls == 1 && ram_reload_bytes == 16);
	assert(op_count == 3 &&
	       op_log[0] == OP_STOP &&
	       op_log[1] == OP_SET_SCALE &&
	       op_log[2] == OP_SET_WAVEFORM);
	assert(d.mnVibratorPlaying == NO && d.last_play_gen == 0 && !d.mbPlayRequested);
	assert(d.mnEffectType == FF_PERIODIC && d.mnWorkMode == DRV2624_RAM_MODE);
	assert(err_log_count == 2); /* sequence error + playback failed */

	/*
	 * Subsequent RAM playback(1) WITHOUT re-uploading after real drv2624_recover()
	 * must succeed, re-program sequencer slot 0 = 4, and start playback.
	 */
	err_log_count = 0;
	op_count = 0;
	stop_calls = set_waveform_calls = play_effect_calls = hw_reset_calls = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	assert(d.mbPlayRequested);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && set_waveform_calls == 1 &&
	       play_effect_calls == 1 && hw_reset_calls == 0);
	assert(hw_seq[0] == 4 && hw_seq[1] == 0 && d.mnVibratorPlaying == YES &&
	       d.last_play_gen == d.play_generation && err_log_count == 0);

	/* Failure on write #2 (SEQ_LOOP_1) and write #3 (0x10) must also abort & recover. */
	fail_reg = DRV2624_REG_SEQ_LOOP_1;
	fail_reg_once = true;
	play_effect_calls = hw_reset_calls = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(play_effect_calls == 0 && hw_reset_calls == 1 &&
	       d.mnVibratorPlaying == NO && d.mnWorkMode == DRV2624_RAM_MODE);

	fail_reg = 0x10;
	fail_reg_once = true;
	play_effect_calls = hw_reset_calls = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(play_effect_calls == 0 && hw_reset_calls == 1 &&
	       d.mnVibratorPlaying == NO && d.mnWorkMode == DRV2624_RAM_MODE);

	/* drv2624_set_bits() I2C failure also aborts before set_waveform and playEffect. */
	fail_reg = DRV2624_REG_CONTROL2;
	fail_reg_once = true;
	op_count = 0;
	stop_calls = set_waveform_calls = play_effect_calls = hw_reset_calls = 0;
	err_log_count = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(stop_calls == 1 && set_waveform_calls == 0 &&
	       play_effect_calls == 0 && hw_reset_calls == 1);
	assert(op_count == 2 && op_log[0] == OP_STOP && op_log[1] == OP_SET_SCALE);
	assert(d.mnVibratorPlaying == NO && d.last_play_gen == 0 && err_log_count == 1);

	/* Empty sequencer (len == 0) returns -EINVAL cleanly without calling bulk write. */
	memset(&seq, 0, sizeof(seq));
	set_waveform_calls = 0;
	assert(drv2624_set_waveform(&d, &seq) == -EINVAL && set_waveform_calls == 0);

	/* Multi-slot sequencer (len == 5): zero-terminates slot 5 and writes both loop bytes. */
	memset(hw_seq, 0xaa, sizeof(hw_seq));
	memset(hw_loop, 0xaa, sizeof(hw_loop));
	for (int i = 0; i < 5; i++) {
		seq.msWaveform[i].mnEffect = (unsigned char)(i + 1);
		seq.msWaveform[i].mnLoop = (unsigned char)(i & 0x03);
	}
	assert(drv2624_set_waveform(&d, &seq) == 0);
	assert(hw_seq[0] == 1 && hw_seq[1] == 2 && hw_seq[2] == 3 &&
	       hw_seq[3] == 4 && hw_seq[4] == 5 && hw_seq[5] == 0);
	assert(hw_loop[0] == ((0 << 0) | (1 << 2) | (2 << 4) | (3 << 6)));
	assert(hw_loop[1] == 0);
	seq.msWaveform[4].mnLoop = 2;
	assert(drv2624_set_waveform(&d, &seq) == 0);
	assert(hw_loop[1] == 2);

	/* drv2624_recover() from non-FF DIAG_MODE still resets mnWorkMode to RTP_MODE. */
	d.mnEffectType = 0;
	d.mnWorkMode = DRV2624_DIAG_MODE;
	assert(drv2624_recover(&d) == 0);
	assert(d.mnWorkMode == DRV2624_RTP_MODE);

	destroy_dev(&d, &idev);
}

static unsigned char test_rtp_blob[RTP_HEAD_SIZE + INDEX_NUM * sizeof(struct idx_element) + 32];

static void build_test_rtp_blob(void)
{
	struct idx_element *tbl;
	unsigned char *inst;
	uint32_t ver = 1;
	uint16_t eff_num = 2;

	memset(test_rtp_blob, 0, sizeof(test_rtp_blob));
	test_rtp_blob[0] = 0xcf;
	test_rtp_blob[1] = 0xcf;
	test_rtp_blob[2] = 0x00;
	test_rtp_blob[3] = 0x00;
	memcpy(test_rtp_blob + 4, &ver, sizeof(ver));
	memcpy(test_rtp_blob + 8, &eff_num, sizeof(eff_num));

	tbl = (struct idx_element *)(test_rtp_blob + RTP_HEAD_SIZE);
	inst = test_rtp_blob + RTP_HEAD_SIZE + INDEX_NUM * sizeof(struct idx_element);

	/* Effect 20 (sparse ID > fw_effCount=10): [w=0x40, d=2, w=0x20, d=1], dur=30ms */
	tbl[20].offset = 0;
	tbl[20].length = 4;
	tbl[20].duration = 30;
	inst[0] = 0x40;
	inst[1] = 2;
	inst[2] = 0x20;
	inst[3] = 1;

	/* Effect 25: [w=0x60, d=1, w=0x10, d=1, w=0x50, d=1], dur=45ms */
	tbl[25].offset = 4;
	tbl[25].length = 6;
	tbl[25].duration = 45;
	inst[4] = 0x60;
	inst[5] = 1;
	inst[6] = 0x10;
	inst[7] = 1;
	inst[8] = 0x50;
	inst[9] = 1;

	/* Effect 30: intentionally out-of-bounds length */
	tbl[30].offset = 28;
	tbl[30].length = 10;
	tbl[30].duration = 50;
}

static struct input_dev *hook_idev;
static int hook_action;
static int hook_fired;

static void rtp_midstream_hook(int ms)
{
	u16 data[3];

	(void)ms;
	if (hook_fired)
		return;
	hook_fired = 1;
	if (hook_action == 1) {
		/* Concurrent upload of effect 20 while effect 25 is streaming */
		assert(upload_periodic(hook_idev, 20, STRONG_MAGNITUDE, data) == 0);
	} else if (hook_action == 2) {
		/* Concurrent replay playback(1) while effect 25 is streaming */
		assert(play_locked(hook_idev, 0, 1) == 0);
	} else if (hook_action == 3) {
		/* Concurrent erase() while effect 25 is streaming */
		assert(drv2624_haptics_erase(hook_idev, 0) == 0);
	} else if (hook_action == 4) {
		/* Concurrent HAPTIC_CMDID_RUN_DIAG while effect 25 is streaming:
		 * invalidates generation, stops RTP, clears last_play_gen, and
		 * starts diag (mnVibratorPlaying = YES). get_command_str() must
		 * exit without writing RTP_INPUT or stopping diag! */
		struct drv2624_data *d = hook_idev->drvdata;
		unsigned long flags;

		mutex_lock(&d->lock);
		spin_lock_irqsave(&hook_idev->event_lock, flags);
		WRITE_ONCE(d->mbPlayRequested, false);
		drv2624_next_play_gen(d);
		spin_unlock_irqrestore(&hook_idev->event_lock, flags);
		assert(drv2624_stop(d) == 0);
		d->last_play_gen = 0;
		WRITE_ONCE(d->mnVibratorPlaying, YES);
		d->mnWorkMode = DRV2624_DIAG_MODE;
		mutex_unlock(&d->lock);
	} else if (hook_action == 5) {
		/* Trigger I2C failure on the NEXT RTP_INPUT write INSIDE get_command_str() */
		fail_reg = DRV2624_REG_RTP_INPUT;
		fail_reg_once = true;
	}
}

struct rtp_stress_ctx {
	struct drv2624_data *d;
	struct input_dev *idev;
	volatile int stop;
};

static void *rtp_stress_writer_thread(void *arg)
{
	struct rtp_stress_ctx *ctx = arg;
	u16 data[3];

	for (int i = 0; i < 400; i++) {
		u16 eff = (i & 1) ? 20 : 25;

		assert(upload_periodic(ctx->idev, eff, STRONG_MAGNITUDE, data) == 0);
		assert(play_locked(ctx->idev, 0, 1) == 0);
		if ((i % 7) == 0)
			assert(set_running_effect_id(eff) >= 0);
		if ((i % 13) == 0)
			assert(drv2624_haptics_erase(ctx->idev, 0) == 0);
	}
	__atomic_store_n(&ctx->stop, 1, __ATOMIC_SEQ_CST);
	return NULL;
}

static void test_new_rtp_replay_concurrency_and_bounds(void)
{
	struct drv2624_data d;
	struct input_dev idev;
	u16 data[3];
	char cmd = 0;
	int val = 0;

	reset();
	init_dev(&d, &idev);
	build_test_rtp_blob();

	/* 1. parse_rtp.c bounds & NULL pointer/cursor safety */
	assert(pop_running_effect_command(NULL, &val) == -INVALID);
	assert(pop_running_effect_command(&cmd, NULL) == -INVALID);
	assert(pop_running_effect_command(&cmd, &val) == -INVALID);
	assert(rtp_parse(test_rtp_blob, 8) == -INVALID);
	test_rtp_blob[0] = 0x00;
	assert(rtp_parse(test_rtp_blob, sizeof(test_rtp_blob)) == -INVALID);
	test_rtp_blob[0] = 0xcf;
	assert(rtp_parse(test_rtp_blob, sizeof(test_rtp_blob)) == SUCCESS);
	/* Validated parse before any set_running_effect_id -> NULL cursor rejected safely */
	assert(pop_running_effect_command(&cmd, &val) == -INVALID);
	assert(rtp_get_effect_duration(-1) == -INVALID);
	assert(rtp_get_effect_duration(INDEX_NUM) == -INVALID);
	assert(rtp_get_effect_duration(19) == -INVALID); /* length == 0 */
	assert(rtp_get_effect_duration(30) == -INVALID); /* offset+length > size */
	assert(rtp_get_effect_duration(20) == 30);
	assert(rtp_get_effect_duration(25) == 45);

	/* Explicit >= and < bounds check in pop_running_effect_command() */
	assert(set_running_effect_id(20) == 30);
	instruction_current = instruction_end + 1;
	assert(pop_running_effect_command(&cmd, &val) == -INVALID);
	instruction_current = instruction_begin - 1;
	assert(pop_running_effect_command(&cmd, &val) == -INVALID);

	/* 2. DRV2624_NEW_RTP_MODE play #1 and replay #2 WITHOUT re-upload */
	assert(upload_periodic(&idev, 20, STRONG_MAGNITUDE, data) == 0);
	assert(d.mnEffectType == FF_PERIODIC && d.mnWorkMode == DRV2624_NEW_RTP_MODE);
	assert(d.play.length == 0 && d.play.effect_id == 21);
	assert(data[CUSTOM_DATA_TIMEOUT_SEC_IDX] == 0 &&
	       data[CUSTOM_DATA_TIMEOUT_MSEC_IDX] == 30);

	/* Play #1 */
	rtp_log_count = sleep_ms_count = sleep_calls = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	assert(d.mbPlayRequested && d.mnWorkMode == DRV2624_NEW_RTP_MODE);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(last_hw_mode == MODE_RTP);
	assert(d.mnWorkMode == DRV2624_NEW_RTP_MODE); /* NOT clobbered to DRV2624_RTP_MODE! */
	assert(d.mnVibratorPlaying == NO && d.last_play_gen == 0);
	assert(rtp_log_count == 3 && rtp_log[0] == 0 && rtp_log[1] == 0x40 && rtp_log[2] == 0x20);
	assert(sleep_ms_count == 2 && sleep_ms_log[0] == 2 && sleep_ms_log[1] == 1);

	/* Play #2: replay SAME uploaded effect WITHOUT re-upload */
	rtp_log_count = sleep_ms_count = sleep_calls = playback_works = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	assert(d.mbPlayRequested && playback_works == 1);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(last_hw_mode == MODE_RTP);
	assert(d.mnWorkMode == DRV2624_NEW_RTP_MODE);
	assert(d.mnVibratorPlaying == NO && d.last_play_gen == 0);
	assert(rtp_log_count == 3 && rtp_log[0] == 0 && rtp_log[1] == 0x40 && rtp_log[2] == 0x20);
	assert(sleep_ms_count == 2 && sleep_ms_log[0] == 2 && sleep_ms_log[1] == 1);

	/* Play #3 after I2C change_mode error -> recover preserves NEW_RTP_MODE -> replay works */
	fail_reg = DRV2624_REG_MODE;
	fail_reg_once = true;
	hw_reset_calls = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(hw_reset_calls == 1 && d.mnEffectType == FF_PERIODIC &&
	       d.mnWorkMode == DRV2624_NEW_RTP_MODE);
	rtp_log_count = sleep_ms_count = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(rtp_log_count == 3 && rtp_log[1] == 0x40 && rtp_log[2] == 0x20);

	/* 3a. Concurrent upload of effect 20 mid-stream during effect 25 */
	assert(upload_periodic(&idev, 25, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	rtp_log_count = sleep_ms_count = playback_works = 0;
	hook_idev = &idev;
	hook_action = 1;
	hook_fired = 0;
	usleep_hook = rtp_midstream_hook;
	haptics_playback_work_routine(&d.haptics_playback_work);
	usleep_hook = NULL;
	assert(hook_fired == 1);
	/* Stopped cleanly after first command of effect 25 without touching effect 20 cursor */
	assert(rtp_log_count == 2 && rtp_log[0] == 0 && rtp_log[1] == 0x60);
	assert(!d.mbPlayRequested && playback_works == 1 && d.play.effect_id == 21);
	/* Now play the newly uploaded effect 20 -> plays completely from start */
	rtp_log_count = sleep_ms_count = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(rtp_log_count == 3 && rtp_log[0] == 0 && rtp_log[1] == 0x40 && rtp_log[2] == 0x20);

	/* 3b. Concurrent replay playback(1) mid-stream aborts stale generation early */
	assert(upload_periodic(&idev, 25, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	rtp_log_count = sleep_ms_count = 0;
	hook_action = 2;
	hook_fired = 0;
	usleep_hook = rtp_midstream_hook;
	haptics_playback_work_routine(&d.haptics_playback_work);
	usleep_hook = NULL;
	assert(hook_fired == 1 && rtp_log_count == 2 && rtp_log[1] == 0x60);
	assert(d.mbPlayRequested); /* queued replay ready for next worker run */

	/* 3c. Concurrent erase() mid-stream aborts cleanly without extra drv2624_stop */
	assert(play_locked(&idev, 0, 1) == 0);
	rtp_log_count = sleep_ms_count = stop_calls = 0;
	hook_action = 3;
	hook_fired = 0;
	usleep_hook = rtp_midstream_hook;
	haptics_playback_work_routine(&d.haptics_playback_work);
	usleep_hook = NULL;
	assert(hook_fired == 1 && rtp_log_count == 2 && d.mnEffectType == 0 && !d.mbPlayRequested);
	/* 1 stop in work_routine entry + 1 stop in erase(); get_command_str epilogue did NOT double-stop! */
	assert(stop_calls == 2);

	/* 3d. Concurrent RUN_DIAG preemption mid-stream must NOT be stopped by get_command_str epilogue */
	assert(upload_periodic(&idev, 25, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	rtp_log_count = sleep_ms_count = stop_calls = 0;
	hook_action = 4;
	hook_fired = 0;
	usleep_hook = rtp_midstream_hook;
	haptics_playback_work_routine(&d.haptics_playback_work);
	usleep_hook = NULL;
	assert(hook_fired == 1 && rtp_log_count == 2 && rtp_log[1] == 0x60);
	assert(stop_calls == 2); /* entry stop + diag pre-stop; epilogue skipped stop! */
	assert(READ_ONCE(d.mnVibratorPlaying) == YES && d.mnWorkMode == DRV2624_DIAG_MODE);
	d.mnVibratorPlaying = NO;

	/* 3e. I2C write failure INSIDE get_command_str() triggers drv2624_recover & preserves NEW_RTP_MODE */
	assert(upload_periodic(&idev, 20, STRONG_MAGNITUDE, data) == 0);
	assert(play_locked(&idev, 0, 1) == 0);
	rtp_log_count = hw_reset_calls = err_log_count = 0;
	hook_action = 5;
	hook_fired = 0;
	usleep_hook = rtp_midstream_hook;
	haptics_playback_work_routine(&d.haptics_playback_work);
	usleep_hook = NULL;
	assert(hook_fired == 1 && rtp_log_count == 2 && rtp_log[0] == 0 && rtp_log[1] == 0x40);
	assert(hw_reset_calls == 1 && d.mnWorkMode == DRV2624_NEW_RTP_MODE &&
	       d.mnVibratorPlaying == NO && d.last_play_gen == 0);
	/* Replay after mid-stream I2C recovery succeeds cleanly */
	rtp_log_count = 0;
	assert(play_locked(&idev, 0, 1) == 0);
	haptics_playback_work_routine(&d.haptics_playback_work);
	assert(rtp_log_count == 3 && rtp_log[1] == 0x40 && rtp_log[2] == 0x20);

	/* 3f. drv2624_load_rtp_1() safe reload (larger/smaller sizes, invalid/NULL fw, ASan leak/UAF check) */
	{
		unsigned char big_blob[sizeof(test_rtp_blob) + 64];
		struct firmware fw_small = { .size = sizeof(test_rtp_blob), .data = test_rtp_blob };
		struct firmware fw_big = { .size = sizeof(big_blob), .data = big_blob };
		unsigned char bad_hdr[32] = { 0 };
		struct firmware fw_bad = { .size = sizeof(bad_hdr), .data = bad_hdr };

		memcpy(big_blob, test_rtp_blob, sizeof(test_rtp_blob));
		memset(big_blob + sizeof(test_rtp_blob), 0, 64);

		release_firmware_calls = 0;
		drv2624_load_rtp_1(&fw_small, &d);
		assert(release_firmware_calls == 1 && rtp_data != NULL);
		assert(rtp_get_effect_duration(20) == 30);

		/* Reloading a LARGER firmware reallocates safely without heap overflow or UAF */
		drv2624_load_rtp_1(&fw_big, &d);
		assert(release_firmware_calls == 2 && rtp_data != NULL);
		assert(rtp_get_effect_duration(25) == 45);

		/* Invalid firmware drops open_rtp and frees both old & new buffers cleanly */
		drv2624_load_rtp_1(&fw_bad, &d);
		assert(release_firmware_calls == 3 && rtp_data == NULL);
		assert(rtp_get_effect_duration(20) == -INVALID);

		/* NULL firmware is handled without crashing */
		drv2624_load_rtp_1(NULL, &d);
		assert(release_firmware_calls == 3 && rtp_data == NULL);

		/* Restore valid firmware for stress test, and clean up afterwards */
		drv2624_load_rtp_1(&fw_small, &d);
		assert(rtp_data != NULL && rtp_get_effect_duration(20) == 30);
	}

	/* 4. Multi-threaded pthread concurrency stress test: get_command_str vs upload/set_running_effect_id/erase */
	{
		struct rtp_stress_ctx ctx = { .d = &d, .idev = &idev, .stop = 0 };
		pthread_t tid;

		rtp_stress_mode = true;
		assert(pthread_create(&tid, NULL, rtp_stress_writer_thread, &ctx) == 0);
		while (!__atomic_load_n(&ctx.stop, __ATOMIC_SEQ_CST))
			haptics_playback_work_routine(&d.haptics_playback_work);
		assert(pthread_join(tid, NULL) == 0);
		haptics_playback_work_routine(&d.haptics_playback_work);
		rtp_stress_mode = false;
	}

	rtp_parse(NULL, 0);
	kfree(rtp_data);
	rtp_data = NULL;
	destroy_dev(&d, &idev);
}

int main(void)
{
	struct drv2624_data d = {0};
	struct input_dev idev = { .drvdata = &d };
	u16 prev_gain = 0;
	unsigned char prev_rtp = 0;

	reset(); assert(drv2624_set_go_bit(&d, GO) == 0 && reads == 1 && delays == 1);
	reset(); mismatch_reads = 3; assert(drv2624_set_go_bit(&d, GO) == 0 && reads == 4);
	reset(); mismatch_reads = 1; read_error_at = 2;
	assert(drv2624_set_go_bit(&d, GO) == -EIO && reads == 2);
	reset(); write_error = -EIO; assert(drv2624_set_go_bit(&d, STOP) == -EIO && !reads);
	reset(); mismatch_reads = 100; assert(drv2624_set_go_bit(&d, GO) == -ETIMEDOUT);
	assert(reads == GO_BIT_MAX_RETRY_CNT && delays == GO_BIT_MAX_RETRY_CNT);
	assert(!drv2624_fault_status(0));
	assert(drv2624_fault_status(OVERCURRENT_MASK));
	assert(drv2624_fault_status(OVERTEMPRATURE_MASK));
	assert(drv2624_fault_status(ULVO_MASK));
	assert(drv2624_fault_status(PRG_ERR_MASK));

	/* QTI Vibrator HAL gain rescaling: 0..0x7fff -> 0..0xffff */
	gain_works = 0;
	drv2624_haptics_set_gain(&idev, 0);
	assert(gain_works == 1 && d.ff_gain == 0);
	assert(drv2624_calc_rtp_input(0x7fff, d.ff_gain) == 0);
	assert(drv2624_calc_rtp_input(0, 0xffff) == 0);

	drv2624_haptics_set_gain(&idev, 1);
	assert(gain_works == 2 && d.ff_gain == 2);
	assert(drv2624_calc_rtp_input(0x7fff, d.ff_gain) == 1);
	assert(drv2624_calc_ram_scale(d.ff_gain) == PERCENTAGE_25);

	drv2624_haptics_set_gain(&idev, 0x3fff); /* LIGHT: round(16383*65535/32767) = 32766 */
	assert(gain_works == 3 && d.ff_gain == 0x7ffe);
	assert(drv2624_calc_ram_scale(d.ff_gain) == PERCENTAGE_50);
	assert(drv2624_calc_rtp_input(0x7fff, d.ff_gain) == 0x3f);

	drv2624_haptics_set_gain(&idev, 0x5fff); /* MEDIUM */
	assert(gain_works == 4 && d.ff_gain == 0xbfff);
	assert(drv2624_calc_ram_scale(d.ff_gain) == PERCENTAGE_75);
	assert(drv2624_calc_rtp_input(0x7fff, d.ff_gain) == 0x5f);

	drv2624_haptics_set_gain(&idev, 0x7fff); /* STRONG (100%) */
	assert(gain_works == 5 && d.ff_gain == 0xffff);
	assert(drv2624_calc_ram_scale(d.ff_gain) == PERCENTAGE_100);
	assert(drv2624_calc_rtp_input(0x7fff, d.ff_gain) == 0x7f);

	drv2624_haptics_set_gain(&idev, 0xffff); /* over-range clamped safely */
	assert(gain_works == 6 && d.ff_gain == 0xffff);
	assert(drv2624_calc_ram_scale(d.ff_gain) == PERCENTAGE_100);
	assert(drv2624_calc_rtp_input(0x7fff, d.ff_gain) == 0x7f);

	/* Exhaustive monotonicity & UBSan check across full u16 domain */
	for (u32 g = 0; g <= 0xffffU; g++) {
		unsigned char rtp;

		drv2624_haptics_set_gain(&idev, (u16)g);
		assert(d.ff_gain >= prev_gain);
		rtp = drv2624_calc_rtp_input(0x7fff, d.ff_gain);
		assert(rtp >= prev_rtp && rtp <= 0x7f);
		prev_gain = d.ff_gain;
		prev_rtp = rtp;
	}
	assert(prev_gain == 0xffff && prev_rtp == 0x7f);

	test_ram_magnitude_and_stale_gain();
	test_upload_error_and_playback_stop();
	test_ram_ordering_and_waveform_error();
	test_new_rtp_replay_concurrency_and_bounds();

	puts("DRV2624 extracted-code tests: GO timeout, fault classification, gain rescaling, RAM magnitude/ordering, NEW_RTP replay/concurrency/bounds, non-blocking upload and stop passed");
	return 0;
}
