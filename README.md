<p align="center">
  <img src="assets/banner.jpg" alt="Flow 2.5 Helios — MIATOLL KERNEL" width="100%">
</p>

# Flow 2.5 Helios — Custom Linux Kernel for Xiaomi `miatoll` (SM7125)

Precision-tuned **`Image.gz`-only Zero-DTB** Linux `4.14.357` kernel (`5.15.207` UTS) for Xiaomi Snapdragon 720G (`miatoll`: `curtana`, `curtana_in_rf`, `joyeuse`, `excalibur`, `gram`), engineered for **anti-aging multitasking, instant UI/GPU responsiveness, universal haptics, thermal stability, kernel security hardening, and daily battery efficiency**.

[![Releases](https://img.shields.io/github/v/release/bagaasadit/Flow-Kernel?label=Latest%20Release&style=flat-square)](https://github.com/bagaasadit/Flow-Kernel/releases)
[![Build Status](https://img.shields.io/github/actions/workflow/status/bagaasadit/Flow-Kernel/build-kernel.yml?branch=main&label=CI%20Build&style=flat-square)](https://github.com/bagaasadit/Flow-Kernel/actions/workflows/build-kernel.yml)

---

## Supported Devices & Compatibility

| Item | Details |
|---|---|
| **Platform** | Qualcomm SM7125 (`atoll` / Snapdragon 720G) |
| **Devices** | `curtana`, `curtana_in_rf`, `joyeuse`, `excalibur`, `gram` (`miatoll`) |
| **Android Versions** | Android 11 – Android 17 (AOSP Linux 4.14 OSS Vendor; not for MIUI/HyperOS) |
| **Kernel Base** | Linux `4.14.357` (`5.15.207-Flow-2.5-Helios` UTS · Zero-DTB `Image.gz`-only) |
| **Root & Flavors** | **`BakaSU`** (`v4.2.0-rc3` + `SUSFS` + `NoMount`) or **`Vanilla`** (Non-KSU / Magisk OK) |

* **BakaSU Manager APK:** [`BakaSU_v4.2.0-rc3_35252-arm64-v8a-release.apk`](https://github.com/bagaasadit/Flow-Kernel/releases/download/v2.5/BakaSU_v4.2.0-rc3_35252-arm64-v8a-release.apk)
* **Companion Module (Optional):** [Flow Engine (`v2.5.9`)](https://github.com/bagaasadit/Flow-Engine) — [`Flow-Engine-v2.5.9.zip`](https://github.com/bagaasadit/Flow-Engine/releases/download/v2.5.9/Flow-Engine-v2.5.9.zip)

---

## Architecture & Engineering Highlights (`Flow 2.5 Helios`)

1. **Zero-DTB Universal Architecture (`Image.gz`-only)**
   * Preserves every ROM's stock `dtb` and `dtbo` untouched across AOSP 11–17 builds via pure-C runtime overrides — auto-detecting `freq-energy-model`, `extcon`/`dwc3` probe-defer safety, and an idle-silent **`+1.5°C` `quiet-therm-step` skin & charging thermal fallback** (compatible with both `33W PPS` and `18W QC` chargers).
2. **`M4a-Hardened` Anti-Aging Memory & `5 GiB` zRAM**
   * Two-pass `oom_score_adj`-aware reclaim (`mm/vmscan.c`, `mm/memcontrol.h`) keeps foreground/UI cgroups (`SystemUI`, `Launcher3`, IME) resident while draining empty/stale `uid_*` cgroups — hardened with direct-reclaim Pass-1 bypass, Pass-1 slab priority freeze, `WMARK_LOW` bail-out, `PGREFILL` abort, `protect_has_eligible`, exact TTL tracking, and `DEFAULT_WATERMARK_SCALE_FACTOR = 125`.
   * Pure-kernel `5 GiB` LZ4 `zram0` floor on `>= 5 GiB` RAM devices (`4 GiB` devices untouched) with bounded `zs_shrinker_scan()` (`__zs_compact_pool`), `CONFIG_ZRAM_WRITEBACK=y`, `CONFIG_CRYPTO_ZSTD=y`, unlocked MGLRU (`vm_swappiness = 100`, `lru_gen/min_ttl_ms = 2000`), `vfs_cache_pressure = 60`, and `pageblock_order` (`order-3`) budgeted proactive compaction with cursor persistence and `WMARK_HIGH` yield gating.
3. **Adreno 618 `G4a-Hardened` GPU & On-Demand `DDR 2133 MHz`**
   * Adds `G4a-Hardened` `267 → 355 MHz` valley-escape assist in `msm-adreno-tz` eliminating idle-to-burst ramp lag (`T7` GPU ramp `503 ms → ~102 ms`) while retaining the `MIN_BUSY` idle-latch fix (`98.1%` idle residency `<= 270 MHz`) and stock Qualcomm GMU `qcom,no-nap;` (hardware IFPC).
   * Sets `750 MHz` default bus vote to `11` (`DDR 1804 MHz`) with `bus-max = 12` (`DDR 2133 MHz`, `8137 MiB/s`) unlocked on demand for heavy gaming; exposes read-only RPMh voltage tables at `/sys/class/kgsl/kgsl-3d0/flowx_arc`.
4. **Universal Haptics (`AW8624` & `DRV2624`)**
   * `AW8624`: fast-path I2C register cache, `500 ms` warm-standby, `+7%` calibrated gain tiers, `SYSCTRL`/`SYSINTM` warm-idle UVLO IRQ elimination, and restored `40 ms` `CLICK` tail.
   * `DRV2624`: timing, race, diagnostic/reload, RTP replay/concurrency fixes, and shared `drv2624_scale_gain` helper.
5. **Charging, Deep Sleep `s2idle` & Hardened Runtime Integrity**
   * `SMB5` `BATT_CHG_DISABLE_VOTER` coexistence fix and `33W PPS` `CP_DISABLE` C2 deep-idle gap fix, paired with `smp2p_sleepstate` `AWAKE_BIT` notification and `smb1398` wakeup-storm guards during `s2idle`.
   * `CONFIG_ARM64_LSE_ATOMICS=y` (ThinLTO-safe), guard-paged `CONFIG_VMAP_STACK=y`, and full upstream security/audit hardening (`AUDITSYSCALL=y`, `HARDEN_BRANCH_PREDICTOR=y`, `SLAB_FREELIST_HARDENED=y`, `SLAB_FREELIST_RANDOM=y`, `HARDENED_USERCOPY=y`, `BUG_ON_DATA_CORRUPTION=y`, `DEBUG_KERNEL=y`, `FTRACE=y`, `BPF_EVENTS=y`).
6. **A/B-Validated EAS PELT Scheduler Defaults & Uclamp Fix**
   * Defaults to `sched_bore = 0` (`BORE 5.1.0` with `PF_KSWAPD` exemption stays compiled in with `unlikely(sched_bore)` hints and runtime sysctl toggle), `sched_autogroup_enabled = 0`, EAS PELT (8 ms halflife) migration margins **`55% / 45%`** (`sched_util_clamp_min_rt_default = 384`), Silver `down_rate_limit_us = 8000` µs (`Gold = 30000` µs), and fixed child cgroup `alloc_uclamp_sched_group()`.

---

## Runtime Controls

| Node | Values | Description |
|---|---|---|
| `/proc/sys/kernel/sched_bore` | `0` / `1` *(default: `0`)* | Toggle BORE 5.1.0 burst-oriented scheduling at runtime. |
| `/proc/sys/kernel/sched_bore_exempt_kswapd` | `0` / `1` *(default: `1`)* | Toggle `PF_KSWAPD` (`kswapd0`) burst-penalty exemption. |
| `/sys/class/kgsl/kgsl-3d0/flowx_arc` | Read-only | Inspect RPMh `gfx.lvl`, `cx.lvl`, and `mx.lvl` VLVL tables. |

---

## Official Companion Module — Flow Engine

**[Flow Engine](https://github.com/bagaasadit/Flow-Engine)** (`Magisk` / `KernelSU` / `BakaSU` / `APatch`) is officially synced with **Flow 2.5 Helios**: when installed on Flow Kernel, it automatically leaves the kernel's validated scheduler, zRAM, MGLRU, GPU, and thermal defaults untouched (`flow_default` profile) while adding:

* **Zero-Root Companion App & 6 Quick Settings Tiles** (loopback IPC only; zero storage permissions; Root Manager WebUI also supported).
* **Power & 1 Hz Live Telemetry:** Automatic Charging / Discharging chart switch on USB plug/unplug, Adaptive Hardware Bypass Charging, Charge Limit, Thermal Cooldown, Battery Saver, and Scheduled Auto-Sleep.
* **Storage Explorer & Smart Cleaner:** Multi-volume browsing (Internal + SD Card), Recycle Bin toggle, proportional size analyzer, per-app storage management, and 5-engine Smart Cleaner.
* **System Guard (`OFF` by default):** Dual-Mode System Adblock (Private DNS default + zero-mount Local Hosts via SUSFS), Per-App Firewall (`iptables`, zero VPN slot), and App Control (boot auto-start blocker, `AppOps`, safe Debloater).
* **Device Tuning & OTA Updates:** Optional KCAL color presets, runtime FabricatedOverlay Scroll/Touch tuning, Game Booster, Hibernator, and built-in root-manager OTA updates.

Download: [`Flow-Engine-v2.5.9.zip`](https://github.com/bagaasadit/Flow-Engine/releases/download/v2.5.9/Flow-Engine-v2.5.9.zip)

---

## Forensic Data-Driven Engineering & Testing

**Flow 2.5 Helios** is built strictly from **forensic telemetry data** — never from guesswork, subjective impressions, or placebo tweaks. Every subsystem change is isolated and validated through controlled same-boot A/B and balanced ABBA testing paired with continuous hardware-level profiling (`FlowMonitor` / `FlowBench`):

* **UI, Scheduler & Frequency Forensics:** Per-app frame-pacing and jank latency (`>34 ms` / `>50 ms`), `SurfaceFlinger` / `SystemUI` / Launcher smoothness, and per-cluster `cpufreq` residency.
* **Memory, Storage & Multitasking Forensics:** `/proc/vmstat` reclaim/compaction counters, `zRAM` pressure, `lmkd` kill reasons, hot-resume app retention, and UFS `PSI_IO` latency.
* **Thermal, Power & Deep Sleep Forensics:** Fanless sustained CPU throttling traces, `quiet-therm-step` trip/cooling-device state logs, battery/PCB thermals, `s2idle` Deep Sleep residency, wakeup/IRQ storm audits, and multi-cycle full drain + `dmesg` error checks.

Any tweak that fails to show a measurable benefit in raw forensic data — or introduces thermal, reclaim, or stability regressions — is rejected or reverted.

---

## Installation & Module Compatibility

1. Reboot to Recovery (OrangeFox / TWRP).
2. *(Recommended)* Create manual backups of `boot` and `dtbo` — AnyKernel3 also creates an automatic pre-Flow backup of `boot` to `/sdcard/backup_boot_pre_flow.img` when `/data` is mounted (replacing 0-byte preexisting files and skipping overwrites on Flow-to-Flow upgrades).
3. Flash `Flow-2.5-Helios-miatoll-BakaSU.zip` (or `-Vanilla.zip` for Magisk / unrooted ROMs; Zero-DTB **`Image.gz`-only**, preserving ROM `dtb` & `dtbo` untouched) and reboot.
   * *Upgrading from pre-Zero-DTB `Flow 2.0` / `2.1`?* Restore your ROM's stock `boot.img` first so your boot image holds the ROM's original DTB, then flash `Flow 2.5 Helios`.

> **Module Compatibility Notice:**
> **[Flow Engine](https://github.com/bagaasadit/Flow-Engine) is the only officially synced companion module** for Flow Kernel. **Do NOT stack third-party kernel or system tuning modules** (scheduler, CPU/GPU, memory, or sleep tweak scripts and all-in-one tweak packs) on top of Flow Kernel. Overriding validated scheduler, memory, or thermal parameters frequently causes lockscreen freezes, excessive heat, or battery drain.

---

## Disclaimer (DWYOR — Do With Your Own Risk)

> **DWYOR — Do With Your Own Risk.**  
> Custom kernels modify low-level hardware scheduling, thermal, power, and memory behavior. Although **Flow 2.5 Helios** is validated through extensive forensic telemetry and controlled benchmarking on `Redmi Note 9 Pro (joyeuse, 6 GB / 64 GB)` running `Project Infinity-X 4.3 OFFICIAL (Android 17)`, device silicon variance and ROM differences always exist. Always verify compatibility with your ROM/setup and keep verified Recovery backups of your `boot`, `dtbo`, and important data before flashing. The maintainer assumes no liability for bootloops, data loss, hardware damage, or Play Integrity / banking changes.

---

## Credits & License

* **Upstream Kernel Lineage:** **Sixfaced** ([`NothingNormal`](https://github.com/NothingNormal) / `rkmandilwar-rgb`) & **BlackHole** (`kim_chi_96` / `arshad-jamil33`) — full git commit history preserved
* **Kernel & Platform Base:** Linux Kernel contributors & Qualcomm CAF / LineageOS `msm-4.14` (`atoll` / `miatoll`)
* **Root & Hiding:** [Baka-SU / BakaSU](https://github.com/Baka-SU/BakaSU) & SUSFS contributors
* **Toolchain, Packaging & Subsystems:** Neutron Toolchains, `osm0sis` (`AnyKernel3`), Masahito Suzuki (`firelzrd` — BORE Scheduler), and upstream MGLRU / BBRv3 / `BLK_WBT` authors
* **AI Engineering Partner:** **Google Gemini** (Antigravity) — telemetry analysis, A/B validation, kernel/subsystem debugging, and documentation
* **License:** GNU General Public License v2.0 (**GPLv2**) — see [COPYING](COPYING).
