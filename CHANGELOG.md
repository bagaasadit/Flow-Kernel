# Changelog

All notable releases of **Flow Kernel** (`miatoll` / SM7125) are documented in this file.

---

## [v2.5] - 2026-12-28 — Flow 2.5 Helios

### Summary & Forensic Validation
- **Unified Zero-DTB Flagship Release (`5.15.207-Flow-2.5-Helios`):** Moves `Flow-Kernel` to an **`Image.gz`-only Zero-DTB universal architecture** preserving each ROM's stock `dtb` & `dtbo` untouched across AOSP 11–17 vendor trees.
- **Verified on `Redmi Note 9 Pro (joyeuse, 6 GB)` — `Project Infinity-X v4.3 OFFICIAL (Android 17)`:**
  - **Pure Kernel Day-0 (`FlowBench #205` / `#206`):** **`9.29 / 10`** (`T0 10.00`, `T1 6/6 HOT`, `T2-Lite 9.94`, `T3 10.00 / 157.2 GIPS / 40.4°C`, `T4 18/18 HOT 0 LMKD`, `T6 9.55 / 515.2 mW`, `T7 10.00`).
  - **~17.6h Uptime Final Gate (`#207` + Clean `#208`):** **`6/6 PASS`** (`T0 10.00`, `T1 5/6 HOT Δalloc=84`, `T3 142.9 GIPS / 40.8°C` 100% green / `QS 1.60%`, `T4 18/18 HOT 0 LMKD`, **`T6 9.76 / 483.6 mW`**, `T7 10.00`, `0` `dmesg` errors).
  - **16h Live Daily Telemetry (`FM-E7`):** `allocstall/sot_h` **`21.25`** (`-86.7%` vs pre-fix `rc9` `159.3`), **`0` LMKD kills across `14.8h`** continuous daily use + MLBB, Deep Sleep **`95.5–97.7%`**, fast charging **`25.7–26.0 W`** (`80%` hold `0.0 W`).
  - **Fanless Gaming (`MLBB`, `CUSTOM Extreme/Standard/High/Ultra/HD`, `WIFI_SIM`):** **`59.45 FPS`** (`0` freeze `>100ms`, pure kernel) / **`59.81 FPS`** (`0` drop `>50ms`, `AB 1% 55.53 FPS` w/ Game Booster).

### Zero-DTB Universal Architecture (`Image.gz`-only)
- **Runtime Hardware Auto-Detect & C-Overrides:** Preserves ROM `dtb` and `dtbo` untouched while applying pure-C defaults — automatic `freq-energy-model` detection, `extcon`/`dwc3` probe-defer safety, and idle-silent **`+1.5°C` `quiet-therm-step` skin & charging thermal fallback** supporting both `33W PPS` and `18W QC` chargers.

### Memory Management & Anti-Aging (`M4a-Hardened` + `WSF=125`)
- **Two-Pass `oom_score_adj`-Aware Reclaim (`mm/vmscan.c`, `mm/memcontrol.h`):** Protects foreground and persistent UI cgroups (`SystemUI`, `Launcher3`, IME) while draining empty/stale `uid_*` cgroups cleanly.
- **Pass-1 Hardening (`F-M1` Fix):** Bypass Pass 1 on direct reclaim, freeze slab priority during Pass 1, add `WMARK_LOW` emergency bail-out, abort on `PGREFILL` thrash, add `protect_has_eligible`, exact TTL tracking, dead-code removal, and **`DEFAULT_WATERMARK_SCALE_FACTOR = 125`**.

### GPU (`Adreno 618` — `G4a-Hardened`)
- **Valley-Escape Ramp Assist (`governor_msm_adreno_tz.c`):** Added `G4a-Hardened` `267 → 355 MHz` assist eliminating idle-to-burst ramp lag (`T7` GPU ramp **`503 ms → ~102 ms`**, `0` idle latch, `98.1%` idle residency `<= 270 MHz`).

### Universal Haptics (`AW8624` & `DRV2624`)
- **`AW8624`:** Fast-path I2C cache, `500 ms` warm-standby, `+7%` gain tiers, `SYSCTRL`/`SYSINTM` caching eliminating warm-idle UVLO IRQ storms, and restored `40 ms` `CLICK` tail.
- **`DRV2624`:** Universal timing, race, diagnostic/reload, RTP replay/concurrency fixes, and shared `drv2624_scale_gain` helper with `DEBUG` guard.

### Charging & Deep Sleep (`SMB5` / `33W PPS`)
- **Votable Coexistence & C2 Gap Fix (`smb5-lib.c`):** Fixed `BATT_CHG_DISABLE_VOTER` coexistence for hardware charge limit/bypass and resolved the `33W PPS` `CP_DISABLE` C2 deep-idle gap.

### Root, Packaging & CI (`BakaSU v4.2.0-rc3` + `AnyKernel3`)
- **Pinned `BakaSU v4.2.0-rc3` (UAPI 6):** Ships with official spoofed manager APK, hardened `sus_path_uid_filter` concurrency, and built-in `NoMount` VFS (`Vanilla` excludes KSU/SUSFS/NoMount).
- **Hardened `AnyKernel3`:** Replaces 0-byte preexisting backups, skips overwriting pre-Flow backup on Flow-to-Flow upgrades, warns when upgrading from pre-Zero-DTB Flow 2.0/2.1, checks `magiskboot` `rc != 0`, and calls `sync` after `flash_boot`.
- **CI Release Safety (`.github/workflows/build-kernel.yml`):** Guarded `release` job to `(github.event.inputs.flavor || 'all') == 'all'`.

---

## [v2.0] - 2026-12-14 — Flow 2.0 Aphelion

### Summary & Multi-Cycle Validation (Pure Kernel)
- **Unified Flagship Release (`5.15.207-Flow-2.0-Aphelion`):** Promotes the fully validated AOSP 11–17 Linux `4.14.357` runtime back onto **`bagaasadit/Flow-Kernel`** (continuing directly from `v1.2.4`) with `0` regressions across two full battery drain cycles (`9h 24m` & `9h 40m` Screen-On Time, `91%` & `90%` Deep Sleep, `0` kernel/dmesg errors) and a fanless `30`-minute CPU Throttling Test (`100` threads) holding `91%` of max performance on a `100%` green graph (`Max 197.040 / Avg 188.764 / Min 173.789 GIPS`, batt max `39.2°C`).

### Architecture, Security & Stack Integrity
- **ARMv8.2 LSE Atomics (`arch/arm64`, `miatoll_defconfig`):** Enabled `CONFIG_ARM64_LSE_ATOMICS=y` with ThinLTO-safe `DISABLE_LTO` on `atomic_ll_sc.o`.
- **Virtually Mapped Kernel Stacks & Hardening:** Enabled guard-paged `CONFIG_VMAP_STACK=y` (`HAVE_ARCH_VMAP_STACK=y`) to eliminate contiguous `order-2` unmovable fork allocations, while keeping full security and audit hardening enabled (`AUDITSYSCALL=y`, `SLAB_FREELIST_HARDENED=y`, `SLAB_FREELIST_RANDOM=y`, `HARDENED_USERCOPY=y`, `HARDEN_BRANCH_PREDICTOR=y`, `BUG_ON_DATA_CORRUPTION=y`, `DEBUG_KERNEL=y`).
- **NoMount VFS Metamodule Support (`BakaSU` Flavor):** Retains built-in `CONFIG_NOMOUNT=y` (`fs/nomount/`, runtime `add_key("nomount")` dynamic VFS path redirection) alongside `CONFIG_KEYS=y` for zero-mount-entry metamodules such as `NoMount v2.3.0` (excluded in `Vanilla` via `flow_vanilla.config`).

### Scheduler (`EAS PELT` + `schedutil` + Uclamp)
- **Calibrated Silver Down-Rate (`kernel/sched/cpufreq_schedutil.c`):** Tuned Silver (`policy0`) `down_rate_limit_us` from `20000` µs to **`8000` µs** while keeping Gold (`30000` µs), EAS PELT migration margins (`55% / 45%`), and `sched_util_clamp_min_rt_default = 384` intact — accelerating post-burst decay (`5.2s → 1.1s`) and cutting screen-on idle power without adding UI jitter.
- **Task-Group Uclamp Child Fix (`kernel/sched/core.c`):** Fixed `alloc_uclamp_sched_group()` so new child cgroups initialize effective `UCLAMP_MIN` to `min(uclamp_req, parent->uclamp)` instead of inheriting `1024`.
- **BORE `5.1.0` Runtime Toggle (`kernel/sched/fair.c`):** Defaults `sched_bore = 0` (`autogroup = 0`) with `PF_KSWAPD` exemption (`sched_bore_exempt_kswapd = 1`), `unlikely(sched_bore)` branch hints across `core.c`/`fair.c`, and live runtime sysctl toggles.

### Memory Management, Compaction & Storage (`UFS 2.1`)
- **Balanced `5 GiB` zRAM & MGLRU (`drivers/block/zram/zram_drv.c`, `mm/vmscan.c`, `mm/page_alloc.c`):** Raised pure-kernel `zram0` floor to **`5 GiB`** LZ4 on `>= 5 GiB` RAM devices (`4 GiB` devices untouched) alongside `vm_swappiness = 100`, `lru_gen_min_ttl_ms = 2000`, `DEFAULT_WATERMARK_SCALE_FACTOR = 200`, `vfs_cache_pressure = 60`, and bounded `zs_shrinker_scan()` (`__zs_compact_pool`).
- **Proactive Compaction Cursors & `WMARK_HIGH` Yield (`mm/compaction.c`):** Uses `pageblock_order` (`order-3` / `32 KiB`, `base 2000 ms`, `4096 / 16384` scan budget, `proactiveness = 25`), persists scan cursors across budgeted passes, and yields cleanly above `WMARK_HIGH` to prevent repeated tail-PFN scans.
- **Validated Storage Stack (`block/`, `mm/page-writeback.c`):** Kept `deadline` + `BLK_WBT 2000` µs + `nr_requests = 128` + `dirty 32 / 128 MiB` intact after isolated `T2` testing proved both tighter and looser alternatives regressed UI responsiveness or `PSI_IO`.

### GPU (`Adreno 618`), Deep Sleep (`s2idle`) & Thermals
- **GPU Idle Latch, Stock GMU & Bandwidth (`governor_msm_adreno_tz.c`, `atoll.dtsi`):** Fixed `msm-adreno-tz` `MIN_BUSY` idle latch so `<2%` (`>= 50 ms`) loads drop back to `267 MHz`, preserved stock Qualcomm GMU `qcom,no-nap;`, set `750 MHz` default bus vote to `11` (`DDR 1804 MHz`) with on-demand `bus-max = 12` (`DDR 2133 MHz`), and kept read-only `/sys/class/kgsl/kgsl-3d0/flowx_arc`.
- **`s2idle` Wakeup Fixes (`kernel/power/suspend.c`, `smb1398-charger.c`):** Restored `AWAKE_BIT` clear in `pm_suspend()` (suppressing non-wakeup ADSP sensor wake storms while preserving wakeup sensors) and guarded `smb1398_resume()` / `charge_pump_master` uevents when no USB charger is active.
- **Thermal Deadband Calibration (`atoll-thermal.dtsi`):** Tightened `quiet-therm-step` hysteresis from `2000` mC to **`1000` mC** across `skin_gold_trip0` (`45°C`), `skin_gpu_trip0` (`46°C`), and `skin_gold_trip1` (`47°C`), and raised `skin_silver_trip` to **`48000 / 1000` mC** while keeping ROM `dtbo`, charging trips, and `50°C`/`54°C` emergency limits intact.

### Cross-ROM Packaging & CI (`BakaSU` & `Vanilla`)
- **Dual-Flavor Builds & Safe AnyKernel3:** Ships both **`BakaSU`** (`KernelSU` + `SUSFS`) and **`Vanilla`** (Non-KSU / Magisk OK) packages with `-Flow-2.0-Aphelion` `CONFIG_LOCALVERSION`, untouched ROM `dtbo` preservation, `BLOCK=boot`, AOSP 11–17 ramdisk/F2FS/zRAM support, and pre-flash Magisk dual-root bootloop guard.
- **Release Pipeline Hardening (`build.sh`, `.github/workflows/build-kernel.yml`):** Updated version parsing/tags/checksums for multi-part `Flow-<ver>-<codename>` releases and expanded CI assertions to lock all four calibrated `quiet-therm-step` thermal trips alongside `AnyKernel3` branding parity.

---

## [v1.2.4] - 2026-11-25

### RT Clamp & Scheduler Efficiency (18-Run A/B + ABBA Validated)
- **kernel/sched (`core.c`):** Lower `sysctl_sched_uclamp_util_min_rt_default` from `1024` (`SCHED_CAPACITY_SCALE`) to `384`, keeping RT compositor/audio tasks (`SurfaceFlinger`, `RenderEngine`, `FastMixer`) on Kryo-465 Gold at the `1113.6 MHz` efficiency OPP instead of slamming Gold to `2323.2 MHz` on every small RT wakeup. Cuts screen-on idle power (`~181 mA`, `P6@2323 ≈ 0%`), reduces heavy-notification QS freezes nearly in half, and maintains `0` FastMixer audio underruns.
- **kernel/sched (`fair.c`):** Tighten WALT cluster migration thresholds from `60%` up / `52%` down (`1706`/`1969`) to `55%` up / `45%` down (`1861`/`2275`, `init`-protected against vendor `post_boot` overrides) while keeping stock `schedutil/down_rate_limit_us` (`20000 us` Silver / `30000 us` Gold) so CFS UI threads (`SystemUI`, `Reddit`, `FotMob`, `TikTok`) migrate to Gold earlier without leaking idle load.

### Proactive Memory Compaction Fix (`mm/compaction.c`)
- **mm/compaction (`proactive_compact_node`, `suitable_migration_source`):** Align `PROACTIVE_COMPACT_ORDER` to `pageblock_order` (`order-3` on non-hugetlb `miatoll` instead of mismatched `order-4`), switch proactive `gfp_mask` from `GFP_KERNEL` to `GFP_HIGHUSER_MOVABLE` (`MIGRATE_MOVABLE`), and enforce `suitable_migration_source()` filtering for `cc->proactive` passes so background compaction stops scanning unmovable slabs and genuinely coalesces movable user/zRAM pageblocks. Raise `COMPACT_PROACTIVE_BASE_MS` to `4000 ms` and tune `vm.compaction_proactiveness` default to `30` to reduce live `compact_stall` events with lower background wakeup frequency.

---

## [v1.2.3] - 2026-11-22

### Charging & Stability (P0 Fix)
- **power/supply (`smb5-lib.c`, `smb5-lib.h`):** Rate-limit `sdam_sts_change_irq_handler` (`PULSE_SKIP_IRQ_BIT`) `usb_main_psy` uevent notifications to at most once per `1000 ms` while keeping `chg->irq_status` updated unconditionally, and deduplicate `smblib_icl_change_work` notifications when `settled_ua` has not changed (resetting state cleanly on USB plug/unplug). Eliminates charging IRQ/uevent storms during fast-charge taper without affecting QC/PD negotiation or plug detection.

### Thermal Management (`step_wise` + `quiet-therm-step`)
- **drivers/thermal/step_wise & dts/atoll-thermal:** Prevent inactive higher thermal trips sharing a cooling device from prematurely arming off lower stages' `cur_state - 1`, and enforce cascading lower bounds across `quiet-therm-step` Gold (`stage 2`: `47°C`, `stage 3`: `50°C`) and Silver (`stage 2`: `50°C`) cooling maps so each stage stays inactive below its trip threshold and steps down cleanly on cooldown.

### UI Smoothness, Scheduling & 6 GB Memory Management
- **kernel/sched (`fair.c`, `core.c`, `cpufreq_schedutil.c`, `tune.c`, `CONFIG_CPUSET_ASSIST`):** Tune WALT migration thresholds to `60%` up / `52%` down (`init`-protected against `post_boot` overrides), raise Gold `schedutil/down_rate_limit_us` to `30000 us` (keeping Silver at `20000 us`), enable `schedtune.prefer_idle` on `/dev/stune/foreground`, and isolate `background` (`0-2`) and `system-background` (`0-3`) cpusets in kernel.
- **mm (`compaction.c`, `page_alloc.c`):** Raise `vm.compaction_proactiveness` default to `40`, scale `extra_free_kbytes` `WMARK_LOW` contribution to `60%` (`~35.8 MB` on 6 GB `miatoll`), and set `MIN_WATERMARK_SCALE_FACTOR = 125` (`~70.4 MB` `kswapd` runway) to reduce fragmentation stalls and unnecessary `lmkd` kills.

---

## [v1.2.2] - 2026-11-21

### Memory Management & Multitasking
- **mm/compaction & mm/internal.h (`proactive_compact_node`):** Fix background proactive compaction stalling on `pageblock_order = 3` non-hugetlb kernels by switching `proactive_compact_node()` to `.order = -1` (`cc.proactive = true`) instead of `.order = 4`, preventing premature exit on a single unmovable order-4 block or `extfrag_threshold` skip; flush per-CPU page lists every 64 scanned pages and on completion so coalesced `order-3/4` blocks reach the buddy allocator, bounded by a strict `4096` migrate / `16384` free scan budget per wakeup while keeping `MIGRATE_ASYNC`, outside `psi_memstall`, and freezable Deep Sleep safety (`0` extra wakeups).
- **mm/page_alloc (`get_page_from_freelist`):** Add an early `kswapd` wakeup cushion at the midpoint between `WMARK_LOW` (`~46 MB`) and `WMARK_HIGH` (`~102 MB`) — `~74 MB` on 6 GB `miatoll` — letting `kswapd` start reclaiming inactive file cache before allocation bursts breach `WMARK_LOW` and trigger premature `lmkd` low-watermark kills, without altering `/proc/zoneinfo` `WMARK_LOW`.

### Thermal Safety (`quiet-therm-step`)
- **dts/atoll-thermal:** Preserve daily/gaming curves `<= 48°C` untouched while adding a `49°C` hardware charging pause / USB bypass trip (`chg_trip7`, `hysteresis = 3°C`, `pm6150_charger` `lvl 16`) and a `50°C` Stage 3 emergency ceiling (`Gold 1267.2 MHz`, `Silver 1248.0 MHz`, `GPU 430 MHz`) to protect battery health under sustained extreme workloads.

### Installer UI
- **AnyKernel3:** Refresh recovery installer layout (`banner` + `anykernel.sh`) to the clean Editorial Flagship style while keeping automatic `boot`/`dtbo` backups and flashing logic intact.

---

## [v1.2.1] - 2026-11-20

### Memory Management & Multitasking
- **mm/page_alloc:** Decouple `WMARK_LOW` from `watermark_scale_factor` when Android's `extra_free_kbytes` already supplies a low-watermark cushion (`~46 MB` `WMARK_LOW` / `~102 MB` `WMARK_HIGH` on 6 GB `miatoll`), eliminating `~95 MB` double-stacking that triggered premature `lmkd` kills while preserving the full `56 MB` `kswapd` runway (`MIN_WATERMARK_SCALE_FACTOR = 100`).
- **drivers/block/zram (`zram_drv.c`):** Enforce a pure-kernel `4 GiB` `zram0` disksize floor on `>=5 GiB` RAM `miatoll` variants while keeping fast `LZ4` compression and leaving `4 GiB` devices untouched, preventing early zRAM saturation and `<300 MB SwapFree` `lmkd` storms.
- **mm/compaction & kernel/sysctl:** Add Deep-Sleep-safe gentle order-4 (`64 KiB`) Proactive Compaction (`vm.compaction_proactiveness = 20`) running non-blocking `MIGRATE_ASYNC` passes with `2s..32s` exponential backoff, `WMARK_LOW` deferral, freezable sleep (`wait_event_freezable_timeout`, zero suspend wakeups), and zero `psi_memstall` inflation to eliminate `compact_stall`/`allocstall` UI micro-freezes.

### Haptics (`AW8624`)
- **drivers/misc/aw8624_haptic & dts/cust-atoll-idp:** Refine AW8624 perceptual gain curve (`LIGHT=0x44`, `MEDIUM=0x6C`, `STRONG=0x74`) and tune `wf_10` to `3300 mV` for firmer Back Gesture (`CLICK`/`TICK`) feedback without overdriven keyboard/timed rumble; fix and enable 5s-cached `ram_vbat_comp` across both `RAM_MODE` and `RAM_LOOP_MODE` with `0x80` non-clipping clamping, and update AW8624 selftests (`mock.c`) to verify voltage compensation and gain scaling.

---

## [v1.2.0] - 2026-11-19

### Memory Management & Multitasking
- **mm/page_alloc:** Raise `MIN_WATERMARK_SCALE_FACTOR` floor from `50` to `100` (~56 MB `kswapd` hysteresis runway alongside `extra_free_kbytes=30375`), giving `kswapd` headroom to absorb bursty allocations without triggering false `lmkd` low-watermark kills.
- **mm/vmscan & kernel/sysctl:** Lower default `vm_swappiness` from `100` to `60` and cap sysctl writes cleanly at `60` without returning errors so vendor `init.qcom.post_boot-atoll.sh` (`echo 100 > swappiness`) succeeds cleanly while preventing excessive zRAM thrashing.
- **mm/vmscan:** Enable MGLRU working-set protection by setting `lru_gen/min_ttl_ms` default to `1000` ms.
- **dts/atoll:** Expand reusable `linux,cma` region from `32 MiB` (`0x2000000`) to `64 MiB` (`0x4000000`) with zero idle RAM penalty to prevent CMA exhaustion during HDR camera bursts.

### Storage (`UFS 2.1`) & Anti-Stutter Writeback QoS
- **defconfig:** Enable block writeback throttling (`CONFIG_BLK_WBT=y`, `CONFIG_BLK_WBT_SQ=y`) for legacy single-queue UFS (`deadline`) to prevent background copy/archive writes from stalling foreground UI & SQLite reads.
- **mm/page-writeback & kernel/sysctl:** Bound writeback queues to `dirty_background_bytes = 32 MiB`, `dirty_bytes = 128 MiB`, `dirty_writeback_centisecs = 200`, and clamp `dirty_expire_centisecs` cleanly within `200..500` (`2..5s`) while preserving compatibility with ROM `init.rc` / `init.target.rc` writes; remove legacy `dirty_expire_centisecs_nosys` / `0444` workaround.
- **block/deadline:** Re-tune default parameters for flash UFS 2.1 (`read_expire = 100 ms`, `write_expire = 1500 ms`, `writes_starved = 4`, `fifo_batch = 8`, `front_merges = 0`).

### Deep Sleep & Power Supply
- **power/supply (`battery.c`, `smb1398-charger.c`):** Guard `pl_fcc_vote_callback()` and `smb1398_div2_cp_ilim_vote_cb()` `power_supply_changed()` notifications so `charge_pump_master` no longer storms userspace/wakeups while USB is unplugged; ignore `"main"` and `"cp_slave"` notifier events when `!usb_present` while keeping `"usb"` events instant for fast-charge plug-in; demote `pr_err` debug noise in `smb1398-charger.c` to `dev_dbg`.

### Thermal Management & `<50%` Sustained Performance
- **include/linux/thermal.h & dts/atoll-thermal:** Raise `THERMAL_MAX_TRIPS` to `20` and recalibrate `quiet-therm-step` with a smooth 2-stage Gold CPU curve (`45°C` / `2°C` hyst -> `1996.8 MHz`, `47°C` / `2°C` hyst -> `1708.8 MHz`), dedicated GPU trips (`46°C` -> `650 MHz`, `48°C` -> `565 MHz`, `2°C` hyst) decoupled from modem throttling, and tropical-friendly modem hysteresis (`45°C`/`47°C` with `2°C` hyst) while keeping `chg_trip0..6` fast-charging limits intact.

### Documentation, Build & CI
- Add comprehensive English `README.md` and `CHANGELOG.md`.
- Upgrade GitHub Actions CI to publish per-version releases (`/releases/tag/vX.Y.Z`) with dedicated changelogs, SHA-256 checksums, and `BLK_WBT` verification checks, and make `build.sh` derive zip version automatically from `CONFIG_LOCALVERSION`.

---

## [v1.1.1] - 2026-11-17

- **mm/page_alloc:** Set `watermark_scale_factor` default and floor to `50` (~28 MB `kswapd` hysteresis band) and clamp writes below `50` cleanly so `/vendor/bin/init.qcom.post_boot-atoll.sh` (`echo 1 > watermark_scale_factor`) succeeds without breaking kswapd watermarks (`dc38684d3692`, `c34966a383aa`).

---

## [v1.1.0] - 2026-11-17

- **mm/fork/mglru:** Fix MGLRU generation aging races and `memcg` migration races, reconcile empty generation counters cleanly, remove `kswapd_waiters` early bail so `kswapd` reclaims all the way to `WMARK_HIGH`, and re-enable MGLRU (`9f5e493df2b4`, `17b0be72c11c`).
- **sched/cpufreq:** Enable `CONFIG_PELT_UTIL_HALFLIFE_8=y`, remove the 20% lower-OPP hysteresis in `schedutil` `get_next_freq()`, clamp `stale_ns` to a 12 ms floor, and enable `SCHEDTUNE_BOOST_HOLD_ALL` for smoother 60Hz responsiveness (`fd9953670fe2`, `17b0be72c11c`).

---

## [v1.0.9] - 2026-11-17

- **mm:** Enable `CONFIG_VM_EVENT_COUNTERS` for detailed reclaim/swap/compaction `/proc/vmstat` telemetry (`0acf0beb3c88`).
- **mm/userfaultfd:** Commit memcg charge before LRU insertion (`730151d6919e`).
- **build/ci:** Update release packaging to `v1.0.9` (`1006fc13bc67`).

---

## [v1.0.8] - 2026-11-17

- **init/build:** Derive `init_uts_ns` release and `linux_banner` dynamically from `CONFIG_LOCALVERSION` under `CONFIG_FAKE_UNAME_5_15`, drop stale `-kinesis-omega-bpf` suffix, and verify expected UTS release in CI (`5d17c73245b4`).
- **bpf:** Avoid `ksize(NULL)` warning in `copy_array()` (`871d500c50dc`).
- **drivers/haptics:** Extend AW8624 `stop_delay` poll budget to 300 iterations (`14cecf95268c`).

---

## [v1.0.7] - 2026-11-17

- **sched/arm64:** Disable BORE, restore QTI EAS Kryo-465 energy/capacity model, boost util, and set `HZ=300` (`2ae7f7fd574d`).
- **mm/android:** Temporarily disable legacy MGLRU pending race fixes, balance anon/file reclaim, and use `kvzalloc` for Android Binder (`a3360e19b662`).
- **thermal:** Add 2-step GPU curve, skin trip hysteresis, and `step_wise` `THERMAL_TREND_STABLE` fix (`21e00593ae33`).
- **drivers:** Balance AW8624 HAL `FF_GAIN` keyboard haptics, speed up stop polling, and quiet default UFS debug logs (`bb4e50a18e79`).
- **ci:** Configure standalone `bagaasadit/Flow-Kernel` `main` CI workflow (`14a4b34fdac9`).
