#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Run Flow 2.5-rc10 extracted-code M4a-Hardened vmscan C tests (gnu89 + ASan/UBSan)."""
from __future__ import annotations
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
HERE = Path(__file__).resolve().parent


def extract_function(source: str, name: str) -> str:
    pattern = r"(?m)^(?:static\s+(?:inline\s+)?)?[a-zA-Z_][^\n;*]*\*?\s*\b" + re.escape(name) + r"\s*\([^;]*?\)\s*\{"
    match = re.search(pattern, source)
    if match is None:
        raise RuntimeError(f"cannot find function {name}")
    start = source.index("{", match.start())
    depth = 0
    for end in range(start, len(source)):
        ch = source[end]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return source[match.start():end + 1]
    raise RuntimeError(f"unterminated function {name}")


def run_c_tests() -> None:
    vmscan_src = (ROOT / "mm/vmscan.c").read_text()
    memcg_src = (ROOT / "include/linux/memcontrol.h").read_text()

    code = (HERE / "vmscan_pass1_test.c").read_text()
    code = re.sub(
        r"/\* EXTRACT_VMSCAN ([a-zA-Z0-9_]+) \*/",
        lambda m: extract_function(vmscan_src, m.group(1)),
        code,
    )
    code = re.sub(
        r"/\* EXTRACT_MEMCONTROL ([a-zA-Z0-9_]+) \*/",
        lambda m: extract_function(memcg_src, m.group(1)),
        code,
    )

    pie_flags = ["-fPIE", "-pie"] if os.path.exists("/system/bin/linker64") else ["-no-pie"]
    asan_flags = [
        "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
        "-Wno-unused-parameter", "-Wno-unused-function",
        "-Wno-sign-compare", "-Wno-unused-but-set-variable",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        *pie_flags,
    ]
    gnu89_flags = [
        "-std=gnu89", "-c", "-Wall", "-Wextra",
        "-Wdeclaration-after-statement", "-Werror=strict-prototypes",
        "-Werror=incompatible-pointer-types", "-Werror=implicit-int",
        "-Werror", "-Wno-unused-parameter", "-Wno-unused-function",
        "-Wno-sign-compare", "-Wno-unused-but-set-variable",
    ]
    cc = os.environ.get("CC", "cc")
    repeats = int(os.environ.get("FLOW_MM_TEST_REPEATS", "1"))
    if repeats < 1:
        raise ValueError("FLOW_MM_TEST_REPEATS must be >= 1")

    with tempfile.TemporaryDirectory(prefix="flow-mm-c-") as tmp:
        tmp_path = Path(tmp)

        # Verify extracted kernel code compiles strictly under Linux 4.14 gnu89 flags
        # for both default (MEMCG=1, LRU_GEN=1) and disabled (MEMCG=0, LRU_GEN=0) configs
        gnu89_c = tmp_path / "vmscan_pass1_gnu89.c"
        gnu89_c.write_text(
            code.split("/* TEST HARNESS (split marker for gnu89 compilation check) */")[0]
        )
        for cfg_flags in ([], ["-DCONFIG_MEMCG=0", "-DCONFIG_LRU_GEN=0"]):
            subprocess.run(
                [cc, *gnu89_flags, *cfg_flags, str(gnu89_c),
                 "-o", str(tmp_path / "vmscan_pass1_gnu89.o")],
                check=True,
            )

        # Compile and run full ASan+UBSan test suite
        cfile = tmp_path / "vmscan_pass1_test.c"
        exe = tmp_path / "vmscan_pass1_test"
        cfile.write_text(code)
        subprocess.run([cc, *asan_flags, str(cfile), "-o", str(exe)], check=True)
        for i in range(repeats):
            subprocess.run(
                [str(exe)],
                check=True,
                stdout=None if i == repeats - 1 else subprocess.DEVNULL,
            )


def run_source_invariants() -> None:
    vmscan_src = (ROOT / "mm/vmscan.c").read_text()
    memcg_src = (ROOT / "include/linux/memcontrol.h").read_text()
    page_alloc_src = (ROOT / "mm/page_alloc.c").read_text()

    assert re.search(r"^#define DEFAULT_WATERMARK_SCALE_FACTOR 125$", page_alloc_src, re.M), (
        "1-variable discipline violated: DEFAULT_WATERMARK_SCALE_FACTOR must stay 125"
    )
    assert re.search(r"^int sysctl_reclaim_protect_adj __read_mostly = 900;$", vmscan_src, re.M)
    assert re.search(r"^#define RECLAIM_PASS1_MAX_ROUNDS[ \t]+15([ \t]|$)", vmscan_src, re.M)
    assert "sc->protect_reclaim ? NULL : &reclaim" in vmscan_src

    adj_fn = extract_function(memcg_src, "mem_cgroup_reclaim_adj")
    assert "subtree_control" not in adj_fn and "css_has_online_children" not in adj_fn

    # F-M1 #1: Direct reclaim must not run Pass 1, and should_continue_reclaim has no dead Pass-1 guard
    shrink_zones_fn = extract_function(vmscan_src, "shrink_zones")
    do_try_fn = extract_function(vmscan_src, "do_try_to_free_pages")
    should_cont_fn = extract_function(vmscan_src, "should_continue_reclaim")
    assert "protect_reclaim" not in shrink_zones_fn, "shrink_zones must bypass M4a Pass 1"
    assert "protect_reclaim" not in do_try_fn, "do_try_to_free_pages must bypass M4a Pass 1"
    assert "protect_reclaim" not in should_cont_fn, "should_continue_reclaim must not carry dead Pass-1 code"

    # F-M1 #2: Global and unprotected-memcg shrink_slab must run during Pass 1
    shrink_node_fn = extract_function(vmscan_src, "shrink_node")
    assert re.search(
        r"if \(global_reclaim\(sc\)\)\s*\n\s*shrink_slab\(sc->gfp_mask,\s*pgdat->node_id,\s*NULL,",
        shrink_node_fn,
    ), "shrink_node must run global shrink_slab during Pass 1"
    assert re.search(
        r"if \(memcg\)\s*\n\s*shrink_slab\(sc->gfp_mask,\s*pgdat->node_id,\s*\n?\s*memcg,",
        shrink_node_fn,
    ), "shrink_node must run per-memcg shrink_slab on unprotected memcgs during Pass 1"
    assert "global_reclaim(sc) && !sc->protect_reclaim" not in shrink_node_fn
    assert "memcg && !sc->protect_reclaim" not in shrink_node_fn

    # F-M1 #3: balance_pgdat WMARK_LOW + order bail-out + anti-freeze LRU check + memcg_low_skipped reset
    wmark_fn = extract_function(vmscan_src, "pgdat_wmark_ok")
    balanced_fn = extract_function(vmscan_src, "pgdat_balanced")
    balance_fn = extract_function(vmscan_src, "balance_pgdat")
    assert "zone->watermark[wmark]" in wmark_fn and "mark == -1" in wmark_fn
    assert "pgdat_wmark_ok(pgdat, order, classzone_idx, WMARK_HIGH)" in balanced_fn
    assert "pgdat_wmark_ok(pgdat, 0, classzone_idx, WMARK_LOW)" in balance_fn
    assert "PAGE_ALLOC_COSTLY_ORDER" in balance_fn
    assert "sc.order > 0" in balance_fn
    assert "sc.memcg_low_skipped = 0;" in balance_fn
    assert "!sc.protect_lru_reclaimed" in balance_fn

    # F-M1 #4: exact TTL tracking in lru_gen_shrink_lruvec + reclaim_pass1_memcg_eligible()
    ttl_shrink_fn = extract_function(vmscan_src, "lru_gen_shrink_lruvec")
    assert "sc->protect_ttl_skipped = 1;" in ttl_shrink_fn
    assert "reclaim_pass1_memcg_eligible(" in shrink_node_fn
    assert "sc->protect_lru_reclaimed = 1;" in shrink_node_fn
    assert "lru_pages >= (1UL << RECLAIM_PASS1_MIN_PRIORITY)" not in shrink_node_fn

    print("mm/vmscan M4a-Hardened F-M1 source invariants passed")


if __name__ == "__main__":
    run_c_tests()
    run_source_invariants()
