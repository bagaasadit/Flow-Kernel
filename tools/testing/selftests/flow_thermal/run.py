#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Run Flow 2.5-rc8 extracted-code thermal fallback C tests (gnu89 + ASan/UBSan)."""
from __future__ import annotations
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
HERE = Path(__file__).resolve().parent


def extract_function(source: str, name: str) -> str:
    pattern = r"(?m)^(?:static\s+)?[^\n;]*\b" + re.escape(name) + r"\s*\([^;]*?\)\s*\{"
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


def extract_fallback_body(source: str) -> str:
    start_marker = "#define FLOW_POLL_MS"
    end_marker = "late_initcall(flow_thermal_fallback_init);"
    if start_marker not in source or end_marker not in source:
        raise RuntimeError("flow_thermal_fallback.c markers missing")
    body = source.split(start_marker, 1)[1].split(end_marker, 1)[0]
    return start_marker + body


def run_c_tests() -> None:
    step_src = (ROOT / "drivers/thermal/step_wise.c").read_text()
    of_src = (ROOT / "drivers/thermal/of-thermal.c").read_text()
    fb_src = (ROOT / "drivers/thermal/flow_thermal_fallback.c").read_text()
    smb5_src = (ROOT / "drivers/power/supply/qcom/smb5-lib.c").read_text()

    code = (HERE / "thermal_fallback_test.c").read_text()
    code = re.sub(
        r"/\* EXTRACT_STEPWISE ([a-zA-Z0-9_]+) \*/",
        lambda m: extract_function(step_src, m.group(1)),
        code,
    )
    code = re.sub(
        r"/\* EXTRACT_OF_THERMAL ([a-zA-Z0-9_]+) \*/",
        lambda m: extract_function(of_src, m.group(1)),
        code,
    )
    code = re.sub(
        r"/\* EXTRACT_SMB5 ([a-zA-Z0-9_]+) \*/",
        lambda m: extract_function(smb5_src, m.group(1)),
        code,
    )
    code = code.replace("/* EXTRACT_FALLBACK_BODY */", extract_fallback_body(fb_src))

    pie_flags = ["-fPIE", "-pie"] if os.path.exists("/system/bin/linker64") else ["-no-pie"]
    asan_flags = [
        "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
        "-Wno-unused-parameter", "-Wno-unused-function",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        *pie_flags,
    ]
    gnu89_flags = [
        "-std=gnu89", "-c", "-Wall", "-Wextra",
        "-Wdeclaration-after-statement", "-Werror=strict-prototypes",
        "-Werror=incompatible-pointer-types", "-Werror=implicit-int",
        "-Werror", "-Wno-unused-parameter", "-Wno-unused-function",
    ]
    cc = os.environ.get("CC", "cc")
    repeats = int(os.environ.get("FLOW_THERMAL_TEST_REPEATS", "1"))
    if repeats < 1:
        raise ValueError("FLOW_THERMAL_TEST_REPEATS must be >= 1")

    with tempfile.TemporaryDirectory(prefix="flow-thermal-c-") as tmp:
        tmp_path = Path(tmp)

        # Verify extracted kernel code compiles strictly under Linux 4.14 gnu89 flags
        gnu89_c = tmp_path / "thermal_fallback_gnu89.c"
        gnu89_c.write_text(
            code.split("/* TEST HARNESS (split marker for gnu89 compilation check) */")[0]
        )
        subprocess.run(
            [cc, *gnu89_flags, str(gnu89_c), "-o", str(tmp_path / "thermal_fallback_gnu89.o")],
            check=True,
        )

        # Compile and run full ASan+UBSan test suite
        cfile = tmp_path / "thermal_fallback_test.c"
        exe = tmp_path / "thermal_fallback_test"
        cfile.write_text(code)
        subprocess.run([cc, *asan_flags, str(cfile), "-o", str(exe)], check=True)
        for i in range(repeats):
            subprocess.run(
                [str(exe)],
                check=True,
                stdout=None if i == repeats - 1 else subprocess.DEVNULL,
            )


def run_build_wiring_checks() -> None:
    makefile = (ROOT / "drivers/thermal/Makefile").read_text()
    assert re.search(
        r"^ifeq \(\$\(CONFIG_THERMAL\),y\)\n"
        r"obj-\$\(CONFIG_THERMAL_OF\)\s*\+=\s*flow_thermal_fallback\.o\n"
        r"endif$",
        makefile,
        re.M,
    ), "drivers/thermal/Makefile missing guarded flow_thermal_fallback.o"

    fb_src = (ROOT / "drivers/thermal/flow_thermal_fallback.c").read_text()
    assert "enable_irq_wake" not in fb_src, "fallback must never register wake IRQs"
    assert "wakeup_source" not in fb_src and "__pm_stay_awake" not in fb_src, (
        "fallback must never hold wakeup sources"
    )
    assert "INIT_DEFERRABLE_WORK" in fb_src
    assert "system_freezable_power_efficient_wq" in fb_src
    assert "IS_BUILTIN(CONFIG_DRM_MSM)" in fb_src
    assert "CONFIG_MSM_DRM_NOTIFY" not in fb_src
    assert "POWER_SUPPLY_PROP_CHARGING_ENABLED" in fb_src
    assert "POWER_SUPPLY_STATUS_FULL" in fb_src

    smb5_src = (ROOT / "drivers/power/supply/qcom/smb5-lib.c").read_text()
    get_fn = extract_function(smb5_src, "smblib_get_prop_battery_charging_enabled")
    set_fn = extract_function(smb5_src, "smblib_set_prop_battery_charging_enabled")
    assert "is_client_vote_enabled(chg->chg_disable_votable" in get_fn and "USER_VOTER" in get_fn, (
        "smblib_get_prop_battery_charging_enabled must report !USER_VOTER on chg_disable_votable"
    )
    assert "vote(chg->chg_disable_votable, USER_VOTER" in set_fn, (
        "smblib_set_prop_battery_charging_enabled must vote USER_VOTER on chg_disable_votable"
    )
    assert "vote(chg->cp_disable_votable, BATT_CHG_DISABLE_VOTER" in set_fn, (
        "smblib_set_prop_battery_charging_enabled must vote dedicated BATT_CHG_DISABLE_VOTER on cp_disable_votable"
    )
    assert "vote(chg->cp_disable_votable, USER_VOTER" not in set_fn, (
        "smblib_set_prop_battery_charging_enabled must NOT clobber smb1390/smb1398 CP_ENABLE USER_VOTER"
    )
    assert "CHARGING_ENABLE_CMD_REG" not in set_fn, (
        "smblib_set_prop_battery_charging_enabled must not bypass chg_disable_votable"
    )
    direct_cmd_writes = re.findall(r"smblib_masked_write\([^;]*CHARGING_ENABLE_CMD_REG", smb5_src)
    assert len(direct_cmd_writes) == 1, (
        f"expected CHARGING_ENABLE_CMD_REG to be written only via chg_disable_votable callback, found {len(direct_cmd_writes)}"
    )
    print("flow_thermal_fallback + smb5 votable build wiring & zero-wakeup invariants passed")


if __name__ == "__main__":
    run_c_tests()
    run_build_wiring_checks()
