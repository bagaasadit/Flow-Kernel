/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Extracted-code host harness for Flow 2.5-rc10 M4a-Hardened F-M1 fix in
 * mm/vmscan.c and include/linux/memcontrol.h.
 *
 * Everything above the TEST HARNESS split marker is compiled strictly with
 * Linux 4.14 gnu89 flags (-Wdeclaration-after-statement -Werror=strict-prototypes
 * -Werror=incompatible-pointer-types -Werror=implicit-int -Werror) before the
 * full ASan+UBSan binary is built and executed.
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int gfp_t;
typedef unsigned long nodemask_t;

#define CONFIG_MEMCG 1
#define CONFIG_LRU_GEN 1
#define CONFIG_COMPACTION 1
#define IS_ENABLED(x) (x)
#define READ_ONCE(x) (*(const volatile __typeof__(x) *)&(x))
#define WRITE_ONCE(x, val) (*(volatile __typeof__(x) *)&(x) = (val))

#define OOM_SCORE_ADJ_MIN (-1000)
#define OOM_SCORE_ADJ_MAX 1000
#define CSS_ONLINE (1U << 0)

#define DEF_PRIORITY 12
#define RECLAIM_PASS1_MIN_PRIORITY (DEF_PRIORITY - 4)
#define RECLAIM_PASS1_MAX_ROUNDS 15
#define SWAP_CLUSTER_MAX 32UL
#define PAGE_ALLOC_COSTLY_ORDER 3

#define GFP_KERNEL 0x10U
#define __GFP_HIGHMEM 0x02U
#define __GFP_HARDWALL 0x04U

#define ALLOCSTALL 1
#define PAGEOUTRUN 2
#define MEMCG_LOW 3

#define max(a, b) ((a) > (b) ? (a) : (b))

enum zone_type {
	ZONE_DMA = 0,
	ZONE_NORMAL = 1,
	MAX_NR_ZONES = 2,
};

enum zone_watermarks {
	WMARK_MIN = 0,
	WMARK_LOW = 1,
	WMARK_HIGH = 2,
	NR_WMARK = 3,
};

struct cgroup_subsys_state {
	unsigned int flags;
};

struct mem_cgroup {
	struct cgroup_subsys_state css;
	short reclaim_oom_adj;
	bool is_root;
	bool is_low;
	const char *name;
	/* Simulation parameters for shrink_node_memcg mock */
	unsigned long lru_pages;
	unsigned long min_ttl_active;
	bool unreclaimable;
	bool skip_all_unscanned;
	unsigned long max_reclaim_per_call;
	/* Telemetry */
	unsigned long shrink_calls;
	unsigned long pass1_shrink_calls;
	unsigned long pass2_shrink_calls;
	unsigned long pages_reclaimed_pass1;
	unsigned long pages_reclaimed_pass2;
};

struct scan_control {
	unsigned long nr_to_reclaim;
	gfp_t gfp_mask;
	int order;
	nodemask_t *nodemask;
	struct mem_cgroup *target_mem_cgroup;
	int priority;
	enum zone_type reclaim_idx;
	unsigned int may_writepage:1;
	unsigned int may_unmap:1;
	unsigned int may_swap:1;
	unsigned int memcg_low_reclaim:1;
	unsigned int memcg_low_skipped:1;
	unsigned int hibernation_mode:1;
	unsigned int compaction_ready:1;
	unsigned int protect_reclaim:1;
	unsigned int protect_has_eligible:1;
	int protect_adj;
	unsigned long nr_scanned;
	unsigned long nr_reclaimed;
};

struct reclaim_state {
	unsigned long reclaimed_slab;
};

struct task_struct {
	struct reclaim_state *reclaim_state;
};

struct pglist_data;

struct zone {
	struct pglist_data *zone_pgdat;
	unsigned long watermark[NR_WMARK];
	unsigned long free_pages;
	bool managed;
	int high_order_ok_max;
};

typedef struct pglist_data {
	int node_id;
	struct zone node_zones[MAX_NR_ZONES];
	int kswapd_order;
	int kswapd_failures;
	int pfmemalloc_wait;
} pg_data_t;

struct mem_cgroup_reclaim_cookie {
	pg_data_t *pgdat;
	int priority;
};

struct zoneref {
	struct zone *zone;
};

struct zonelist {
	struct zoneref _zonerefs[MAX_NR_ZONES + 1];
};

#define for_each_zone_zonelist_nodemask(zone, z, zlist, highidx, nodemask) \
	for ((z) = (zlist)->_zonerefs, (zone) = (z)->zone; \
	     (zone) != NULL; \
	     (z)++, (zone) = (z)->zone)

/* Global kernel state mocks */
static int sysctl_reclaim_protect_adj = 900;
static int laptop_mode;
static int buffer_heads_over_limit;
static bool mock_memcg_disabled;
static bool mock_lru_gen_enabled = true;
static struct task_struct mock_current_task;
static struct task_struct *current = &mock_current_task;

/* Harness hooks & counters */
#define MAX_MOCK_MEMCGS 16
static struct mem_cgroup mock_memcgs[MAX_MOCK_MEMCGS];
static int mock_memcg_count;

struct harness_stats {
	int allocstall_count;
	int delayacct_start_count;
	int delayacct_end_count;
	int vmpressure_prio_count;
	int vmpressure_count;
	int soft_limit_calls;
	int global_slab_calls;
	int global_slab_pass1_calls;
	int global_slab_pass2_calls;
	int memcg_slab_calls;
	int memcg_slab_pass1_calls;
	int shrink_node_calls;
	int shrink_node_pass1_calls;
	int shrink_node_pass2_calls;
	int cookie_null_walks;
	int cookie_shared_walks;
	int age_calls;
	int age_pass1_calls;
	int age_pass2_calls;
	int snapshot_refaults_calls;
	int psi_enter_count;
	int psi_leave_count;
	int wake_pfmemalloc_count;
	int pageoutrun_count;
	int memcg_low_events;
	int prio_history[64];
	int prio_history_len;
	int pass1_history[64];
	int pass2_entry_memcg_low_skipped;
};

static struct harness_stats stats;
static unsigned long mock_slab_reclaim_per_call;
static unsigned long mock_slab_free_pages_per_call;
static bool mock_freeze_after_round;
static int mock_freeze_round_target;
static bool mock_compaction_ready_val;
static void (*mock_after_shrink_hook)(pg_data_t *pgdat, struct scan_control *sc, int call_idx);

static inline bool mem_cgroup_disabled(void)
{
	return mock_memcg_disabled;
}

static inline bool mem_cgroup_is_root(struct mem_cgroup *memcg)
{
	return !memcg || memcg->is_root;
}

static inline bool mem_cgroup_online(struct mem_cgroup *memcg)
{
	if (mem_cgroup_disabled())
		return true;
	return !!(memcg->css.flags & CSS_ONLINE);
}

static inline bool global_reclaim(struct scan_control *sc)
{
	return !sc->target_mem_cgroup;
}

static inline bool lru_gen_enabled(void)
{
	return mock_lru_gen_enabled;
}

/* EXTRACT_MEMCONTROL mem_cgroup_reclaim_adj */

/* EXTRACT_MEMCONTROL mem_cgroup_is_reclaim_protected */

/* EXTRACT_VMSCAN should_use_reclaim_protect */

/* EXTRACT_VMSCAN memcg_reclaim_protected */

/* EXTRACT_VMSCAN reclaim_pass1_memcg_eligible */

static struct mem_cgroup *mem_cgroup_iter(struct mem_cgroup *root,
					  struct mem_cgroup *prev,
					  struct mem_cgroup_reclaim_cookie *cookie)
{
	int i;

	if (!prev) {
		if (!cookie)
			stats.cookie_null_walks++;
		else
			stats.cookie_shared_walks++;
		return mock_memcg_count > 0 ? &mock_memcgs[0] : NULL;
	}
	for (i = 0; i < mock_memcg_count; i++) {
		if (&mock_memcgs[i] == prev)
			return (i + 1 < mock_memcg_count) ? &mock_memcgs[i + 1] : NULL;
	}
	return NULL;
}

static void mem_cgroup_iter_break(struct mem_cgroup *root,
				  struct mem_cgroup *prev)
{
	(void)root;
	(void)prev;
}

static bool mem_cgroup_low(struct mem_cgroup *root, struct mem_cgroup *memcg)
{
	(void)root;
	return memcg ? memcg->is_low : false;
}

static void memcg_memory_event(struct mem_cgroup *memcg, int ev)
{
	(void)memcg;
	if (ev == MEMCG_LOW)
		stats.memcg_low_events++;
}

static void shrink_node_memcg(pg_data_t *pgdat, struct mem_cgroup *memcg,
			      struct scan_control *sc, unsigned long *lru_pages)
{
	unsigned long eligible = memcg->lru_pages;
	unsigned long nr_to_scan;
	unsigned long reclaimed = 0;

	memcg->shrink_calls++;
	if (sc->protect_reclaim)
		memcg->pass1_shrink_calls++;
	else
		memcg->pass2_shrink_calls++;

	*lru_pages = eligible;

	/* Model MGLRU get_nr_to_scan() shift threshold + min_ttl_ms */
	if (eligible >> sc->priority == 0)
		return;

	if (lru_gen_enabled() && memcg->min_ttl_active && sc->priority > DEF_PRIORITY - 3)
		return;

	nr_to_scan = ((eligible >> sc->priority) + SWAP_CLUSTER_MAX - 1) &
		     ~(SWAP_CLUSTER_MAX - 1);

	if (memcg->skip_all_unscanned)
		return;

	sc->nr_scanned += nr_to_scan;

	if (memcg->unreclaimable)
		return;

	reclaimed = nr_to_scan;
	if (memcg->max_reclaim_per_call && reclaimed > memcg->max_reclaim_per_call)
		reclaimed = memcg->max_reclaim_per_call;
	if (reclaimed > memcg->lru_pages)
		reclaimed = memcg->lru_pages;

	memcg->lru_pages -= reclaimed;
	sc->nr_reclaimed += reclaimed;
	pgdat->node_zones[ZONE_NORMAL].free_pages += reclaimed;
	if (sc->protect_reclaim)
		memcg->pages_reclaimed_pass1 += reclaimed;
	else
		memcg->pages_reclaimed_pass2 += reclaimed;
	*lru_pages = memcg->lru_pages;
}

static unsigned long shrink_slab(gfp_t gfp_mask, int nid,
				 struct mem_cgroup *memcg, int priority)
{
	(void)gfp_mask;
	(void)nid;
	(void)priority;
	if (!memcg) {
		stats.global_slab_calls++;
		if (stats.shrink_node_calls > 0 &&
		    stats.pass1_history[stats.shrink_node_calls - 1])
			stats.global_slab_pass1_calls++;
		else
			stats.global_slab_pass2_calls++;
		if (current->reclaim_state)
			current->reclaim_state->reclaimed_slab += mock_slab_reclaim_per_call;
		return mock_slab_reclaim_per_call;
	}
	stats.memcg_slab_calls++;
	if (stats.shrink_node_calls > 0 &&
	    stats.pass1_history[stats.shrink_node_calls - 1])
		stats.memcg_slab_pass1_calls++;
	return 0;
}

static void vmpressure(gfp_t gfp_mask, struct mem_cgroup *memcg, bool tree,
		       unsigned long scanned, unsigned long reclaimed, int order)
{
	(void)gfp_mask;
	(void)memcg;
	(void)tree;
	(void)scanned;
	(void)reclaimed;
	(void)order;
	stats.vmpressure_count++;
}

static void vmpressure_prio(gfp_t gfp_mask, struct mem_cgroup *memcg,
			    int prio, int order)
{
	(void)gfp_mask;
	(void)memcg;
	(void)prio;
	(void)order;
	stats.vmpressure_prio_count++;
}

static bool should_continue_reclaim(pg_data_t *pgdat, unsigned long nr_reclaimed,
				    unsigned long nr_scanned, struct scan_control *sc)
{
	(void)nr_reclaimed;
	(void)nr_scanned;
	if (stats.shrink_node_calls < 64) {
		stats.prio_history[stats.prio_history_len++] = sc->priority;
	}
	if (mock_slab_free_pages_per_call && global_reclaim(sc))
		pgdat->node_zones[ZONE_NORMAL].free_pages += mock_slab_free_pages_per_call;
	if (mock_after_shrink_hook)
		mock_after_shrink_hook(pgdat, sc, stats.shrink_node_calls);
	return false;
}

static bool cpuset_zone_allowed(struct zone *zone, gfp_t gfp_mask)
{
	(void)zone;
	(void)gfp_mask;
	return true;
}

static bool compaction_ready(struct zone *zone, struct scan_control *sc)
{
	(void)zone;
	(void)sc;
	return mock_compaction_ready_val;
}

static enum zone_type gfp_zone(gfp_t flags)
{
	(void)flags;
	return ZONE_NORMAL;
}

static unsigned long mem_cgroup_soft_limit_reclaim(pg_data_t *pgdat, int order,
						   gfp_t gfp_mask,
						   unsigned long *total_scanned)
{
	(void)pgdat;
	(void)order;
	(void)gfp_mask;
	stats.soft_limit_calls++;
	*total_scanned = 0;
	return 0;
}

static void snapshot_refaults(struct mem_cgroup *root_memcg, pg_data_t *pgdat)
{
	(void)root_memcg;
	(void)pgdat;
	stats.snapshot_refaults_calls++;
}

static void delayacct_freepages_start(void)
{
	stats.delayacct_start_count++;
}

static void delayacct_freepages_end(void)
{
	stats.delayacct_end_count++;
}

static void __count_zid_vm_events(int item, enum zone_type zid, long delta)
{
	(void)zid;
	if (item == ALLOCSTALL)
		stats.allocstall_count += (int)delta;
}

static void count_vm_event(int item)
{
	if (item == PAGEOUTRUN)
		stats.pageoutrun_count++;
}

static bool managed_zone(struct zone *zone)
{
	return zone->managed;
}

static unsigned long high_wmark_pages(struct zone *zone)
{
	return zone->watermark[WMARK_HIGH];
}

static bool zone_watermark_ok_safe(struct zone *z, unsigned int order,
				   unsigned long mark, int classzone_idx)
{
	(void)classzone_idx;
	if (z->free_pages < mark)
		return false;
	if (order > 0 && (int)order > z->high_order_ok_max)
		return false;
	return true;
}

static unsigned long compact_gap(unsigned int order)
{
	return 2UL << order;
}

static void psi_memstall_enter(unsigned long *flags)
{
	*flags = 0;
	stats.psi_enter_count++;
}

static void psi_memstall_leave(unsigned long *flags)
{
	(void)flags;
	stats.psi_leave_count++;
}

static void age_active_anon(pg_data_t *pgdat, struct scan_control *sc)
{
	(void)pgdat;
	stats.age_calls++;
	if (sc->protect_reclaim)
		stats.age_pass1_calls++;
	else
		stats.age_pass2_calls++;
}

static bool waitqueue_active(int *wq)
{
	return *wq != 0;
}

static bool allow_direct_reclaim(pg_data_t *pgdat)
{
	return pgdat->node_zones[ZONE_NORMAL].free_pages >=
	       pgdat->node_zones[ZONE_NORMAL].watermark[WMARK_LOW];
}

static void wake_up_all(int *wq)
{
	*wq = 0;
	stats.wake_pfmemalloc_count++;
}

static bool try_to_freeze(void)
{
	if (mock_freeze_after_round && stats.shrink_node_calls >= mock_freeze_round_target)
		return true;
	return false;
}

static bool kthread_should_stop(void)
{
	return false;
}

/* Wrapper hook to record Pass 1 vs Pass 2 invocation count around real shrink_node */
static bool real_shrink_node(pg_data_t *pgdat, struct scan_control *sc);

static bool shrink_node_tracked(pg_data_t *pgdat, struct scan_control *sc)
{
	if (stats.shrink_node_calls < 64)
		stats.pass1_history[stats.shrink_node_calls] = sc->protect_reclaim ? 1 : 0;
	stats.shrink_node_calls++;
	if (sc->protect_reclaim) {
		stats.shrink_node_pass1_calls++;
	} else {
		if (stats.shrink_node_pass2_calls == 0)
			stats.pass2_entry_memcg_low_skipped = sc->memcg_low_skipped;
		stats.shrink_node_pass2_calls++;
	}
	return real_shrink_node(pgdat, sc);
}

#define shrink_node real_shrink_node
/* EXTRACT_VMSCAN shrink_node */
#undef shrink_node

#define shrink_node shrink_node_tracked
/* EXTRACT_VMSCAN shrink_zones */

/* EXTRACT_VMSCAN do_try_to_free_pages */

/* EXTRACT_VMSCAN pgdat_wmark_ok */

/* EXTRACT_VMSCAN pgdat_balanced */

/* EXTRACT_VMSCAN kswapd_shrink_node */

/* EXTRACT_VMSCAN balance_pgdat */
#undef shrink_node

/* TEST HARNESS (split marker for gnu89 compilation check) */

static pg_data_t test_pgdat;
static struct zonelist test_zonelist;
static struct reclaim_state test_reclaim_state;

static void reset_env(unsigned long free_pages)
{
	memset(&stats, 0, sizeof(stats));
	memset(mock_memcgs, 0, sizeof(mock_memcgs));
	mock_memcg_count = 0;
	memset(&test_pgdat, 0, sizeof(test_pgdat));
	memset(&test_zonelist, 0, sizeof(test_zonelist));
	memset(&test_reclaim_state, 0, sizeof(test_reclaim_state));

	sysctl_reclaim_protect_adj = 900;
	laptop_mode = 0;
	buffer_heads_over_limit = 0;
	mock_memcg_disabled = false;
	mock_lru_gen_enabled = true;
	mock_slab_reclaim_per_call = 0;
	mock_slab_free_pages_per_call = 0;
	mock_freeze_after_round = false;
	mock_freeze_round_target = 0;
	mock_compaction_ready_val = false;
	mock_after_shrink_hook = NULL;

	test_pgdat.node_id = 0;
	test_pgdat.node_zones[ZONE_DMA].zone_pgdat = &test_pgdat;
	test_pgdat.node_zones[ZONE_DMA].managed = false;
	test_pgdat.node_zones[ZONE_NORMAL].zone_pgdat = &test_pgdat;
	test_pgdat.node_zones[ZONE_NORMAL].managed = true;
	test_pgdat.node_zones[ZONE_NORMAL].watermark[WMARK_MIN] = 4500;
	test_pgdat.node_zones[ZONE_NORMAL].watermark[WMARK_LOW] = 7200;
	test_pgdat.node_zones[ZONE_NORMAL].watermark[WMARK_HIGH] = 25600;
	test_pgdat.node_zones[ZONE_NORMAL].free_pages = free_pages;
	test_pgdat.node_zones[ZONE_NORMAL].high_order_ok_max = 0;

	test_zonelist._zonerefs[0].zone = &test_pgdat.node_zones[ZONE_NORMAL];
	test_zonelist._zonerefs[1].zone = NULL;

	current->reclaim_state = &test_reclaim_state;
}

static struct mem_cgroup *add_memcg(const char *name, bool is_root, bool online,
				    short adj, unsigned long lru_pages)
{
	struct mem_cgroup *m;

	assert(mock_memcg_count < MAX_MOCK_MEMCGS);
	m = &mock_memcgs[mock_memcg_count++];
	memset(m, 0, sizeof(*m));
	m->name = name;
	m->is_root = is_root;
	m->css.flags = online ? CSS_ONLINE : 0;
	m->reclaim_oom_adj = adj;
	m->lru_pages = lru_pages;
	return m;
}

static void test_memcg_adj_semantics(void)
{
	struct mem_cgroup *root, *sysui, *fg, *cached, *empty_uid, *offline;

	reset_env(15000);
	root = add_memcg("root", true, true, 1000, 10000);
	sysui = add_memcg("sysui", false, true, -800, 10000);
	fg = add_memcg("fg", false, true, 0, 10000);
	cached = add_memcg("cached", false, true, 900, 10000);
	empty_uid = add_memcg("uid_10123", false, true, OOM_SCORE_ADJ_MAX, 500);
	offline = add_memcg("zombie", false, false, 0, 500);

	assert(mem_cgroup_reclaim_adj(root) == OOM_SCORE_ADJ_MIN);
	assert(mem_cgroup_is_reclaim_protected(root, 900));
	assert(mem_cgroup_is_reclaim_protected(sysui, 900));
	assert(mem_cgroup_is_reclaim_protected(fg, 900));
	assert(!mem_cgroup_is_reclaim_protected(cached, 900));
	assert(!mem_cgroup_is_reclaim_protected(empty_uid, 900));
	assert(mem_cgroup_reclaim_adj(offline) == OOM_SCORE_ADJ_MAX);
	assert(!mem_cgroup_is_reclaim_protected(offline, 900));
	assert(!mem_cgroup_is_reclaim_protected(fg, 0));
}

static void test_direct_reclaim_bypasses_pass1(void)
{
	struct mem_cgroup *sysui, *cached;
	struct scan_control sc;
	unsigned long reclaimed;

	/*
	 * F-M1 #1: Direct reclaim must NEVER enter Pass 1, must run vmpressure,
	 * soft_limit, per-memcg and global shrink_slab immediately, must use
	 * shared &reclaim cookie (not lockstep NULL), and must never reset
	 * sc->priority (no double lru_gen_min_ttl_ms penalty).
	 */
	reset_env(5000);
	sysui = add_memcg("sysui", false, true, -800, 8192);
	sysui->min_ttl_active = 1;
	cached = add_memcg("cached", false, true, 900, 200);
	cached->unreclaimable = true;

	memset(&sc, 0, sizeof(sc));
	sc.nr_to_reclaim = SWAP_CLUSTER_MAX;
	sc.gfp_mask = GFP_KERNEL;
	sc.reclaim_idx = ZONE_NORMAL;
	sc.order = 0;
	sc.priority = DEF_PRIORITY;
	sc.may_writepage = 1;
	sc.may_unmap = 1;
	sc.may_swap = 1;

	reclaimed = do_try_to_free_pages(&test_zonelist, &sc);
	assert(reclaimed >= SWAP_CLUSTER_MAX);
	assert(sc.protect_reclaim == 0);
	assert(stats.shrink_node_pass1_calls == 0);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(stats.cookie_null_walks == 0);
	assert(stats.cookie_shared_walks == stats.shrink_node_calls);
	assert(stats.allocstall_count == 1);
	assert(stats.delayacct_start_count == 1);
	assert(stats.delayacct_end_count == 1);
	assert(stats.vmpressure_prio_count == stats.shrink_node_calls);
	assert(stats.soft_limit_calls == stats.shrink_node_calls);
	assert(stats.global_slab_calls == stats.shrink_node_calls);
	assert(stats.memcg_slab_calls > 0);
	assert(stats.vmpressure_count > 0);
	/* Monotonic priority descent 12 -> 11 -> 10 -> 9 (single TTL pass, zero reset) */
	assert(stats.prio_history_len == 4);
	assert(stats.prio_history[0] == 12);
	assert(stats.prio_history[1] == 11);
	assert(stats.prio_history[2] == 10);
	assert(stats.prio_history[3] == 9);
	assert(sysui->pages_reclaimed_pass2 >= SWAP_CLUSTER_MAX);
}

static void test_direct_reclaim_memcg_low_retry(void)
{
	struct mem_cgroup *low_cg;
	struct scan_control sc;
	unsigned long reclaimed;

	reset_env(5000);
	low_cg = add_memcg("low_protected", false, true, 0, 8192);
	low_cg->is_low = true;

	memset(&sc, 0, sizeof(sc));
	sc.nr_to_reclaim = SWAP_CLUSTER_MAX;
	sc.gfp_mask = GFP_KERNEL;
	sc.reclaim_idx = ZONE_NORMAL;
	sc.priority = DEF_PRIORITY;
	sc.may_writepage = 1;
	sc.may_unmap = 1;
	sc.may_swap = 1;

	reclaimed = do_try_to_free_pages(&test_zonelist, &sc);
	assert(reclaimed >= SWAP_CLUSTER_MAX);
	assert(stats.memcg_low_events > 0);
	assert(stats.delayacct_start_count == stats.delayacct_end_count);
	assert(stats.shrink_node_pass1_calls == 0);
}

static void test_pass1_global_slab_enabled_and_balances_without_ui_eviction(void)
{
	struct mem_cgroup *sysui;
	int ret_order;

	/*
	 * F-M1 #2: Global shrink_slab(..., NULL, ...) MUST run during Pass 1
	 * so ION/KGSL/binder/zsmalloc/SReclaimable are reclaimed immediately.
	 * If global slab alone balances WMARK_HIGH, Pass 2 exits via
	 * pgdat_balanced() with ZERO protected-memcg evictions.
	 */
	reset_env(20000);
	sysui = add_memcg("sysui", false, true, -800, 16384);
	/* No cached memcgs at all; global slab frees 6000 pages (exceeds 25600 high) */
	mock_slab_reclaim_per_call = 6000;
	mock_slab_free_pages_per_call = 6000;

	ret_order = balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(ret_order == 0);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(stats.global_slab_pass1_calls == 1);
	assert(stats.memcg_slab_pass1_calls == 0);
	assert(stats.vmpressure_count == 0);
	assert(stats.cookie_null_walks == 1);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(test_reclaim_state.reclaimed_slab == 0);
}

static void test_wmark_low_bailout_at_entry(void)
{
	struct mem_cgroup *sysui, *cached;

	/*
	 * F-M1 #3a: When free_pages < WMARK_LOW (7200), balance_pgdat() must
	 * immediately bail out of Pass 1 with ZERO Pass-1 scans even if cached
	 * apps have plenty of pages.
	 */
	reset_env(7199);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached", false, true, 900, 32768);

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 0);
	assert(stats.age_pass1_calls == 0);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(stats.cookie_null_walks == 0);
	assert(stats.cookie_shared_walks == stats.shrink_node_pass2_calls);
	assert(sysui->pages_reclaimed_pass2 > 0);
	assert(cached->pages_reclaimed_pass2 > 0);
}

static void hook_drop_below_wmark_low_after_r1(pg_data_t *pgdat,
					       struct scan_control *sc,
					       int call_idx)
{
	(void)sc;
	if (call_idx == 1)
		pgdat->node_zones[ZONE_NORMAL].free_pages = 6000; /* < WMARK_LOW (7200) */
}

static void test_wmark_low_bailout_mid_pass1(void)
{
	struct mem_cgroup *sysui, *cached;

	/*
	 * F-M1 #3b: Starts above WMARK_LOW (15000), runs 1 Pass-1 round, then a
	 * burst plunges free_pages below WMARK_LOW -> Round 2 immediately bails
	 * to Pass 2 with no second Pass-1 scan.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached", false, true, 900, 16384);
	cached->max_reclaim_per_call = 64;
	mock_after_shrink_hook = hook_drop_below_wmark_low_after_r1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);
}

static void test_wmark_low_exact_boundary_stays_pass1(void)
{
	struct mem_cgroup *sysui, *cached;

	/* Free pages == WMARK_LOW (7200) is still at-or-above WMARK_LOW -> Pass 1 runs */
	reset_env(7200);
	sysui = add_memcg("sysui", false, true, -800, 16384);
	cached = add_memcg("cached", false, true, 900, 524288);

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls > 0);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);
}

static void test_pgdat_wmark_ok_empty_zone_guard(void)
{
	reset_env(0);
	test_pgdat.node_zones[ZONE_DMA].managed = false;
	test_pgdat.node_zones[ZONE_NORMAL].managed = false;
	assert(pgdat_wmark_ok(&test_pgdat, 0, ZONE_NORMAL, WMARK_LOW));
	assert(pgdat_balanced(&test_pgdat, 0, ZONE_NORMAL));
}

static void test_costly_order_entry_and_mid_pass1_bailout(void)
{
	struct mem_cgroup *sysui, *cached;

	/* F-M1 #3e: Costly order (> PAGE_ALLOC_COSTLY_ORDER, e.g. Camera order-4) bails pre-shrink */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached", false, true, 900, 32768);

	balance_pgdat(&test_pgdat, PAGE_ALLOC_COSTLY_ORDER + 1, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 0);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass2 > 0);
	assert(cached->pages_reclaimed_pass1 == 0);
}

static void hook_raise_kswapd_order_after_r1(pg_data_t *pgdat,
					     struct scan_control *sc,
					     int call_idx)
{
	(void)sc;
	if (call_idx == 1)
		WRITE_ONCE(pgdat->kswapd_order, PAGE_ALLOC_COSTLY_ORDER + 1);
}

static void test_mid_pass1_kswapd_order_bailout(void)
{
	struct mem_cgroup *sysui, *cached;

	/* F-M1 #3f: Mid-Pass-1 wakeup raising pgdat->kswapd_order > 3 bails before Round 2 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached", false, true, 900, 16384);
	cached->max_reclaim_per_call = 64;
	mock_after_shrink_hook = hook_raise_kswapd_order_after_r1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);
}

static void test_order_1_to_3_post_shrink_bail_vs_t4_clear(void)
{
	struct mem_cgroup *sysui, *cached;
	int ret_order;

	/*
	 * F-M1 #3g: order=2 (compact_gap=8) fails to reclaim >= 8 pages in Pass-1
	 * Round 1 -> sc.order stays 2 > 0 -> post-shrink bails after exactly 1
	 * Pass-1 round even when protect_has_eligible would have stayed 1.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached", false, true, 900, 2048); /* < 4096 so prio-12 yields 0 */

	balance_pgdat(&test_pgdat, 2, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);

	/*
	 * F-M1 #3h: Benign T4 order=3 (skb_page_frag_refill, compact_gap=16)
	 * reclaims >= 16 pages in Pass-1 Round 1 -> kswapd_shrink_node() clears
	 * sc.order=0 -> stays in Pass 1 and keeps SystemUI 100% protected.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached", false, true, 900, 524288);

	ret_order = balance_pgdat(&test_pgdat, 3, ZONE_NORMAL);
	assert(ret_order == 0);
	assert(stats.shrink_node_pass1_calls > 0);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);
}

static void test_protect_has_eligible_fixes_empty_parent_and_slab_spin(void)
{
	struct mem_cgroup *sysui, *empty_parent;

	/*
	 * F-M1 #4a: Empty/parent uid_* memcg with 5000 unreclaimable pages
	 * scanned in Round 1 (prio 12) yields 0 -> protect_has_eligible == 0 ->
	 * exits Pass 1 after 1 round!
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	empty_parent = add_memcg("uid_10123", false, true, OOM_SCORE_ADJ_MAX, 5000);
	empty_parent->unreclaimable = true;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);

	/*
	 * F-M1 #4b: Empty/parent uid_* memcg with 300 unreclaimable pages
	 * (between 256 and 511) PLUS global shrink_slab freeing 64 pages/round
	 * (>= SWAP_CLUSTER_MAX!). Old code pinned protect_has_eligible=1 and
	 * spun all the way to RECLAIM_PASS1_MAX_ROUNDS=15. With the fix, at
	 * prio 8 (round 5) reclaimed_memcg == 0 clears protect_has_eligible ->
	 * breaks at round 5, NEVER repeating prio 8!
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	empty_parent = add_memcg("uid_10124", false, true, OOM_SCORE_ADJ_MAX, 300);
	empty_parent->unreclaimable = true;
	mock_slab_reclaim_per_call = 64;
	mock_slab_free_pages_per_call = 64;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 5); /* prio 12,11,10,9,8 -> immediate exit */
	assert(stats.shrink_node_pass1_calls < RECLAIM_PASS1_MAX_ROUNDS);
	assert(stats.global_slab_pass1_calls == 5);
	assert(stats.shrink_node_pass2_calls > 0);

	/*
	 * F-M1 #4c: Empty/parent uid_* memcg with < 256 pages yields 0 ->
	 * exits Pass 1 after exactly 1 round even when global slab frees 64 pages.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	empty_parent = add_memcg("uid_10125", false, true, OOM_SCORE_ADJ_MAX, 255);
	empty_parent->unreclaimable = true;
	mock_slab_reclaim_per_call = 64;
	mock_slab_free_pages_per_call = 64;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
}

static void test_protect_has_eligible_preserves_ttl_and_small_cached_apps(void)
{
	struct mem_cgroup *sysui, *cached, *skipped;
	int i;

	/*
	 * F-M1 #4d: Healthy cached app blocked by lru_gen_min_ttl_ms
	 * at prio 12..10 MUST stay eligible until prio 9 (DEF_PRIORITY - 3)
	 * where TTL lifts, then balance node with ZERO UI eviction!
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached_fresh", false, true, 900, 524288);
	cached->min_ttl_active = 1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls >= 4);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);

	/*
	 * F-M1 #4e: Unreclaimable memcg with 5000 pages whose pages are all
	 * skipped without incrementing nr_scanned stops at prio 9 (4 rounds),
	 * never wasting prio 8.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	skipped = add_memcg("uid_skipped", false, true, OOM_SCORE_ADJ_MAX, 5000);
	skipped->skip_all_unscanned = true;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 4); /* prio 12,11,10,9 -> stops at prio 9 */
	assert(stats.shrink_node_pass2_calls > 0);

	/*
	 * F-M1 #4f: With legacy LRU (!lru_gen_enabled()), a 5000-page skipped
	 * memcg does not wait for MGLRU TTL and exits Pass 1 after 1 round.
	 */
	reset_env(15000);
	mock_lru_gen_enabled = false;
	sysui = add_memcg("sysui", false, true, -800, 32768);
	skipped = add_memcg("uid_skipped_legacy", false, true, OOM_SCORE_ADJ_MAX, 5000);
	skipped->skip_all_unscanned = true;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);

	/*
	 * F-M1 #4g: Five small cached apps each with 10 MB (2560 pages < 4096)
	 * yield 0 at prio 12, stay eligible, wake up at prio 11..8, and balance
	 * the node without touching SystemUI.
	 */
	reset_env(24000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	for (i = 0; i < 5; i++)
		add_memcg("small_cached", false, true, 900, 2560);

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls >= 2);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
}

static void test_pass1_resets_memcg_low_skipped_on_pass2(void)
{
	struct mem_cgroup *sysui, *low_cached;

	/*
	 * Pass 1 skips a memory.low cached memcg (setting sc.memcg_low_skipped=1)
	 * and yields nothing eligible; Pass 1 -> Pass 2 transition must clear
	 * sc.memcg_low_skipped=0 before Pass 2 begins shrinking.
	 */
	reset_env(15000);
	stats.pass2_entry_memcg_low_skipped = -1;
	sysui = add_memcg("sysui", false, true, -800, 524288);
	low_cached = add_memcg("cached_low", false, true, 900, 32768);
	low_cached->is_low = true;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(stats.pass2_entry_memcg_low_skipped == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);
}

static void test_pass1_round_cap_sysctl_disable_and_freeze(void)
{
	struct mem_cgroup *sysui, *cached;

	/*
	 * F-M1 #4i: Healthy cached app trickling 40 pages/round (>= 32) drains
	 * in Pass 1 up to RECLAIM_PASS1_MAX_ROUNDS (15), then falls back to Pass 2.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 65536);
	cached = add_memcg("cached_slow", false, true, 900, 65536);
	cached->max_reclaim_per_call = 40;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == RECLAIM_PASS1_MAX_ROUNDS);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);

	/*
	 * F-M1 #4h: Trickle of 1 page/round (< SWAP_CLUSTER_MAX) even when
	 * nr_scanned >= nr_to_reclaim must decrement priority 12->11->10->9->8
	 * and break at prio 8 (5 rounds), never stalling at prio 12 for 15 rounds.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 65536);
	cached = add_memcg("cached_trickle", false, true, 900, 200000);
	cached->max_reclaim_per_call = 1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 5); /* prio 12,11,10,9,8 -> <32 breaks */
	assert(stats.shrink_node_pass2_calls > 0);

	/* F-M1 #4k: sysctl_reclaim_protect_adj = 0 restores exact stock reclaim */
	reset_env(15000);
	sysctl_reclaim_protect_adj = 0;
	sysui = add_memcg("sysui", false, true, -800, 65536);
	cached = add_memcg("cached", false, true, 900, 65536);

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 0);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass2 > 0);

	/* F-M1 #4l: try_to_freeze() during Pass 1 exits directly to out (no Pass 2) */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 65536);
	cached = add_memcg("cached", false, true, 900, 65536);
	cached->max_reclaim_per_call = 64;
	mock_freeze_after_round = true;
	mock_freeze_round_target = 1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(stats.psi_enter_count == 1);
	assert(stats.psi_leave_count == 1);
	assert(stats.snapshot_refaults_calls == 1);
}

static void test_reclaim_pass1_memcg_eligible_boundaries(void)
{
	struct scan_control sc;

	memset(&sc, 0, sizeof(sc));
	sc.protect_reclaim = 1;
	mock_lru_gen_enabled = true;

	/* Reclaimed > 0 always eligible regardless of lru_pages/priority */
	sc.priority = RECLAIM_PASS1_MIN_PRIORITY;
	assert(reclaim_pass1_memcg_eligible(&sc, 0, 1, 32));
	assert(reclaim_pass1_memcg_eligible(&sc, 100, 1, 0));

	/* At RECLAIM_PASS1_MIN_PRIORITY (8), reclaimed == 0 is NEVER eligible */
	assert(!reclaim_pass1_memcg_eligible(&sc, 100000, 0, 0));
	assert(!reclaim_pass1_memcg_eligible(&sc, 300, 0, 0));
	assert(!reclaim_pass1_memcg_eligible(&sc, 300, 0, 32));

	/* Below 256 pages with reclaimed == 0 is NEVER eligible at any priority */
	sc.priority = DEF_PRIORITY;
	assert(!reclaim_pass1_memcg_eligible(&sc, 255, 0, 0));

	/* Scanned > 0 with reclaimed == 0 is NEVER eligible at any priority */
	assert(!reclaim_pass1_memcg_eligible(&sc, 256, 0, 1));
	assert(!reclaim_pass1_memcg_eligible(&sc, 10000, 0, 32));

	/* Shift threshold boundaries */
	assert(reclaim_pass1_memcg_eligible(&sc, 256, 0, 0));
	assert(reclaim_pass1_memcg_eligible(&sc, 4095, 0, 0));
	/* At prio 12 (> DEF_PRIORITY - 3) with MGLRU enabled, >= 4096 waits for TTL */
	assert(reclaim_pass1_memcg_eligible(&sc, 4096, 0, 0));

	/* At prio 9 (== DEF_PRIORITY - 3), TTL is off: <512 stays eligible, >=512 stops */
	sc.priority = DEF_PRIORITY - 3;
	assert(reclaim_pass1_memcg_eligible(&sc, 511, 0, 0));
	assert(!reclaim_pass1_memcg_eligible(&sc, 512, 0, 0));

	/* Legacy LRU (!lru_gen_enabled): >= (1UL << priority) stops even at prio 12 */
	mock_lru_gen_enabled = false;
	sc.priority = DEF_PRIORITY;
	assert(reclaim_pass1_memcg_eligible(&sc, 4095, 0, 0));
	assert(!reclaim_pass1_memcg_eligible(&sc, 4096, 0, 0));
}

int main(void)
{
	test_memcg_adj_semantics();
	test_reclaim_pass1_memcg_eligible_boundaries();
	test_direct_reclaim_bypasses_pass1();
	test_direct_reclaim_memcg_low_retry();
	test_pass1_global_slab_enabled_and_balances_without_ui_eviction();
	test_wmark_low_bailout_at_entry();
	test_wmark_low_bailout_mid_pass1();
	test_wmark_low_exact_boundary_stays_pass1();
	test_pgdat_wmark_ok_empty_zone_guard();
	test_costly_order_entry_and_mid_pass1_bailout();
	test_mid_pass1_kswapd_order_bailout();
	test_order_1_to_3_post_shrink_bail_vs_t4_clear();
	test_protect_has_eligible_fixes_empty_parent_and_slab_spin();
	test_protect_has_eligible_preserves_ttl_and_small_cached_apps();
	test_pass1_resets_memcg_low_skipped_on_pass2();
	test_pass1_round_cap_sysctl_disable_and_freeze();

	printf("mm/vmscan M4a-Hardened F-M1 extracted-code tests: direct-reclaim bypass, Pass-1 global shrink_slab, WMARK_LOW + order bail-out, and protect_has_eligible passed\n");
	return 0;
}
