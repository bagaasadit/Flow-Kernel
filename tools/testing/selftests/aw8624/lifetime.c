// SPDX-License-Identifier: GPL-2.0
/* Exact-source async firmware lifecycle tests using pthread-backed mocks. */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int atomic_t;
#define atomic_set(a, v) (*(a) = (v))
#define AW8624_MAX_RAM_WAVES 16
/* EXTRACT_HEADER_DEFINES */
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define min_t(type, a, b) min((type)(a), (type)(b))
#define READ_ONCE(x) __atomic_load_n(&(x), __ATOMIC_SEQ_CST)
#define WRITE_ONCE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_SEQ_CST)
#define smp_wmb() __atomic_thread_fence(__ATOMIC_RELEASE)
#define mutex_lock(m) assert(!pthread_mutex_lock(m))
#define mutex_unlock(m) assert(!pthread_mutex_unlock(m))
#define pr_debug(...)                                                                              \
	do {                                                                                       \
	} while (0)
#define pr_err(...)                                                                                \
	do {                                                                                       \
	} while (0)
#define THIS_MODULE NULL
#define GFP_KERNEL 0
#define FW_ACTION_HOTPLUG 0
#define AWINIC_RAM_UPDATE_DELAY 1
#define AW8624_RTP_NAME_MAX 64
#define AW8624_HAPTIC_RTP_MODE 2
#define AW8624_REG_SYSCTRL 1
#define AW8624_BIT_SYSCTRL_RAMINIT_MASK 2
#define AW8624_BIT_SYSCTRL_RAMINIT_EN 3
#define AW8624_BIT_SYSCTRL_RAMINIT_OFF 4
#define AW8624_REG_BASE_ADDRH 5
#define AW8624_REG_BASE_ADDRL 6
#define AW8624_REG_FIFO_AEH 7
#define AW8624_REG_FIFO_AEL 8
#define AW8624_REG_FIFO_AFH 9
#define AW8624_REG_FIFO_AFL 10
#define AW8624_REG_RAMADDRH 11
#define AW8624_REG_RAMADDRL 12
#define AW8624_REG_RAMDATA 13
struct wait_queue {
	pthread_mutex_t lock;
	pthread_cond_t cond;
};
#define wake_up_all(q)                                                                             \
	do {                                                                                       \
		pthread_mutex_lock(&(q)->lock);                                                    \
		pthread_cond_broadcast(&(q)->cond);                                                \
		pthread_mutex_unlock(&(q)->lock);                                                  \
	} while (0)
#define wait_event(q, condition)                                                                   \
	do {                                                                                       \
		pthread_mutex_lock(&(q).lock);                                                     \
		while (!(condition))                                                               \
			pthread_cond_wait(&(q).cond, &(q).lock);                                   \
		pthread_mutex_unlock(&(q).lock);                                                   \
	} while (0)
struct firmware {
	size_t size;
	const u8 *data;
};
struct aw8624_container {
	int len;
	u8 data[];
};
/* EXTRACT_RAM_CACHE_STRUCT */
struct aw8624 {
	pthread_mutex_t lock, rtp_lock, firmware_lock;
	struct wait_queue firmware_wait;
	struct {
		unsigned int baseaddr_shift, ram_shift, base_addr, len;
		unsigned short check_sum;
	} ram;
	struct aw8624_ram_cache ram_cache;
	atomic_t ram_cache_stale;
	unsigned int firmware_pending, rtp_file_num;
	int ram_work, play_mode, ram_init, rtp_init;
	u16 ram_wave_valid_mask;
	u16 ram_wave_dur_ms[AW8624_MAX_RAM_WAVES];
	bool shutting_down, suspended;
	void *dev;
};
/* EXTRACT_RTP_TABLE */
static char *aw8624_ram_name = "aw8624_haptic.bin";
static struct aw8624_container *aw8624_rtp;
static struct aw8624_container *aw8624_ram_fw;
static pthread_mutex_t gate_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate_cond = PTHREAD_COND_INITIALIZER;
static bool block_write, write_started, allow_write, shutdown_returned;
static int writes, released, schedule_failure, request_count, cancel_count, late_request;
static void (*callback[8])(const struct firmware *, void *);
static void *callback_context[8];
static u8 ram_data[] = {0, 10, 0, 4, 1, 2, 3};
static struct firmware ram_fw = {sizeof(ram_data), ram_data};
static u8 rtp_data[] = {1, 2, 3};
static struct firmware rtp_fw = {sizeof(rtp_data), rtp_data};
static void *kzalloc(size_t n, int flags)
{
	(void)flags;
	return calloc(1, n);
}
static void kfree(void *p)
{
	free(p);
}
static void *vmalloc(size_t n)
{
	return malloc(n);
}
static void vfree(void *p)
{
	free(p);
}
static void release_firmware(const struct firmware *fw)
{
	assert(fw);
	released++;
}
static int request_firmware_nowait(void *module, int action, const char *name, void *dev, int flags,
				   void *context, void (*cb)(const struct firmware *, void *))
{
	(void)module;
	(void)action;
	(void)name;
	(void)dev;
	(void)flags;
	if (READ_ONCE(((struct aw8624 *)context)->shutting_down)) {
		late_request++;
		return -ENODEV;
	}
	if (schedule_failure)
		return -ENOMEM;
	assert(request_count < 8);
	callback[request_count] = cb;
	callback_context[request_count] = context;
	request_count++;
	return 0;
}
static void cancel_delayed_work_sync(int *work)
{
	(void)work;
	cancel_count++;
}
static void write_maybe_wait(void)
{
	writes++;
	pthread_mutex_lock(&gate_lock);
	if (block_write) {
		block_write = false;
		write_started = true;
		pthread_cond_broadcast(&gate_cond);
		while (!allow_write)
			pthread_cond_wait(&gate_cond, &gate_lock);
	}
	pthread_mutex_unlock(&gate_lock);
}
static int aw8624_i2c_write_bits(struct aw8624 *a, int r, int m, int v)
{
	(void)a;
	(void)r;
	(void)m;
	(void)v;
	write_maybe_wait();
	return 0;
}
static int aw8624_i2c_write(struct aw8624 *a, int r, int v)
{
	(void)a;
	(void)r;
	(void)v;
	write_maybe_wait();
	return 0;
}

/* EXTRACT aw8624_firmware_done */
/* EXTRACT aw8624_request_firmware */
/* EXTRACT aw8624_rtp_loaded */
/* EXTRACT aw8624_rtp_update */
/* EXTRACT aw8624_ram_wave_mask */
/* EXTRACT aw8624_ram_cache_invalidate */
/* EXTRACT aw8624_container_update */
/* EXTRACT aw8624_ram_loaded */
/* EXTRACT aw8624_ram_update */
/* EXTRACT aw8624_shutdown_firmware */

static void setup(struct aw8624 *a)
{
	memset(a, 0, sizeof(*a));
	assert(!pthread_mutex_init(&a->lock, NULL));
	assert(!pthread_mutex_init(&a->rtp_lock, NULL));
	assert(!pthread_mutex_init(&a->firmware_lock, NULL));
	assert(!pthread_mutex_init(&a->firmware_wait.lock, NULL));
	assert(!pthread_cond_init(&a->firmware_wait.cond, NULL));
	writes = released = request_count = schedule_failure = cancel_count = late_request = 0;
	block_write = write_started = allow_write = shutdown_returned = false;
}
static void cleanup(struct aw8624 *a)
{
	assert(a->firmware_pending == 0);
	free(aw8624_rtp);
	aw8624_rtp = NULL;
	free(aw8624_ram_fw);
	aw8624_ram_fw = NULL;
	assert(!pthread_cond_destroy(&a->firmware_wait.cond));
	assert(!pthread_mutex_destroy(&a->firmware_wait.lock));
	assert(!pthread_mutex_destroy(&a->firmware_lock));
	assert(!pthread_mutex_destroy(&a->rtp_lock));
	assert(!pthread_mutex_destroy(&a->lock));
}
static void run_callback(int i, const struct firmware *fw)
{
	callback[i](fw, callback_context[i]);
}
static void *run_parent(void *arg)
{
	(void)arg;
	run_callback(0, &ram_fw);
	return NULL;
}
static void *run_shutdown(void *arg)
{
	aw8624_shutdown_firmware(arg);
	pthread_mutex_lock(&gate_lock);
	shutdown_returned = true;
	pthread_cond_broadcast(&gate_cond);
	pthread_mutex_unlock(&gate_lock);
	return NULL;
}
static void wait_for_shutdown_flag(struct aw8624 *a)
{
	struct timespec tick = {.tv_nsec = 1000000};

	for (int i = 0; i < 2000 && !READ_ONCE(a->shutting_down); i++)
		nanosleep(&tick, NULL);
	assert(READ_ONCE(a->shutting_down));
}
static void test_firmware_paths(void)
{
	struct aw8624 a;

	setup(&a);
	schedule_failure = 1;
	assert(aw8624_ram_update(&a) == -ENOMEM && a.firmware_pending == 0);
	schedule_failure = 0;
	assert(aw8624_ram_update(&a) == 0 && a.firmware_pending == 1);
	run_callback(0, &ram_fw);
	assert(a.ram_init == 1 && a.ram.base_addr == 4 && a.ram.len == sizeof(ram_data));
	assert(aw8624_ram_fw && aw8624_ram_fw->len == sizeof(ram_data));
	assert(request_count == 2 && a.firmware_pending == 1 && writes > 0 && released == 1);
	run_callback(1, &rtp_fw);
	assert(a.firmware_pending == 0 && a.rtp_init && aw8624_rtp->len == 3 && released == 2);
	assert(aw8624_ram_update(&a) == 0);
	run_callback(2, NULL);
	assert(a.firmware_pending == 0 && released == 2);
	u8 short_data[] = {0, 4, 4};
	struct firmware short_fw = {sizeof(short_data), short_data};

	assert(aw8624_ram_update(&a) == 0);
	run_callback(3, &short_fw);
	assert(a.firmware_pending == 0 && released == 3);
	u8 bad[] = {0, 0, 0, 4, 1};
	struct firmware bad_fw = {sizeof(bad), bad};

	assert(aw8624_ram_update(&a) == 0);
	run_callback(4, &bad_fw);
	assert(a.firmware_pending == 0 && released == 4);
	struct firmware huge_fw = {(size_t)INT_MAX, ram_data};

	assert(aw8624_ram_update(&a) == 0);
	run_callback(5, &huge_fw);
	assert(a.firmware_pending == 0 && released == 5);
	a.suspended = true;
	writes = 0;
	assert(aw8624_ram_update(&a) == 0);
	run_callback(6, &ram_fw);
	assert(writes == 0 && a.ram_init == 0 && a.firmware_pending == 0 && request_count == 7);
	cleanup(&a);
}
static void test_shutdown_waits_for_child(void)
{
	struct aw8624 a;
	pthread_t thread;

	setup(&a);
	assert(aw8624_ram_update(&a) == 0);
	run_callback(0, &ram_fw);
	assert(request_count == 2 && a.firmware_pending == 1);
	assert(!pthread_create(&thread, NULL, run_shutdown, &a));
	wait_for_shutdown_flag(&a);
	pthread_mutex_lock(&gate_lock);
	assert(!shutdown_returned);
	pthread_mutex_unlock(&gate_lock);
	run_callback(1, &rtp_fw);
	assert(!pthread_join(thread, NULL));
	assert(shutdown_returned && a.firmware_pending == 0 && !a.rtp_init && !aw8624_rtp);
	assert(cancel_count == 1 && aw8624_ram_update(&a) == -ENODEV);
	cleanup(&a);
}
static void test_shutdown_blocks_new_child(void)
{
	struct aw8624 a;
	pthread_t parent, shutdown;

	setup(&a);
	assert(aw8624_ram_update(&a) == 0);
	block_write = true;
	assert(!pthread_create(&parent, NULL, run_parent, NULL));
	pthread_mutex_lock(&gate_lock);
	while (!write_started)
		pthread_cond_wait(&gate_cond, &gate_lock);
	pthread_mutex_unlock(&gate_lock);
	assert(!pthread_create(&shutdown, NULL, run_shutdown, &a));
	wait_for_shutdown_flag(&a);
	pthread_mutex_lock(&gate_lock);
	assert(!shutdown_returned);
	allow_write = true;
	pthread_cond_broadcast(&gate_cond);
	pthread_mutex_unlock(&gate_lock);
	assert(!pthread_join(parent, NULL));
	assert(!pthread_join(shutdown, NULL));
	assert(shutdown_returned && a.firmware_pending == 0 && request_count == 1 &&
	       late_request == 0);
	cleanup(&a);
}
static void test_ram_wave_mask(void)
{
	struct aw8624 a;
	/*
	 * 11-descriptor AW8624 SRAM image (base 0x0800):
	 * eid 0,3,5,6,9,10: multi-byte non-zero payloads
	 * eid 1,2,4,7: 1-byte placeholders (sa == ea)
	 * eid 8: multi-byte all-zero payload
	 */
	const size_t total = 4 + 1 + 11 * 4 + 18;
	struct aw8624_container *c = calloc(1, sizeof(*c) + total);
	u8 *sram;
	const u16 sa[11] = {0x082d, 0x082f, 0x0830, 0x0831, 0x0833, 0x0834,
			    0x0836, 0x0838, 0x0839, 0x083b, 0x083d};
	const u16 ea[11] = {0x082e, 0x082f, 0x0830, 0x0832, 0x0833, 0x0835,
			    0x0837, 0x0838, 0x083a, 0x083c, 0x083e};

	assert(c);
	setup(&a);
	c->len = (int)total;
	c->data[2] = 0x08;
	c->data[3] = 0x00;
	sram = c->data + 4;
	sram[0] = 0x85;
	for (int i = 0; i < 11; i++) {
		int off = 1 + i * 4;

		sram[off] = sa[i] >> 8;
		sram[off + 1] = sa[i] & 0xff;
		sram[off + 2] = ea[i] >> 8;
		sram[off + 3] = ea[i] & 0xff;
	}
	/* Populate non-zero sample bytes for valid waves; leave eid=8 zero. */
	sram[0x2d] = 0x40;
	sram[0x31] = 0x50;
	sram[0x34] = 0x60;
	sram[0x36] = 0x30;
	sram[0x3b] = 0x46;
	sram[0x3d] = 0x20;
	a.ram_cache.valid = 0x1ff;
	a.ram_cache_stale = 1;
	assert(aw8624_container_update(&a, c));
	assert(a.ram_cache.valid == 0 && a.ram_cache_stale == 0);
	assert(a.ram_wave_valid_mask ==
	       ((1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 9) |
		(1u << 10)));
	for (int i = 0; i < AW8624_MAX_RAM_WAVES; i++) {
		if (a.ram_wave_valid_mask & (1u << i))
			assert(a.ram_wave_dur_ms[i] == 1);
		else
			assert(a.ram_wave_dur_ms[i] == 0);
	}
	free(c);
	cleanup(&a);
}
static void test_ram_wave_durations_24khz(void)
{
	struct aw8624 a;
	/*
	 * 9-descriptor AW8624 SRAM image at base 0x0800 (24 samples/ms):
	 * eid 0: 240 samples (exact 10 ms)
	 * eid 1: 1-byte placeholder (sa == ea -> invalid, 0 ms)
	 * eid 2: 241 samples (ceiling -> 11 ms)
	 * eid 3: 360 samples (exact 15 ms)
	 * eid 4: 240 zero bytes (silent -> invalid, 0 ms)
	 * eid 5: 25 samples (ceiling -> 2 ms)
	 * eid 6: 874 samples (stock CLICK 36.42 ms -> ceiling 37 ms)
	 * eid 7: 402 samples (stock POP / DOUBLE_CLICK pulse 16.75 ms -> 17 ms)
	 * eid 8: out-of-bounds ea -> invalid, 0 ms
	 */
	const unsigned int hdr_bytes = 1 + 9 * 4;
	const unsigned int lens[8] = {240, 1, 241, 360, 240, 25, 874, 402};
	unsigned int payload_bytes = 0;

	for (int i = 0; i < 8; i++)
		payload_bytes += lens[i];
	const size_t total = 4 + hdr_bytes + payload_bytes;
	struct aw8624_container *c = calloc(1, sizeof(*c) + total);
	u8 *sram;
	unsigned int cur = 0x0800 + hdr_bytes;

	assert(c);
	setup(&a);
	c->len = (int)total;
	c->data[2] = 0x08;
	c->data[3] = 0x00;
	sram = c->data + 4;
	sram[0] = 0x85;
	for (int i = 0; i < 8; i++) {
		unsigned int sa = cur;
		unsigned int ea = cur + lens[i] - 1;
		int off = 1 + i * 4;

		sram[off] = sa >> 8;
		sram[off + 1] = sa & 0xff;
		sram[off + 2] = ea >> 8;
		sram[off + 3] = ea & 0xff;
		if (i != 1 && i != 4)
			sram[sa - 0x0800 + lens[i] / 2] = 0x42;
		cur += lens[i];
	}
	/* eid 8: intentionally out of bounds */
	sram[1 + 8 * 4] = (cur >> 8) & 0xff;
	sram[1 + 8 * 4 + 1] = cur & 0xff;
	sram[1 + 8 * 4 + 2] = ((cur + 50) >> 8) & 0xff;
	sram[1 + 8 * 4 + 3] = (cur + 50) & 0xff;

	assert(aw8624_container_update(&a, c));
	assert(a.ram_wave_valid_mask ==
	       ((1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) |
		(1u << 6) | (1u << 7)));
	assert(a.ram_wave_dur_ms[0] == 10);
	assert(a.ram_wave_dur_ms[1] == 0);
	assert(a.ram_wave_dur_ms[2] == 11);
	assert(a.ram_wave_dur_ms[3] == 15);
	assert(a.ram_wave_dur_ms[4] == 0);
	assert(a.ram_wave_dur_ms[5] == 2);
	assert(a.ram_wave_dur_ms[6] == 37);
	assert(a.ram_wave_dur_ms[7] == 17);
	assert(a.ram_wave_dur_ms[8] == 0);
	for (int i = 9; i < AW8624_MAX_RAM_WAVES; i++)
		assert(a.ram_wave_dur_ms[i] == 0);
	free(c);
	cleanup(&a);
}
int main(void)
{
	test_firmware_paths();
	test_ram_wave_mask();
	test_ram_wave_durations_24khz();
	test_shutdown_waits_for_child();
	test_shutdown_blocks_new_child();
	puts("AW8624 tests: firmware lifetime, RAM duration parsing, and suspend races passed");
	return 0;
}
