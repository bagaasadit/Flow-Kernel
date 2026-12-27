/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Extracted-code host harness for Flow 2.5-rc10 M4a-Hardened F-M1 fix in
 * mm/vmscan.c and include/linux/memcontrol.h.
 *
 * Everything above the TEST HARNESS split marker is compiled strictly with
 * Linux 4.14 gnu89 flags (-Wdeclaration-after-statement -Werror=strict-prototypes
 * -Werror=incompatible-pointer-types -Werror=implicit-int -Werror) — under both
 * CONFIG_MEMCG=1/CONFIG_LRU_GEN=1 and CONFIG_MEMCG=0/CONFIG_LRU_GEN=0 — before
 * the full ASan+UBSan binary is built and executed.
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int gfp_t;
typedef unsigned long nodemask_t;

#ifndef CONFIG_MEMCG
#define CONFIG_MEMCG 1
#endif
#ifndef CONFIG_LRU_GEN
#define CONFIG_LRU_GEN 1
#endif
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

#define ANON_AND_FILE 2
#define MAX_NR_GENS 4

#define GFP_KERNEL 0x10U
#define __GFP_HIGHMEM 0x02U
#define __GFP_HARDWALL 0x04U
#define __GFP_RETRY_MAYFAIL 0x08U

#define ALLOCSTALL 1
#define PAGEOUTRUN 2
#define MEMCG_LOW 3
#define NR_INACTIVE_FILE 4
#define NR_INACTIVE_ANON 5

#define max(a, b) ((a) > (b) ? (a) : (b))
#define msecs_to_jiffies(ms) (ms)
#define time_is_before_eq_jiffies(a) ((long)(mock_jiffies - (a)) >= 0)
#define lru_gen_from_seq(seq) ((int)((seq) % MAX_NR_GENS))
#define DEFINE_MIN_SEQ() \
	unsigned long min_seq[ANON_AND_FILE] = { \
		READ_ONCE(lruvec->evictable.min_seq[0]), \
		READ_ONCE(lruvec->evictable.min_seq[1]), \
	}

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

enum compact_result {
	COMPACT_SKIPPED = 0,
	COMPACT_CONTINUE = 1,
	COMPACT_SUCCESS = 2,
};

struct blk_plug {
	int dummy;
};

struct cgroup_subsys_state {
	unsigned int flags;
};

struct lrugen {
	unsigned long min_seq[ANON_AND_FILE];
	unsigned long timestamps[MAX_NR_GENS];
};

struct mem_cgroup;
struct pglist_data;

struct lruvec {
	struct lrugen evictable;
	struct mem_cgroup *memcg;
	struct pglist_data *pgdat;
};

struct mem_cgroup {
	struct cgroup_subsys_state css;
	struct lruvec lruvec;
	short reclaim_oom_adj;
	bool is_root;
	bool is_low;
	const char *name;
	/* Simulation parameters for MGLRU / legacy LRU mocks */
	unsigned long lru_pages;
	bool unreclaimable;
	bool skip_all_unscanned;
	/* Number of initial scan_pages() clusters sorted/promoted (PGREFILL) with 0 reclaimed */
	int pgreffill_only_clusters;
	/* Override scanned delta for testing raise_priority == false scenarios */
	unsigned long forced_scan_delta;
	unsigned long max_reclaim_per_call;
	/* Telemetry */
	unsigned long shrink_calls;
	unsigned long pass1_shrink_calls;
	unsigned long pass2_shrink_calls;
	unsigned long pages_reclaimed_pass1;
	unsigned long pages_reclaimed_pass2;
	unsigned long memcg_slab_pass1_calls;
	unsigned long memcg_slab_pass2_calls;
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
	unsigned int protect_lru_reclaimed:1;
	unsigned int protect_ttl_skipped:1;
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
static unsigned long lru_gen_min_ttl_ms = 2000;
static unsigned long mock_jiffies = 10000;
static int laptop_mode;
static int buffer_heads_over_limit;
static bool mock_memcg_disabled;
static bool mock_lru_gen_enabled = true;
static bool mock_memcg_kmem_enabled;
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
	int memcg_slab_pass2_calls;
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
static unsigned long mock_memcg_slab_reclaim_per_call;
static bool mock_freeze_after_round;
static int mock_freeze_round_target;
static bool mock_compaction_ready_val;
static enum compact_result mock_compaction_suitable_val = COMPACT_CONTINUE;
static pg_data_t *active_pgdat;
static bool current_shrink_in_pass1;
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

static inline bool memcg_kmem_enabled(void)
{
	return mock_memcg_kmem_enabled;
}

static inline struct mem_cgroup *lruvec_memcg(struct lruvec *lruvec)
{
	return lruvec ? lruvec->memcg : NULL;
}

static inline struct lruvec *mem_cgroup_lruvec(pg_data_t *pgdat,
					       struct mem_cgroup *memcg)
{
	memcg->lruvec.pgdat = pgdat;
	memcg->lruvec.memcg = memcg;
	return &memcg->lruvec;
}

static inline void blk_start_plug(struct blk_plug *plug)
{
	plug->dummy = 1;
}

static inline void blk_finish_plug(struct blk_plug *plug)
{
	plug->dummy = 0;
}

static inline void cond_resched(void)
{
}

static inline bool gfp_compaction_allowed(gfp_t gfp_mask)
{
	(void)gfp_mask;
	return true;
}

static inline unsigned long node_page_state(pg_data_t *pgdat, int item)
{
	(void)pgdat;
	(void)item;
	return 0;
}

static inline long get_nr_swap_pages(void)
{
	return 10000;
}

static inline enum compact_result compaction_suitable(struct zone *zone, int order,
						      int alloc_flags, int classzone_idx)
{
	(void)zone;
	(void)order;
	(void)alloc_flags;
	(void)classzone_idx;
	return mock_compaction_suitable_val;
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

static int get_swappiness(struct lruvec *lruvec)
{
	(void)lruvec;
	return 100;
}

static long get_nr_to_scan(struct lruvec *lruvec, struct scan_control *sc,
			   int swappiness, unsigned long *eligible)
{
	struct mem_cgroup *memcg = lruvec_memcg(lruvec);
	unsigned long nr;

	(void)swappiness;
	*eligible = memcg->lru_pages;
	nr = memcg->lru_pages >> sc->priority;
	if (!nr)
		return 0;
	return (long)((nr + SWAP_CLUSTER_MAX - 1) & ~(SWAP_CLUSTER_MAX - 1));
}

static bool evict_pages(struct lruvec *lruvec, struct scan_control *sc,
			int swappiness, long *nr_to_scan)
{
	struct mem_cgroup *memcg = lruvec_memcg(lruvec);
	pg_data_t *pgdat = lruvec->pgdat;
	unsigned long scan_budget = (unsigned long)*nr_to_scan;
	unsigned long reclaimed = 0;

	(void)swappiness;
	if (memcg->skip_all_unscanned) {
		*nr_to_scan = 0;
		return false;
	}

	/* Model MGLRU sort_page() PGREFILL / PageReferenced promotion on initial clusters */
	if (memcg->pgreffill_only_clusters > 0) {
		memcg->pgreffill_only_clusters--;
		sc->nr_scanned += memcg->forced_scan_delta ?
				  memcg->forced_scan_delta : scan_budget;
		*nr_to_scan = 0;
		return false;
	}

	sc->nr_scanned += memcg->forced_scan_delta ?
			  memcg->forced_scan_delta : scan_budget;

	if (memcg->unreclaimable) {
		*nr_to_scan = 0;
		return false;
	}

	reclaimed = scan_budget;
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

	*nr_to_scan = 0;
	return false;
}

/* EXTRACT_VMSCAN lru_gen_ttl_protected */

/* EXTRACT_VMSCAN lru_gen_shrink_lruvec */

static void shrink_node_memcg(pg_data_t *pgdat, struct mem_cgroup *memcg,
			      struct scan_control *sc, unsigned long *lru_pages)
{
	struct lruvec *lruvec = mem_cgroup_lruvec(pgdat, memcg);
	unsigned long eligible = memcg->lru_pages;
	long nr_to_scan;

	memcg->shrink_calls++;
	if (sc->protect_reclaim)
		memcg->pass1_shrink_calls++;
	else
		memcg->pass2_shrink_calls++;

	if (lru_gen_enabled()) {
		*lru_pages = lru_gen_shrink_lruvec(lruvec, sc);
		return;
	}

	/* Legacy LRU path when lru_gen_enabled() == false */
	*lru_pages = eligible;
	nr_to_scan = get_nr_to_scan(lruvec, sc, 100, &eligible);
	if (nr_to_scan < (long)SWAP_CLUSTER_MAX)
		return;
	evict_pages(lruvec, sc, 100, &nr_to_scan);
	*lru_pages = memcg->lru_pages;
}

static unsigned long shrink_slab(gfp_t gfp_mask, int nid,
				 struct mem_cgroup *memcg, int priority)
{
	bool in_pass1 = current_shrink_in_pass1;

	(void)gfp_mask;
	(void)nid;
	(void)priority;
	if (!memcg) {
		stats.global_slab_calls++;
		if (in_pass1)
			stats.global_slab_pass1_calls++;
		else
			stats.global_slab_pass2_calls++;
		if (current->reclaim_state)
			current->reclaim_state->reclaimed_slab += mock_slab_reclaim_per_call;
		if (mock_slab_free_pages_per_call && active_pgdat)
			active_pgdat->node_zones[ZONE_NORMAL].free_pages +=
				mock_slab_free_pages_per_call;
		return mock_slab_reclaim_per_call;
	}
	if (!memcg_kmem_enabled() || !mem_cgroup_online(memcg))
		return 0;
	stats.memcg_slab_calls++;
	if (in_pass1) {
		stats.memcg_slab_pass1_calls++;
		memcg->memcg_slab_pass1_calls++;
	} else {
		stats.memcg_slab_pass2_calls++;
		memcg->memcg_slab_pass2_calls++;
	}
	if (current->reclaim_state)
		current->reclaim_state->reclaimed_slab += mock_memcg_slab_reclaim_per_call;
	return mock_memcg_slab_reclaim_per_call;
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

/* Matches real mm/page_alloc.c:__zone_watermark_ok() strict > semantics (<= fails) */
static bool zone_watermark_ok_safe(struct zone *z, unsigned int order,
				   unsigned long mark, int classzone_idx)
{
	(void)classzone_idx;
	if (z->free_pages <= mark)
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
	return pgdat->node_zones[ZONE_NORMAL].free_pages >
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

/* EXTRACT_VMSCAN in_reclaim_compaction */

/* EXTRACT_VMSCAN should_continue_reclaim */

/* Wrapper hook to record Pass 1 vs Pass 2 invocation count around real shrink_node */
static bool real_shrink_node(pg_data_t *pgdat, struct scan_control *sc);

static bool shrink_node_tracked(pg_data_t *pgdat, struct scan_control *sc)
{
	bool ret;

	active_pgdat = pgdat;
	current_shrink_in_pass1 = !!sc->protect_reclaim;
	if (stats.shrink_node_calls < 64) {
		stats.pass1_history[stats.shrink_node_calls] = sc->protect_reclaim ? 1 : 0;
		stats.prio_history[stats.prio_history_len++] = sc->priority;
	}
	stats.shrink_node_calls++;
	if (sc->protect_reclaim) {
		stats.shrink_node_pass1_calls++;
	} else {
		if (stats.shrink_node_pass2_calls == 0)
			stats.pass2_entry_memcg_low_skipped = sc->memcg_low_skipped;
		stats.shrink_node_pass2_calls++;
	}
	ret = real_shrink_node(pgdat, sc);
	current_shrink_in_pass1 = false;
	if (mock_after_shrink_hook)
		mock_after_shrink_hook(pgdat, sc, stats.shrink_node_calls);
	return ret;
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
	lru_gen_min_ttl_ms = 2000;
	mock_jiffies = 10000;
	laptop_mode = 0;
	buffer_heads_over_limit = 0;
	mock_memcg_disabled = false;
	mock_lru_gen_enabled = true;
	mock_memcg_kmem_enabled = false;
	mock_slab_reclaim_per_call = 0;
	mock_slab_free_pages_per_call = 0;
	mock_memcg_slab_reclaim_per_call = 0;
	mock_freeze_after_round = false;
	mock_freeze_round_target = 0;
	mock_compaction_ready_val = false;
	mock_compaction_suitable_val = COMPACT_CONTINUE;
	mock_after_shrink_hook = NULL;
	active_pgdat = &test_pgdat;
	current_shrink_in_pass1 = false;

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
	int i;

	assert(mock_memcg_count < MAX_MOCK_MEMCGS);
	m = &mock_memcgs[mock_memcg_count++];
	memset(m, 0, sizeof(*m));
	m->name = name;
	m->is_root = is_root;
	m->css.flags = online ? CSS_ONLINE : 0;
	m->reclaim_oom_adj = adj;
	m->lru_pages = lru_pages;
	m->lruvec.memcg = m;
	m->lruvec.pgdat = &test_pgdat;
	/* Default: old generations (TTL expired: timestamp=1000, jiffies=10000, ttl=2000) */
	for (i = 0; i < MAX_NR_GENS; i++)
		m->lruvec.evictable.timestamps[i] = 1000;
	return m;
}

static void set_memcg_ttl_active(struct mem_cgroup *m, bool active)
{
	int i;
	unsigned long ts = active ? (mock_jiffies - 500) : 1000;

	for (i = 0; i < MAX_NR_GENS; i++)
		m->lruvec.evictable.timestamps[i] = ts;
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
	mock_memcg_kmem_enabled = true;
	sysui = add_memcg("sysui", false, true, -800, 8192);
	set_memcg_ttl_active(sysui, true);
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

static void test_pass1_global_and_unprotected_memcg_slab(void)
{
	struct mem_cgroup *sysui, *cached;
	int ret_order;

	/*
	 * F-M1 #2a: Global shrink_slab(..., NULL, ...) MUST run during Pass 1
	 * so ION/KGSL/binder/zsmalloc/SReclaimable (when nokmem) are reclaimed
	 * immediately. If global slab balances WMARK_HIGH, Pass 2 exits via
	 * pgdat_balanced() with ZERO protected-memcg evictions.
	 */
	reset_env(20000);
	sysui = add_memcg("sysui", false, true, -800, 16384);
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

	/*
	 * F-M1 #2b: When memcg_kmem_enabled() == true (non-nokmem ROM),
	 * per-memcg shrink_slab(..., memcg, ...) runs for unprotected cached
	 * memcgs in Pass 1 (reclaiming SReclaimable dentries/inodes) while
	 * protected memcgs (SystemUI) receive ZERO per-memcg slab shrinking!
	 */
	reset_env(20000);
	mock_memcg_kmem_enabled = true;
	sysui = add_memcg("sysui", false, true, -800, 16384);
	cached = add_memcg("cached", false, true, 900, 524288);
	mock_memcg_slab_reclaim_per_call = 16;

	ret_order = balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(ret_order == 0);
	assert(stats.shrink_node_pass1_calls > 0);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->memcg_slab_pass1_calls == 0);
	assert(sysui->memcg_slab_pass2_calls == 0);
	assert(cached->memcg_slab_pass1_calls > 0);
}

static void test_wmark_low_bailout_boundaries(void)
{
	struct mem_cgroup *sysui, *cached;

	/*
	 * F-M1 #3a: Real __zone_watermark_ok() fails whenever free_pages <= mark.
	 * At free_pages == WMARK_LOW (7200) AND < WMARK_LOW (7199), Pass 1 must
	 * bail immediately with ZERO Pass-1 scans.
	 */
	reset_env(7200);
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

	/* Strict > WMARK_LOW (7201) stays in Pass 1 and keeps SystemUI 100% protected */
	reset_env(7201);
	sysui = add_memcg("sysui", false, true, -800, 16384);
	cached = add_memcg("cached", false, true, 900, 524288);

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls > 0);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);
}

static void hook_drop_below_wmark_low_after_r1(pg_data_t *pgdat,
					       struct scan_control *sc,
					       int call_idx)
{
	(void)sc;
	if (call_idx == 1)
		pgdat->node_zones[ZONE_NORMAL].free_pages = 6000; /* <= WMARK_LOW (7200) */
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
	 * Pass-1 round even when protect_has_eligible stays 1.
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
	 * F-M1 #3h: Benign T4 order=2/3 (fork kernel stack / page_frag_alloc,
	 * compact_gap=8..16) reclaims >= compact_gap in Pass-1 Round 1 ->
	 * kswapd_shrink_node() clears sc.order=0 -> stays in Pass 1 and keeps
	 * SystemUI 100% protected.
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

static void test_mglru_pgrefill_does_not_abort_pass1_prematurely(void)
{
	struct mem_cgroup *sysui, *cached;

	/*
	 * Regression #1a (MGLRU sort_page() / PGREFILL at prio 12):
	 * A healthy 128 MB cached app (32768 pages, nr_to_scan=32 at prio 12)
	 * whose first 32-page cluster hits MGLRU sort_page() / PageReferenced
	 * promotion (scanned=32, reclaimed=0) MUST keep Pass 1 alive, step
	 * priority 12 -> 11, and drain the cold pages behind it with ZERO
	 * SystemUI eviction!
	 */
	reset_env(20000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached_128mb", false, true, 900, 524288);
	cached->pgreffill_only_clusters = 1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls >= 2);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(stats.prio_history[0] == 12);
	assert(stats.prio_history[1] == 11);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);

	/*
	 * Regression #1b (Post-TTL sort_page() at prio 9):
	 * Fresh cached app blocked by lru_gen_min_ttl_ms at prio 12..10, then
	 * TTL lifts at prio 9 (DEF_PRIORITY - 3) and its first 32-page cluster
	 * hits sort_page() (scanned=32, reclaimed=0) -> MUST step to prio 8
	 * and reclaim cleanly with ZERO SystemUI eviction!
	 */
	reset_env(20000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached_ttl_then_pgrefill", false, true, 900, 524288);
	set_memcg_ttl_active(cached, true);
	cached->pgreffill_only_clusters = 1;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls >= 5);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(stats.prio_history[0] == 12);
	assert(stats.prio_history[1] == 11);
	assert(stats.prio_history[2] == 10);
	assert(stats.prio_history[3] == 9);
	assert(stats.prio_history[4] == 8);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);
}

static void test_slab_cannot_freeze_pass1_priority_or_pin_empty_memcg(void)
{
	struct mem_cgroup *sysui, *empty_small, *pinned_big;

	/*
	 * Regression #2 (Priority-freeze exploit):
	 * - empty_small (300 pages, unreclaimable) keeps protect_has_eligible=1
	 *   at prio 12..9;
	 * - pinned_big scans >= nr_to_reclaim (26000 >= 25600) with 0 reclaimed,
	 *   making kswapd_shrink_node() return true (raise_priority = false);
	 * - global shrink_slab frees 64 pages/round (>= SWAP_CLUSTER_MAX).
	 * Without !sc.protect_lru_reclaimed, priority froze at 12 for all 15
	 * rounds! With the fix, priority MUST drop 12->11->10->9->8 and exit
	 * at Round 5 with ZERO prio-8 repeats!
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	empty_small = add_memcg("uid_empty_300", false, true, OOM_SCORE_ADJ_MAX, 300);
	empty_small->unreclaimable = true;
	pinned_big = add_memcg("uid_pinned_big", false, true, OOM_SCORE_ADJ_MAX, 8192);
	pinned_big->unreclaimable = true;
	pinned_big->forced_scan_delta = 26000; /* >= high_wmark (25600) => raise_priority=false */
	mock_slab_reclaim_per_call = 64;
	mock_slab_free_pages_per_call = 64;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 5);
	assert(stats.prio_history[0] == 12);
	assert(stats.prio_history[1] == 11);
	assert(stats.prio_history[2] == 10);
	assert(stats.prio_history[3] == 9);
	assert(stats.prio_history[4] == 8);
	assert(stats.shrink_node_pass1_calls < RECLAIM_PASS1_MAX_ROUNDS);
	assert(stats.shrink_node_pass2_calls > 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 > 0);

	/*
	 * F-M1 #4c: Empty/parent uid_* memcg with < 256 pages yields 0 ->
	 * exits Pass 1 after exactly 1 round even when global slab frees 64 pages.
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	empty_small = add_memcg("uid_10125", false, true, OOM_SCORE_ADJ_MAX, 255);
	empty_small->unreclaimable = true;
	mock_slab_reclaim_per_call = 64;
	mock_slab_free_pages_per_call = 64;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);
}

static void test_exact_ttl_tracking_and_small_cached_apps(void)
{
	struct mem_cgroup *sysui, *cached, *skipped;
	int i;

	/*
	 * F-M1 #4d: Healthy cached app actually blocked by lru_gen_ttl_protected()
	 * at prio 12..10 sets sc.protect_ttl_skipped=1, stays eligible until
	 * prio 9 where TTL lifts, and balances node with ZERO UI eviction!
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	cached = add_memcg("cached_fresh", false, true, 900, 524288);
	set_memcg_ttl_active(cached, true);

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls >= 4);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
	assert(cached->pages_reclaimed_pass1 > 0);

	/*
	 * Regression #3a: Old/empty uid_* memcg (5000 pages, TTL expired) whose
	 * pages are all skipped without incrementing nr_scanned exits Pass 1 in
	 * EXACTLY 1 round (NOT 4 wasted rounds guessing TTL!).
	 */
	reset_env(15000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	skipped = add_memcg("uid_skipped_expired_ttl", false, true, OOM_SCORE_ADJ_MAX, 5000);
	skipped->skip_all_unscanned = true;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);

	/*
	 * Regression #3b: When lru_gen_min_ttl_ms == 0 (TTL disabled via sysfs),
	 * even a freshly timestamped skipped memcg does NOT trigger
	 * lru_gen_ttl_protected() and exits Pass 1 in 1 round!
	 */
	reset_env(15000);
	lru_gen_min_ttl_ms = 0;
	sysui = add_memcg("sysui", false, true, -800, 32768);
	skipped = add_memcg("uid_skipped_ttl0", false, true, OOM_SCORE_ADJ_MAX, 5000);
	set_memcg_ttl_active(skipped, true);
	skipped->skip_all_unscanned = true;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 1);
	assert(stats.shrink_node_pass2_calls > 0);

	/*
	 * F-M1 #4f: Legacy LRU (!lru_gen_enabled()) skipped 5000-page memcg
	 * exits Pass 1 after 1 round.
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
	 * F-M1 #4g: Five small cached apps (2560 pages = 10 MB each < 4096)
	 * yield 0 at prio 12, stay eligible, wake up at prio 11..8, and balance
	 * the node without touching SystemUI (including fresh TTL small apps!).
	 */
	reset_env(24000);
	sysui = add_memcg("sysui", false, true, -800, 32768);
	for (i = 0; i < 5; i++) {
		struct mem_cgroup *sm = add_memcg("small_cached", false, true, 900, 2560);
		set_memcg_ttl_active(sm, true);
	}

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls >= 4);
	assert(stats.shrink_node_pass2_calls == 0);
	assert(sysui->pages_reclaimed_pass1 == 0);
	assert(sysui->pages_reclaimed_pass2 == 0);
}

static void test_pass1_resets_memcg_low_skipped_on_pass2(void)
{
	struct mem_cgroup *sysui, *low_cached;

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
	cached->forced_scan_delta = 26000;

	balance_pgdat(&test_pgdat, 0, ZONE_NORMAL);
	assert(stats.shrink_node_pass1_calls == 5);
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

	/* Reclaimed > 0 always eligible regardless of lru_pages/priority */
	sc.priority = RECLAIM_PASS1_MIN_PRIORITY;
	assert(reclaim_pass1_memcg_eligible(&sc, 0, 1, 32, false));
	assert(reclaim_pass1_memcg_eligible(&sc, 100, 1, 0, false));

	/* At RECLAIM_PASS1_MIN_PRIORITY (8), reclaimed == 0 is NEVER eligible */
	assert(!reclaim_pass1_memcg_eligible(&sc, 100000, 0, 0, false));
	assert(!reclaim_pass1_memcg_eligible(&sc, 100000, 0, 32, false));
	assert(!reclaim_pass1_memcg_eligible(&sc, 100000, 0, 0, true));
	assert(!reclaim_pass1_memcg_eligible(&sc, 300, 0, 0, false));

	/* Below 256 pages with reclaimed == 0 is NEVER eligible at any priority */
	sc.priority = DEF_PRIORITY;
	assert(!reclaim_pass1_memcg_eligible(&sc, 255, 0, 0, false));
	assert(!reclaim_pass1_memcg_eligible(&sc, 255, 0, 32, true));

	/* Shift threshold boundaries at prio 12 */
	assert(reclaim_pass1_memcg_eligible(&sc, 256, 0, 0, false));
	assert(reclaim_pass1_memcg_eligible(&sc, 4095, 0, 0, false));
	/* >= 4096 with 0 scanned and NO TTL hit exits immediately */
	assert(!reclaim_pass1_memcg_eligible(&sc, 4096, 0, 0, false));
	/* >= 4096 with actual TTL hit stays eligible */
	assert(reclaim_pass1_memcg_eligible(&sc, 4096, 0, 0, true));
	/* >= 4096 with scanned > 0 (e.g. MGLRU sort_page() PGREFILL) stays eligible while prio > 8 */
	assert(reclaim_pass1_memcg_eligible(&sc, 4096, 0, 32, false));

	/* At prio 9 (DEF_PRIORITY - 3): <512 stays, >=512 with 0 scanned/no TTL exits, scanned>0 retries prio 8 */
	sc.priority = DEF_PRIORITY - 3;
	assert(reclaim_pass1_memcg_eligible(&sc, 511, 0, 0, false));
	assert(!reclaim_pass1_memcg_eligible(&sc, 512, 0, 0, false));
	assert(reclaim_pass1_memcg_eligible(&sc, 512, 0, 32, false));
}

int main(void)
{
	test_memcg_adj_semantics();
	test_reclaim_pass1_memcg_eligible_boundaries();
	test_direct_reclaim_bypasses_pass1();
	test_direct_reclaim_memcg_low_retry();
	test_pass1_global_and_unprotected_memcg_slab();
	test_wmark_low_bailout_boundaries();
	test_wmark_low_bailout_mid_pass1();
	test_pgdat_wmark_ok_empty_zone_guard();
	test_costly_order_entry_and_mid_pass1_bailout();
	test_mid_pass1_kswapd_order_bailout();
	test_order_1_to_3_post_shrink_bail_vs_t4_clear();
	test_mglru_pgrefill_does_not_abort_pass1_prematurely();
	test_slab_cannot_freeze_pass1_priority_or_pin_empty_memcg();
	test_exact_ttl_tracking_and_small_cached_apps();
	test_pass1_resets_memcg_low_skipped_on_pass2();
	test_pass1_round_cap_sysctl_disable_and_freeze();

	printf("mm/vmscan M4a-Hardened F-M1 extracted-code tests: direct-reclaim bypass, Pass-1 slab, WMARK_LOW + order bail-out, MGLRU TTL/PGREFILL, and anti-freeze protect_has_eligible passed\n");
	return 0;
}
