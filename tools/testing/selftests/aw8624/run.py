#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Compile selected actual AW8624 driver functions against userspace mocks."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
DRIVER = ROOT / "drivers/misc/aw8624_haptic/aw8624.c"
DRV_DRIVER = ROOT / "drivers/misc/drv2624_haptic/drv2624.c"
PARSE_RTP = ROOT / "drivers/misc/drv2624_haptic/parse_rtp.c"
source = DRIVER.read_text()
drv_source = DRV_DRIVER.read_text()
parse_rtp_source = PARSE_RTP.read_text()
if re.search(r"(?m)^\s*#\s*define\s+DEBUG\b", drv_source):
    raise RuntimeError("drv2624.c must not define DEBUG (causes unconditional dmesg spam)")
parse_rtp_marker = "static DEFINE_SPINLOCK(rtp_lock);"
if parse_rtp_marker not in parse_rtp_source:
    raise RuntimeError("parse_rtp.c missing rtp_lock marker")
parse_rtp_body = parse_rtp_marker + parse_rtp_source.split(parse_rtp_marker, 1)[1]
MOCKS = [(Path(__file__).with_name("mock.c"), source),
         (Path(__file__).with_name("lifetime.c"), source),
         (Path(__file__).with_name("files.c"), source),
         (Path(__file__).with_name("drv2624.c"), drv_source)]
header = (ROOT / "drivers/misc/aw8624_haptic/aw8624.h").read_text()
def extract_define(header_source, name):
    match = re.search(r"(?m)^#define\s+" + re.escape(name) + r"\s+[^\n]+$", header_source)
    if not match:
        raise RuntimeError("cannot find " + name)
    return match.group(0)

default_duration = extract_define(header, "AW8624_DEFAULT_PLAYBACK_MS")
header_defines = "\n".join(extract_define(header, name) for name in [
    "AW8624_RAM_SAMPLES_PER_MS",
    "AW8624_RAM_DUR_MARGIN_MS",
    "AW8624_RAM_DOUBLE_WAIT_MS",
    "AW8624_STOP_FAST_POLLS",
    "AW8624_STOP_MAX_POLLS",
    "AW8624_VBAT_CACHE_MS",
    "AW8624_VBAT_REFRESH_DELAY_MS",
    "AW8624_RAM_CACHE_SEQ0",
    "AW8624_RAM_CACHE_SEQ1",
    "AW8624_RAM_CACHE_SEQ2",
    "AW8624_RAM_CACHE_SEQ3",
    "AW8624_RAM_CACHE_LOOP0",
    "AW8624_RAM_CACHE_LOOP1",
    "AW8624_RAM_CACHE_GAIN",
    "AW8624_RAM_CACHE_SYSCTRL",
    "AW8624_RAM_CACHE_SYSINTM",
])
gain_defines = "\n".join(extract_define(source, name) for name in [
    "AW8624_GAIN_FULL",
    "AW8624_GAIN_LIGHT",
    "AW8624_GAIN_MEDIUM",
    "AW8624_GAIN_STRONG",
])
ram_cache_struct = re.search(r"struct aw8624_ram_cache \{.*?\n\};", header, re.S)
if not ram_cache_struct:
    raise RuntimeError("cannot find struct aw8624_ram_cache")

def extract(driver_source, name):
    pattern = r"(?m)^static [^\n]*\b" + re.escape(name) + r"\s*\([^;]*?\)\s*\{"
    match = re.search(pattern, driver_source)
    if match is None:
        raise RuntimeError("cannot find " + name)
    start, depth = driver_source.index("{", match.start()), 0
    for end in range(start, len(driver_source)):
        if driver_source[end] == "{":
            depth += 1
        elif driver_source[end] == "}":
            depth -= 1
            if depth == 0:
                return driver_source[match.start():end + 1]
    raise RuntimeError("unterminated " + name)

table = re.search(r"static char aw8624_rtp_name\[\]\[AW8624_RTP_NAME_MAX\] = \{.*?\n\};", source, re.S)
if not table:
    raise RuntimeError("cannot find RTP filename table")
with tempfile.TemporaryDirectory(prefix="aw8624-test-") as temp:
    pie_flags = ["-fPIE", "-pie"] if os.path.exists("/system/bin/linker64") else ["-no-pie"]
    flags = ["-std=gnu11", "-O1", "-g", "-pthread", "-Wall", "-Wextra",
             "-Wno-unused-parameter", "-Wno-sign-compare", "-Wno-unused-function",
             "-fsanitize=address,undefined", "-fno-omit-frame-pointer", *pie_flags]
    repeats = int(os.environ.get("AW8624_TEST_REPEATS", "1"))
    if repeats < 1:
        raise ValueError("AW8624_TEST_REPEATS must be at least 1")
    for template, driver_source in MOCKS:
        mock = re.sub(r"/\* EXTRACT ([a-zA-Z0-9_]+) \*/",
                      lambda m: extract(driver_source, m.group(1)), template.read_text())
        mock = mock.replace("/* EXTRACT_PARSE_RTP_BODY */", parse_rtp_body)
        mock = mock.replace("/* EXTRACT_RTP_TABLE */", table.group(0))
        mock = mock.replace("/* EXTRACT_PLAYBACK_DEFAULT */", default_duration)
        mock = mock.replace("/* EXTRACT_HEADER_DEFINES */", header_defines)
        mock = mock.replace("/* EXTRACT_GAIN_DEFINES */", gain_defines)
        mock = mock.replace("/* EXTRACT_RAM_CACHE_STRUCT */", ram_cache_struct.group(0))
        cfile, exe = Path(temp) / template.name, Path(temp) / template.stem
        cfile.write_text(mock)
        subprocess.run([os.environ.get("CC", "cc"), *flags, str(cfile), "-o", str(exe)], check=True)
        for i in range(repeats):
            subprocess.run([str(exe)], check=True,
                           stdout=None if i == repeats - 1 else subprocess.DEVNULL)
    if repeats > 1:
        print(f"All four tests passed {repeats} times each")
