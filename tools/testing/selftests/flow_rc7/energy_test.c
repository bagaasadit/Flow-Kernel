// SPDX-License-Identifier: GPL-2.0
/*
 * Extracted-code userspace regression tests for kernel/sched/energy.c
 * (Zero-DTB freq-energy-model auto-detection & normalization).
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

typedef uint32_t u32;
typedef uint32_t __be32;

#define CONFIG_SMP 1
#define NR_CPUS 8
#define NR_SD_LEVELS 8
#define SD_LEVEL0 0
#define SD_LEVEL1 1
#define SCHED_CAPACITY_SHIFT 10
#define SCHED_CAPACITY_SCALE (1L << SCHED_CAPACITY_SHIFT)

#define GFP_NOWAIT 0
#define GFP_KERNEL 0
#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif

#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define WRITE_ONCE(x, val) ((x) = (val))
#define READ_ONCE(x) (x)
#define smp_wmb() __sync_synchronize()
#define smp_rmb() __sync_synchronize()

#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline void *ERR_PTR(long error) { return (void *)error; }
static inline long PTR_ERR(const void *ptr) { return (long)ptr; }
static inline bool IS_ERR(const void *ptr) { return IS_ERR_VALUE((unsigned long)ptr); }
static inline bool IS_ERR_OR_NULL(const void *ptr) { return !ptr || IS_ERR(ptr); }

static inline u32 be32_to_cpup(const __be32 *p)
{
	const unsigned char *b = (const unsigned char *)p;
	return ((u32)b[0] << 24) | ((u32)b[1] << 16) | ((u32)b[2] << 8) | (u32)b[3];
}

static inline __be32 cpu_to_be32(u32 v)
{
	__be32 out;
	unsigned char *b = (unsigned char *)&out;
	b[0] = (v >> 24) & 0xff;
	b[1] = (v >> 16) & 0xff;
	b[2] = (v >> 8) & 0xff;
	b[3] = v & 0xff;
	return out;
}

static int mock_nr_cpus = 8;
#define nr_cpu_ids mock_nr_cpus
#define for_each_possible_cpu(cpu) for ((cpu) = 0; (cpu) < mock_nr_cpus; (cpu)++)
#define for_each_possible_sd_level(level) for ((level) = 0; (level) < NR_SD_LEVELS; (level)++)

struct capacity_state {
	unsigned long cap;
	unsigned long frequency;
	unsigned long power;
};

struct idle_state {
	unsigned long power;
};

struct sched_group_energy {
	unsigned int nr_idle_states;
	struct idle_state *idle_states;
	unsigned int nr_cap_states;
	struct capacity_state *cap_states;
};

struct property {
	const char *name;
	int length;
	void *value;
};

struct device_node {
	const char *name;
	bool has_sched_energy_costs;
	bool has_freq_energy_model;
	struct device_node *cost_nodes[NR_SD_LEVELS];
	struct property busy_cost;
	bool has_busy_cost;
	struct property idle_cost;
	bool has_idle_cost;
};

struct device {
	int cpu_id;
};

struct platform_device {
	struct device dev;
};

struct dev_pm_opp {
	unsigned long rate_hz;
};

struct mutex {
	int locked;
	int lock_count;
};

static struct mutex sched_domains_mutex = { 0, 0 };

static inline void mutex_lock(struct mutex *m)
{
	assert(!m->locked);
	m->locked = 1;
	m->lock_count++;
}

static inline void mutex_unlock(struct mutex *m)
{
	assert(m->locked);
	m->locked = 0;
}

/* Mock tracking state */
static struct device_node *mock_cpu_nodes[NR_CPUS];
static struct device mock_cpu_devs[NR_CPUS];
static struct dev_pm_opp mock_opps[NR_CPUS];
static bool mock_opp_ready = true;
static int mock_opp_fail_cpu = -1;
static int mock_opp_err = -ENODEV;
static unsigned long mock_cpu_scale[NR_CPUS];
static bool mock_energy_aware = true;
static bool mock_expect_sd_lock;
static int mock_of_refcount;
static int mock_opp_refcount;
static int mock_pr_warn_count;
static int mock_inferred_info_count;
static int mock_walt_map_calls;
static int mock_fail_kcalloc_after = -1;
static int mock_kcalloc_calls;

static void *kcalloc(size_t n, size_t size, int flags)
{
	(void)flags;
	if (mock_fail_kcalloc_after >= 0 && mock_kcalloc_calls++ >= mock_fail_kcalloc_after)
		return NULL;
	return calloc(n, size);
}

static void *kmalloc_array(size_t n, size_t size, int flags)
{
	(void)flags;
	return calloc(n, size);
}

static void kfree(const void *p)
{
	free((void *)p);
}

static void pr_warn(const char *fmt, ...)
{
	(void)fmt;
	mock_pr_warn_count++;
}

static void pr_info(const char *fmt, ...)
{
	if (strstr(fmt, "Inferred freq-energy-model"))
		mock_inferred_info_count++;
}

static void dev_dbg(struct device *dev, const char *fmt, ...) { (void)dev; (void)fmt; }
static void dev_info(struct device *dev, const char *fmt, ...)
{
	assert(!sched_domains_mutex.locked);
	(void)dev;
	(void)fmt;
}
static void dev_err(struct device *dev, const char *fmt, ...)
{
	assert(!sched_domains_mutex.locked);
	(void)dev;
	(void)fmt;
}

static bool energy_aware(void)
{
	return mock_energy_aware;
}

static unsigned long topology_get_cpu_scale(void *sd, int cpu)
{
	(void)sd;
	if (mock_expect_sd_lock)
		assert(sched_domains_mutex.locked == 1);
	return mock_cpu_scale[cpu];
}

static void walt_map_freq_to_load(void)
{
	assert(!sched_domains_mutex.locked);
	mock_walt_map_calls++;
}

static struct device_node *of_get_cpu_node(int cpu, unsigned int *thread)
{
	(void)thread;
	if (cpu < 0 || cpu >= mock_nr_cpus || !mock_cpu_nodes[cpu])
		return NULL;
	mock_of_refcount++;
	return mock_cpu_nodes[cpu];
}

static void of_node_put(struct device_node *node)
{
	if (node)
		mock_of_refcount--;
}

static const struct property *of_find_property(const struct device_node *np,
					       const char *name, int *lenp)
{
	static const struct property dummy_prop = { "dummy", 0, NULL };
	(void)lenp;
	if (!np)
		return NULL;
	if (strcmp(name, "sched-energy-costs") == 0)
		return np->has_sched_energy_costs ? &dummy_prop : NULL;
	if (strcmp(name, "freq-energy-model") == 0)
		return np->has_freq_energy_model ? &dummy_prop : NULL;
	if (strcmp(name, "busy-cost-data") == 0)
		return np->has_busy_cost ? &np->busy_cost : NULL;
	if (strcmp(name, "idle-cost-data") == 0)
		return np->has_idle_cost ? &np->idle_cost : NULL;
	return NULL;
}

static struct device_node *of_parse_phandle(const struct device_node *np,
					    const char *phandle_name, int index)
{
	(void)phandle_name;
	if (!np || index < 0 || index >= NR_SD_LEVELS || !np->cost_nodes[index])
		return NULL;
	mock_of_refcount++;
	return np->cost_nodes[index];
}

static struct device *get_cpu_device(unsigned int cpu)
{
	if ((int)cpu >= mock_nr_cpus)
		return NULL;
	mock_cpu_devs[cpu].cpu_id = (int)cpu;
	return &mock_cpu_devs[cpu];
}

static struct dev_pm_opp *dev_pm_opp_find_freq_floor(struct device *dev,
						     unsigned long *freq)
{
	assert(!sched_domains_mutex.locked);
	if (!mock_opp_ready ||
	    (mock_opp_fail_cpu >= 0 && dev->cpu_id >= mock_opp_fail_cpu))
		return ERR_PTR(mock_opp_err);
	if (*freq >= mock_opps[dev->cpu_id].rate_hz) {
		*freq = mock_opps[dev->cpu_id].rate_hz;
		mock_opp_refcount++;
		return &mock_opps[dev->cpu_id];
	}
	return ERR_PTR(-ERANGE);
}

static void dev_pm_opp_put(struct dev_pm_opp *opp)
{
	if (opp)
		mock_opp_refcount--;
}

/* Extracted directly from kernel/sched/energy.c */
struct sched_group_energy *sge_array[NR_CPUS][NR_SD_LEVELS];
static bool sge_ready;
static bool freq_energy_model;

/* EXTRACT free_resources */
/* EXTRACT busy_cost_uses_freq */
/* EXTRACT check_max_cap_vs_cpu_scale */
/* EXTRACT init_sched_energy_costs */
/* EXTRACT sched_energy_probe */

static void reset_state(void)
{
	free_resources();
	sge_ready = false;
	freq_energy_model = false;
	memset(mock_cpu_nodes, 0, sizeof(mock_cpu_nodes));
	memset(mock_opps, 0, sizeof(mock_opps));
	mock_nr_cpus = 8;
	mock_opp_ready = true;
	mock_opp_fail_cpu = -1;
	mock_opp_err = -ENODEV;
	mock_energy_aware = true;
	mock_expect_sd_lock = false;
	sched_domains_mutex.locked = 0;
	sched_domains_mutex.lock_count = 0;
	mock_of_refcount = 0;
	mock_opp_refcount = 0;
	mock_pr_warn_count = 0;
	mock_inferred_info_count = 0;
	mock_walt_map_calls = 0;
	mock_fail_kcalloc_after = -1;
	mock_kcalloc_calls = 0;
}

static void fill_be32_pairs(__be32 *dst, const u32 *pairs, int npairs)
{
	for (int i = 0; i < npairs * 2; i++)
		dst[i] = cpu_to_be32(pairs[i]);
}

static void fill_be32_arr(__be32 *dst, const u32 *vals, int n)
{
	for (int i = 0; i < n; i++)
		dst[i] = cpu_to_be32(vals[i]);
}

static void test_zero_dtb_omitted_freq_energy_model(void)
{
	/*
	 * Real Infinity-X v4.3 / Official LineageOS 22.2 stock DTB layout:
	 * omits 'freq-energy-model;' on all CPU nodes while storing raw kHz
	 * frequencies (300000..1804800 Silver, 652800..2208000 Gold).
	 */
	reset_state();
	struct platform_device pdev = { { 0 } };
	static const u32 silver_core_pairs[] = {
		300000, 34, 576000, 51, 768000, 63, 1017600, 79,
		1248000, 95, 1324800, 100, 1516800, 112, 1612800, 122,
		1708800, 132, 1804800, 153
	};
	static const u32 silver_cluster_pairs[] = {
		300000, 5, 576000, 5, 768000, 5, 1017600, 7,
		1248000, 8, 1324800, 10, 1516800, 10, 1612800, 12,
		1708800, 14, 1804800, 14
	};
	static const u32 gold_core_pairs[] = {
		652800, 110, 825600, 128, 979200, 156, 1113600, 184,
		1267200, 213, 1555200, 292, 1708800, 345, 1843200, 388,
		1900800, 406, 1996800, 446, 2112000, 530, 2208000, 549
	};
	static const u32 gold_cluster_pairs[] = {
		652800, 21, 825600, 21, 979200, 25, 1113600, 26,
		1267200, 33, 1555200, 41, 1708800, 43, 1843200, 49,
		1900800, 50, 1996800, 54, 2112000, 60, 2208000, 61
	};
	static const u32 idle_vals[] = { 16, 12, 8, 6 };

	__be32 s_core_be[20], s_cl_be[20], g_core_be[24], g_cl_be[24], idle_be[4];
	fill_be32_pairs(s_core_be, silver_core_pairs, 10);
	fill_be32_pairs(s_cl_be, silver_cluster_pairs, 10);
	fill_be32_pairs(g_core_be, gold_core_pairs, 12);
	fill_be32_pairs(g_cl_be, gold_cluster_pairs, 12);
	fill_be32_arr(idle_be, idle_vals, 4);

	struct device_node cost_s0 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(s_core_be), s_core_be }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(idle_be), idle_be } };
	struct device_node cost_s1 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(s_cl_be), s_cl_be }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(idle_be), idle_be } };
	struct device_node cost_g0 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(g_core_be), g_core_be }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(idle_be), idle_be } };
	struct device_node cost_g1 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(g_cl_be), g_cl_be }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(idle_be), idle_be } };

	struct device_node cpus[8];
	memset(cpus, 0, sizeof(cpus));
	for (int c = 0; c < 8; c++) {
		cpus[c].has_sched_energy_costs = true;
		cpus[c].has_freq_energy_model = false; /* OMITTED in stock ROM DTB */
		if (c < 6) {
			cpus[c].cost_nodes[0] = &cost_s0;
			cpus[c].cost_nodes[1] = &cost_s1;
			mock_cpu_scale[c] = 645;
			mock_opps[c].rate_hz = 1804800000UL;
		} else {
			cpus[c].cost_nodes[0] = &cost_g0;
			cpus[c].cost_nodes[1] = &cost_g1;
			mock_cpu_scale[c] = 1024;
			mock_opps[c].rate_hz = 2208000000UL;
		}
		mock_cpu_nodes[c] = &cpus[c];
	}

	/* Before init_sched_energy_costs, probe must defer */
	assert(sched_energy_probe(&pdev) == -EPROBE_DEFER);

	init_sched_energy_costs();
	assert(sge_ready == true);
	assert(freq_energy_model == true);
	assert(mock_pr_warn_count == 0);
	assert(mock_inferred_info_count == 1);
	assert(mock_of_refcount == 0);

	/* Frequencies stored, caps zeroed awaiting OPP normalization */
	assert(sge_array[0][SD_LEVEL0]->cap_states[0].frequency == 300000);
	assert(sge_array[0][SD_LEVEL0]->cap_states[0].cap == 0);
	assert(sge_array[6][SD_LEVEL0]->cap_states[11].frequency == 2208000);
	assert(sge_array[6][SD_LEVEL0]->cap_states[11].cap == 0);

	/* Defer when OPPs are not yet registered */
	mock_opp_ready = false;
	assert(sched_energy_probe(&pdev) == -EPROBE_DEFER);
	assert(mock_opp_refcount == 0);
	assert(sched_domains_mutex.locked == 0);

	/* Partial defer: Silver CPUs 0..5 succeed, Gold CPU 6 returns -ENODEV */
	mock_opp_ready = true;
	mock_opp_fail_cpu = 6;
	assert(sched_energy_probe(&pdev) == -EPROBE_DEFER);
	assert(mock_opp_refcount == 0);
	assert(sched_domains_mutex.locked == 0);
	assert(sched_domains_mutex.lock_count == 0);
	/* sge_array must remain untouched (all 0) after partial OPP defer */
	assert(sge_array[0][SD_LEVEL0]->cap_states[0].cap == 0);

	/* Run probe once all OPPs are ready; verify sched_domains_mutex discipline */
	mock_opp_fail_cpu = -1;
	mock_expect_sd_lock = true;
	assert(sched_energy_probe(&pdev) == 0);
	mock_expect_sd_lock = false;
	assert(sched_domains_mutex.locked == 0);
	assert(sched_domains_mutex.lock_count == 1);
	assert(mock_opp_refcount == 0);
	assert(mock_walt_map_calls == 1);

	/* Every single cap state across all 8 CPUs and both SD levels is normalized */
	for (int c = 0; c < 8; c++) {
		unsigned long max_c = mock_cpu_scale[c];
		unsigned long max_f = mock_opps[c].rate_hz / 1000;
		for (int sd = 0; sd <= 1; sd++) {
			struct sched_group_energy *sge = sge_array[c][sd];
			assert(sge != NULL);
			for (unsigned int i = 0; i < sge->nr_cap_states; i++) {
				unsigned long expected = DIV_ROUND_UP(max_c * sge->cap_states[i].frequency, max_f);
				assert(sge->cap_states[i].cap == expected);
				assert(sge->cap_states[i].cap >= 1 && sge->cap_states[i].cap <= SCHED_CAPACITY_SCALE);
			}
			assert(sge->cap_states[sge->nr_cap_states - 1].cap == max_c);
		}
	}
	/* Cluster peers must match identically (satisfies sched_group_energy_equal BUG_ON) */
	for (int c = 1; c < 6; c++) {
		for (int sd = 0; sd <= 1; sd++) {
			assert(sge_array[c][sd]->nr_cap_states == sge_array[0][sd]->nr_cap_states);
			for (unsigned int i = 0; i < sge_array[0][sd]->nr_cap_states; i++) {
				assert(sge_array[c][sd]->cap_states[i].cap == sge_array[0][sd]->cap_states[i].cap);
				assert(sge_array[c][sd]->cap_states[i].power == sge_array[0][sd]->cap_states[i].power);
			}
		}
	}
	for (int sd = 0; sd <= 1; sd++) {
		assert(sge_array[7][sd]->nr_cap_states == sge_array[6][sd]->nr_cap_states);
		for (unsigned int i = 0; i < sge_array[6][sd]->nr_cap_states; i++) {
			assert(sge_array[7][sd]->cap_states[i].cap == sge_array[6][sd]->cap_states[i].cap);
			assert(sge_array[7][sd]->cap_states[i].power == sge_array[6][sd]->cap_states[i].power);
		}
	}
	assert(sge_array[0][SD_LEVEL0]->cap_states[0].cap == DIV_ROUND_UP(645UL * 300000UL, 1804800UL));
	assert(sge_array[6][SD_LEVEL0]->cap_states[0].cap == DIV_ROUND_UP(1024UL * 652800UL, 2208000UL));
	assert(sge_array[6][SD_LEVEL0]->cap_states[11].cap == 1024);
	assert(sge_array[6][SD_LEVEL1]->cap_states[11].cap == 1024);
}

static void test_explicit_freq_prop_and_speedbin_ceil(void)
{
	reset_state();
	mock_nr_cpus = 2;
	struct platform_device pdev = { { 0 } };
	/* Table extends to 2400000 kHz while silicon speedbin max OPP is 2208000 kHz */
	static const u32 pairs[] = { 652800, 110, 2208000, 549, 2323200, 599, 2400000, 632 };
	static const u32 idle_vals[] = { 100, 80, 60, 40 };
	__be32 be_pairs[8], be_idle[4];
	fill_be32_pairs(be_pairs, pairs, 4);
	fill_be32_arr(be_idle, idle_vals, 4);

	struct device_node cost0 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_pairs), be_pairs }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_idle), be_idle } };
	struct device_node cpus[2];
	memset(cpus, 0, sizeof(cpus));
	for (int c = 0; c < 2; c++) {
		cpus[c].has_sched_energy_costs = true;
		cpus[c].has_freq_energy_model = true;
		cpus[c].cost_nodes[0] = &cost0;
		mock_cpu_scale[c] = 1024;
		mock_opps[c].rate_hz = 2208000000UL;
		mock_cpu_nodes[c] = &cpus[c];
	}

	init_sched_energy_costs();
	assert(freq_energy_model == true);
	assert(mock_inferred_info_count == 0);
	assert(sched_energy_probe(&pdev) == 0);
	assert(sge_array[0][0]->cap_states[1].cap == 1024);
	assert(sge_array[0][0]->cap_states[2].cap == 1024);
	assert(sge_array[0][0]->cap_states[3].cap == 1024);
	assert(mock_of_refcount == 0);
	assert(mock_opp_refcount == 0);
}

static void test_capacity_model_boundary_1024_vs_1025(void)
{
	/* Juno-style normalized capacity DTB with exact 1024 max stays capacity-based */
	reset_state();
	mock_nr_cpus = 2;
	struct platform_device pdev = { { 0 } };
	static const u32 cap_little[] = { 235, 33, 446, 93 };
	static const u32 cap_big[] = { 417, 168, 1024, 616 };
	static const u32 idle_vals[] = { 15, 0 };
	__be32 be_l[4], be_b[4], be_idle[2];
	fill_be32_pairs(be_l, cap_little, 2);
	fill_be32_pairs(be_b, cap_big, 2);
	fill_be32_arr(be_idle, idle_vals, 2);

	struct device_node c_l = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_l), be_l }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_idle), be_idle } };
	struct device_node c_b = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_b), be_b }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_idle), be_idle } };
	struct device_node cpus[2];
	memset(cpus, 0, sizeof(cpus));
	cpus[0].has_sched_energy_costs = true; cpus[0].cost_nodes[0] = &c_l; mock_cpu_scale[0] = 446; mock_cpu_nodes[0] = &cpus[0];
	cpus[1].has_sched_energy_costs = true; cpus[1].cost_nodes[0] = &c_b; mock_cpu_scale[1] = 1024; mock_cpu_nodes[1] = &cpus[1];

	/* Probe should NOT touch OPP when freq_energy_model is false */
	mock_opp_ready = false;
	init_sched_energy_costs();
	assert(freq_energy_model == false);
	assert(mock_pr_warn_count == 0);
	assert(sched_energy_probe(&pdev) == 0);
	assert(sge_array[0][0]->cap_states[0].cap == 235);
	assert(sge_array[0][0]->cap_states[1].cap == 446);
	assert(sge_array[0][0]->cap_states[0].frequency == 0);
	assert(sge_array[1][0]->cap_states[1].cap == 1024);

	/* Exact boundary check: 1024 -> false (even when power > 1024!), 1025 -> true */
	u32 boundary_ok[] = { 1024, 2500 };
	u32 boundary_freq[] = { 1025, 50 };
	__be32 b_ok[2], b_fr[2];
	fill_be32_pairs(b_ok, boundary_ok, 1);
	fill_be32_pairs(b_fr, boundary_freq, 1);
	struct property p_ok = { "busy-cost-data", sizeof(b_ok), b_ok };
	struct property p_fr = { "busy-cost-data", sizeof(b_fr), b_fr };
	struct property p_empty = { "busy-cost-data", 0, b_ok };
	struct property p_short = { "busy-cost-data", 4, b_ok };
	struct property p_neg = { "busy-cost-data", -4, b_ok };
	assert(busy_cost_uses_freq(&p_ok) == false);
	assert(busy_cost_uses_freq(&p_fr) == true);
	assert(busy_cost_uses_freq(&p_empty) == false);
	assert(busy_cost_uses_freq(&p_short) == false);
	assert(busy_cost_uses_freq(&p_neg) == false);
	assert(busy_cost_uses_freq(NULL) == false);
}

static void test_mismatched_sd_lengths_and_mixed_cpus(void)
{
	/* SD_LEVEL0 has 3 states while SD_LEVEL1 has 2 states (and CPU0 capacity vs CPU1 freq) */
	reset_state();
	mock_nr_cpus = 2;
	struct platform_device pdev = { { 0 } };
	static const u32 cap_p[] = { 200, 20, 500, 50 };
	static const u32 freq_l0[] = { 500000, 100, 1000000, 200, 2000000, 400 };
	static const u32 freq_l1[] = { 500000, 10, 2000000, 40 };
	static const u32 idle_vals[] = { 10, 5 };
	__be32 be_cap[4], be_f0[6], be_f1[4], be_idle[2];
	fill_be32_pairs(be_cap, cap_p, 2);
	fill_be32_pairs(be_f0, freq_l0, 3);
	fill_be32_pairs(be_f1, freq_l1, 2);
	fill_be32_arr(be_idle, idle_vals, 2);

	struct device_node c0 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_cap), be_cap }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_idle), be_idle } };
	struct device_node c1_l0 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_f0), be_f0 }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_idle), be_idle } };
	struct device_node c1_l1 = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_f1), be_f1 }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_idle), be_idle } };
	struct device_node cpus[2];
	memset(cpus, 0, sizeof(cpus));
	cpus[0].has_sched_energy_costs = true; cpus[0].cost_nodes[0] = &c0;
	cpus[1].has_sched_energy_costs = true; cpus[1].cost_nodes[0] = &c1_l0; cpus[1].cost_nodes[1] = &c1_l1;
	mock_cpu_scale[0] = 500; mock_opps[0].rate_hz = 1800000000UL;
	mock_cpu_scale[1] = 1024; mock_opps[1].rate_hz = 2000000000UL;
	mock_cpu_nodes[0] = &cpus[0];
	mock_cpu_nodes[1] = &cpus[1];

	init_sched_energy_costs();
	assert(freq_energy_model == true);
	assert(sched_energy_probe(&pdev) == 0);
	/* CPU0 capacity-based table untouched */
	assert(sge_array[0][0]->cap_states[0].cap == 200);
	assert(sge_array[0][0]->cap_states[1].cap == 500);
	/* CPU1 SD_LEVEL0 (3 states) and SD_LEVEL1 (2 states) both normalized without OOB */
	assert(sge_array[1][0]->cap_states[0].cap == 256);
	assert(sge_array[1][0]->cap_states[1].cap == 512);
	assert(sge_array[1][0]->cap_states[2].cap == 1024);
	assert(sge_array[1][1]->cap_states[0].cap == 256);
	assert(sge_array[1][1]->cap_states[1].cap == 1024);

	/*
	 * Mixed SD_LEVEL0 (capacity <=1024, mismatched vs cpu_scale) + SD_LEVEL1
	 * (freq >1024) on the same CPU must still validate SD_LEVEL0 via
	 * check_max_cap_vs_cpu_scale().
	 */
	reset_state();
	mock_nr_cpus = 1;
	cpus[0].has_sched_energy_costs = true;
	cpus[0].has_freq_energy_model = false;
	cpus[0].cost_nodes[0] = &c0;    /* max cap 500 */
	cpus[0].cost_nodes[1] = &c1_l1; /* freq > 1024 */
	mock_cpu_scale[0] = 600;        /* intentionally != 500 */
	mock_opps[0].rate_hz = 2000000000UL;
	mock_cpu_nodes[0] = &cpus[0];
	init_sched_energy_costs();
	assert(freq_energy_model == true);
	assert(mock_pr_warn_count == 1);
	mock_expect_sd_lock = true;
	assert(sched_energy_probe(&pdev) == 0);
	mock_expect_sd_lock = false;
	assert(sched_domains_mutex.locked == 0);
	assert(sge_array[0][0]->cap_states[1].cap == 500);
	assert(sge_array[0][1]->cap_states[1].cap == 600);
}

static void test_error_paths_and_cleanup(void)
{
	/* Missing idle-cost on CPU1 after CPU0 succeeded must clean up everything cleanly */
	reset_state();
	mock_nr_cpus = 2;
	struct platform_device pdev = { { 0 } };
	static const u32 pairs[] = { 300000, 34, 1804800, 153 };
	static const u32 idle_vals[] = { 16, 12 };
	__be32 be_p[4], be_i[2];
	fill_be32_pairs(be_p, pairs, 2);
	fill_be32_arr(be_i, idle_vals, 2);

	struct device_node good = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_p), be_p }, .has_idle_cost = true, .idle_cost = { "idle-cost-data", sizeof(be_i), be_i } };
	struct device_node bad_idle = { .has_busy_cost = true, .busy_cost = { "busy-cost-data", sizeof(be_p), be_p }, .has_idle_cost = false };
	struct device_node cpus[2];
	memset(cpus, 0, sizeof(cpus));
	cpus[0].has_sched_energy_costs = true; cpus[0].cost_nodes[0] = &good;
	cpus[1].has_sched_energy_costs = true; cpus[1].cost_nodes[0] = &bad_idle;
	mock_cpu_nodes[0] = &cpus[0];
	mock_cpu_nodes[1] = &cpus[1];

	init_sched_energy_costs();
	assert(sge_ready == false);
	assert(freq_energy_model == false);
	assert(sge_array[0][0] == NULL && sge_array[1][0] == NULL);
	assert(mock_of_refcount == 0);

	/* Zero kHz OPP rate must fail with -EINVAL instead of div-by-zero */
	reset_state();
	mock_nr_cpus = 1;
	cpus[0].has_sched_energy_costs = true; cpus[0].cost_nodes[0] = &good;
	mock_cpu_nodes[0] = &cpus[0];
	mock_cpu_scale[0] = 1024;
	mock_opps[0].rate_hz = 500; /* < 1000 Hz -> 0 kHz */
	init_sched_energy_costs();
	assert(sge_ready == true);
	assert(sched_energy_probe(&pdev) == -EINVAL);
	assert(mock_opp_refcount == 0);

	/* Allocation failure mid-way frees all partial allocations cleanly */
	for (int fail_at = 0; fail_at < 3; fail_at++) {
		reset_state();
		mock_nr_cpus = 1;
		cpus[0].has_sched_energy_costs = true; cpus[0].cost_nodes[0] = &good;
		mock_cpu_nodes[0] = &cpus[0];
		mock_fail_kcalloc_after = fail_at;
		init_sched_energy_costs();
		assert(sge_ready == false);
		assert(freq_energy_model == false);
		assert(sge_array[0][0] == NULL);
		assert(mock_of_refcount == 0);
	}

	/* !energy_aware() returns 0 early */
	reset_state();
	mock_nr_cpus = 1;
	cpus[0].has_sched_energy_costs = true; cpus[0].cost_nodes[0] = &good;
	mock_cpu_nodes[0] = &cpus[0];
	mock_energy_aware = false;
	mock_opp_ready = false;
	init_sched_energy_costs();
	assert(sched_energy_probe(&pdev) == 0);

	reset_state();
}

int main(void)
{
	test_zero_dtb_omitted_freq_energy_model();
	test_explicit_freq_prop_and_speedbin_ceil();
	test_capacity_model_boundary_1024_vs_1025();
	test_mismatched_sd_lengths_and_mixed_cpus();
	test_error_paths_and_cleanup();
	printf("sched/energy extracted-code tests: Zero-DTB auto-detect, explicit prop, 1024/1025 boundary, mismatched SD levels, mixed CPUs, and OOM/DT cleanup passed\n");
	return 0;
}
