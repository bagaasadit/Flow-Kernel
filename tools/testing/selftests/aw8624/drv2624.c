// SPDX-License-Identifier: GPL-2.0
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define DRV2624_REG_GO 0x0c
#define DRV2624_GO_BIT_MASK 0x01
#define GO_BIT_CHECK_INTERVAL 5
#define GO_BIT_MAX_RETRY_CNT 20
#define GO 1
#define STOP 0
#define OVERCURRENT_MASK 0x01
#define OVERTEMPRATURE_MASK 0x02
#define ULVO_MASK 0x04
#define PRG_ERR_MASK 0x10
#define dev_dbg(...) do {} while (0)
#define dev_err(...) do {} while (0)
typedef uint16_t u16;
typedef uint32_t u32;
#define WRITE_ONCE(x, v) ((x) = (v))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define min_t(type, a, b) min((type)(a), (type)(b))
#define clamp_t(type, val, lo, hi) \
	((type)(val) < (type)(lo) ? (type)(lo) : \
	 (type)(val) > (type)(hi) ? (type)(hi) : (type)(val))
#define DIV_ROUND_CLOSEST(x, y) (((x) + ((y) / 2)) / (y))
enum wave_main_scale { PERCENTAGE_100, PERCENTAGE_75, PERCENTAGE_50, PERCENTAGE_25 };
struct work_struct { int dummy; };
struct drv2624_data { void *dev; u16 ff_gain; struct work_struct haptics_set_gain_work; };
struct input_dev { struct drv2624_data *drvdata; };
static struct drv2624_data *input_get_drvdata(struct input_dev *dev) { return dev->drvdata; }
static int write_error, read_error_at, mismatch_reads, reads, delays, gain_works;
static unsigned char requested;
static void drv2624_queue_work(struct drv2624_data *d, struct work_struct *w)
{
	assert(w == &d->haptics_set_gain_work);
	gain_works++;
}
static int drv2624_reg_write(struct drv2624_data *d, unsigned char reg, unsigned char val)
{
	(void)d; assert(reg == DRV2624_REG_GO); requested = val; return write_error;
}
static int drv2624_reg_read(struct drv2624_data *d, unsigned char reg)
{
	(void)d; assert(reg == DRV2624_REG_GO); reads++;
	if (reads == read_error_at) return -EIO;
	return reads <= mismatch_reads ? !requested : requested;
}
static void mdelay(unsigned int ms) { assert(ms == GO_BIT_CHECK_INTERVAL); delays++; }
/* EXTRACT drv2624_calc_rtp_input */
/* EXTRACT drv2624_calc_ram_scale */
/* EXTRACT drv2624_set_go_bit */
/* EXTRACT drv2624_fault_status */
/* EXTRACT drv2624_haptics_set_gain */
static void reset(void)
{
	write_error = read_error_at = mismatch_reads = reads = delays = requested = 0;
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

	puts("DRV2624 extracted-code tests: GO timeout, fault classification, and gain rescaling passed");
	return 0;
}
