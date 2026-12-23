#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Run Flow 2.5-rc7 extracted-code C tests (ASan+UBSan) and AnyKernel3 script tests."""
from __future__ import annotations
from pathlib import Path
import gzip
import os
import platform
import re
import shutil
import stat
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
HERE = Path(__file__).resolve().parent
_PRERELEASE_MARKER_RE = re.compile(
    r"(?i:[-_.](?:rc|beta|alpha|test))(?:[0-9._-]|[A-Z]|(?i:helios)|$)"
)


def _validate_localversion(localver: str) -> str:
    flow_id = localver.removeprefix("-Flow-")
    assert flow_id != localver and flow_id, f"unexpected CONFIG_LOCALVERSION={localver!r}"
    if _PRERELEASE_MARKER_RE.search(localver):
        assert "helios" not in localver.lower(), (
            f"forbidden release codename in pre-release localversion {localver!r}"
        )
    return flow_id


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


def run_c_tests() -> None:
    energy_src = (ROOT / "kernel/sched/energy.c").read_text()
    extcon_src = (ROOT / "drivers/extcon/extcon.c").read_text()
    dwc3_src = (ROOT / "drivers/usb/dwc3/dwc3-msm.c").read_text()

    pie_flags = ["-fPIE", "-pie"] if os.path.exists("/system/bin/linker64") else ["-no-pie"]
    flags = [
        "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
        "-Wno-unused-parameter", "-Wno-unused-function",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        *pie_flags,
    ]
    repeats = int(os.environ.get("FLOW_RC7_TEST_REPEATS", "1"))
    if repeats < 1:
        raise ValueError("FLOW_RC7_TEST_REPEATS must be >= 1")

    with tempfile.TemporaryDirectory(prefix="flow-rc7-c-") as tmp:
        tmp_path = Path(tmp)

        energy_code = re.sub(
            r"/\* EXTRACT ([a-zA-Z0-9_]+) \*/",
            lambda m: extract_function(energy_src, m.group(1)),
            (HERE / "energy_test.c").read_text(),
        )
        extcon_dwc3_code = (HERE / "extcon_dwc3_test.c").read_text()
        extcon_dwc3_code = re.sub(
            r"/\* EXTRACT_EXTCON ([a-zA-Z0-9_]+) \*/",
            lambda m: extract_function(extcon_src, m.group(1)),
            extcon_dwc3_code,
        )
        extcon_dwc3_code = re.sub(
            r"/\* EXTRACT_DWC3 ([a-zA-Z0-9_]+) \*/",
            lambda m: extract_function(dwc3_src, m.group(1)),
            extcon_dwc3_code,
        )

        cc = os.environ.get("CC", "cc")
        gnu89_flags = [
            "-std=gnu89", "-c", "-Wall", "-Wextra",
            "-Wdeclaration-after-statement", "-Werror=strict-prototypes",
            "-Werror=incompatible-pointer-types", "-Werror=implicit-int",
            "-Werror", "-Wno-unused-parameter", "-Wno-unused-function",
        ]
        # Verify the extracted kernel functions compile cleanly under Linux 4.14 gnu89 flags
        e_gnu89 = tmp_path / "energy_gnu89.c"
        e_gnu89.write_text(
            energy_code.split("static void reset_state(void)")[0]
        )
        subprocess.run([cc, *gnu89_flags, str(e_gnu89), "-o", str(tmp_path / "energy_gnu89.o")], check=True)
        d_gnu89 = tmp_path / "extcon_dwc3_gnu89.c"
        d_gnu89.write_text(
            extcon_dwc3_code.split("static void reset_list(void)")[0]
        )
        subprocess.run([cc, *gnu89_flags, str(d_gnu89), "-o", str(tmp_path / "extcon_dwc3_gnu89.o")], check=True)

        for stem, code in [("energy_test", energy_code), ("extcon_dwc3_test", extcon_dwc3_code)]:
            cfile = tmp_path / f"{stem}.c"
            exe = tmp_path / stem
            cfile.write_text(code)
            subprocess.run([cc, *flags, str(cfile), "-o", str(exe)], check=True)
            for i in range(repeats):
                subprocess.run(
                    [str(exe)],
                    check=True,
                    stdout=None if i == repeats - 1 else subprocess.DEVNULL,
                )


def run_anykernel_case(
    tmp_root: Path,
    case_name: str,
    *,
    flavor: str = "BakaSU",
    data_mounted: bool = True,
    preexisting_boot_backup: bytes | None = None,
    preexisting_dtbo_backup: bytes | None = None,
    boot_dev_bytes: bytes = b"STOCK_BOOT_IMAGE",
    dtbo_dev_bytes: bytes = b"STOCK_DTBO_IMAGE",
    include_dtbo: bool = False,
    include_dtb: bool = False,
    dd_fail_boot: bool = False,
    dd_zero_boot: bool = False,
    split_boot_fail: bool = False,
    magiskboot_rc: int = 0,
    has_ramdisk: bool = True,
    prev_kernel_bytes: bytes | None = None,
    shared_sdcard: Path | None = None,
    shell_cmd: list[str] | None = None,
) -> tuple[int, str, list[str], Path]:
    case_dir = tmp_root / case_name
    akhome = case_dir / "ak"
    tools_dir = akhome / "tools"
    split_dir = akhome / "split_img"
    sdcard = shared_sdcard if shared_sdcard is not None else (case_dir / "sdcard")
    devblock = case_dir / "devblock"
    stub_bin = case_dir / "bin"
    for d in (tools_dir, split_dir, sdcard, devblock, stub_bin):
        d.mkdir(parents=True, exist_ok=True)

    log_file = case_dir / "events.log"
    ui_file = case_dir / "ui.log"
    log_file.write_text("")
    ui_file.write_text("")

    (devblock / "boot").write_bytes(boot_dev_bytes)
    (devblock / "dtbo").write_bytes(dtbo_dev_bytes)
    if preexisting_boot_backup is not None:
        (sdcard / "backup_boot_pre_flow.img").write_bytes(preexisting_boot_backup)
    if preexisting_dtbo_backup is not None:
        (sdcard / "backup_dtbo_pre_flow.img").write_bytes(preexisting_dtbo_backup)
    if include_dtbo:
        (akhome / "dtbo.img").write_bytes(b"NEW_DTBO")
    if include_dtb:
        (akhome / "dtb").write_bytes(b"NEW_DTB")
    if has_ramdisk:
        (split_dir / "ramdisk.cpio").write_bytes(b"CPIO")
    if prev_kernel_bytes is not None:
        (split_dir / "kernel").write_bytes(prev_kernel_bytes)

    # Stub ak3-core.sh
    (tools_dir / "ak3-core.sh").write_text(
        f"""
AKHOME="{akhome}"
BIN="{tools_dir}"
SPLITIMG="{split_dir}"
ui_print() {{ printf '%s\\n' "$@" >> "{ui_file}"; }}
abort() {{ printf 'ABORT: %s\\n' "$@" >> "{ui_file}"; echo "abort" >> "{log_file}"; exit 1; }}
split_boot() {{ echo "split_boot" >> "{log_file}"; return {1 if split_boot_fail else 0}; }}
flash_boot() {{ echo "flash_boot" >> "{log_file}"; return 0; }}
flash_generic() {{ echo "flash_generic:$1" >> "{log_file}"; return 0; }}
"""
    )

    # Stub mountpoint, sync, dd, magiskboot
    mp_stub = stub_bin / "mountpoint"
    mp_stub.write_text(f"#!/bin/sh\nexit {0 if data_mounted else 1}\n")
    mp_stub.chmod(0o755)

    sync_stub = stub_bin / "sync"
    sync_stub.write_text(f"#!/bin/sh\necho sync >> \"{log_file}\"\nexit 0\n")
    sync_stub.chmod(0o755)

    real_dd = shutil.which("dd") or "/bin/dd"
    dd_stub = stub_bin / "dd"
    if dd_fail_boot:
        dd_stub.write_text(
            f"""#!/bin/sh
out=""
for arg in "$@"; do
  case "$arg" in
    of=*) out="${{arg#of=}}" ;;
  esac
done
[ -n "$out" ] && printf 'PARTIAL_CORRUPT' > "$out"
echo "dd_fail:$out" >> "{log_file}"
exit 1
"""
        )
    elif dd_zero_boot:
        dd_stub.write_text(
            f"""#!/bin/sh
out=""
for arg in "$@"; do
  case "$arg" in
    of=*) out="${{arg#of=}}" ;;
  esac
done
[ -n "$out" ] && : > "$out"
echo "dd_zero:$out" >> "{log_file}"
exit 0
"""
        )
    else:
        dd_stub.write_text(
            f"""#!/bin/sh
echo "dd:$*" >> "{log_file}"
exec "{real_dd}" "$@"
"""
        )
    dd_stub.chmod(0o755)

    mb_stub = tools_dir / "magiskboot"
    mb_stub.write_text(f"#!/bin/sh\necho \"magiskboot:$*\" >> \"{log_file}\"\nexit {magiskboot_rc}\n")
    mb_stub.chmod(0o755)

    # Copy actual AnyKernel3/anykernel.sh, redirecting only /sdcard and /dev/block paths
    script = (ROOT / "AnyKernel3/anykernel.sh").read_text()
    script = re.sub(r"^FLOW_FLAVOR=.*$", f"FLOW_FLAVOR={flavor}", script, flags=re.M)
    script = script.replace("/sdcard", str(sdcard))
    script = script.replace("/dev/block/bootdevice/by-name", str(devblock))
    script = script.replace("/dev/block/by-name", str(devblock))
    ak_script = akhome / "anykernel.sh"
    ak_script.write_text(script)

    env = os.environ.copy()
    env["PATH"] = f"{stub_bin}:{env.get('PATH', '/usr/bin:/bin')}"
    cmd = [*(shell_cmd or ["sh"]), str(ak_script)]
    proc = subprocess.run(cmd, cwd=str(akhome), env=env)
    return proc.returncode, ui_file.read_text(), log_file.read_text().splitlines(), sdcard


def _can_exec_arm64_tool(tool: Path) -> bool:
    if platform.machine().lower() not in ("aarch64", "arm64") or not tool.is_file():
        return False
    try:
        subprocess.run([str(tool)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)
        return True
    except OSError:
        return False


def _run_real_magiskboot_tests(tmp_root: Path, mb: Path, bb: Path) -> None:
    """Verify real bundled AnyKernel3/tools/magiskboot unpack + cpio test return codes."""
    cases = [
        ("stock", {"init": b"init", "first_stage_ramdisk/fstab.qcom": b"fstab"}, 0),
        ("magisk", {"init": b"init", ".backup/.magisk": b"KEEPVERITY=true\n"}, 1),
        ("supersu", {"init": b"init", "sbin/launch_daemonsu.sh": b"#!/bin/sh\n"}, 2),
    ]
    page_size = 4096
    for name, entries, expected_rc in cases:
        cdir = tmp_root / f"real_mb_{name}"
        rd = cdir / "rd"
        rd.mkdir(parents=True, exist_ok=True)
        rel_paths: list[str] = []
        seen_dirs: set[str] = set()
        for rel, data in entries.items():
            full = rd / rel
            full.parent.mkdir(parents=True, exist_ok=True)
            for parent in reversed(Path(rel).parents):
                ps = str(parent)
                if ps != "." and ps not in seen_dirs:
                    seen_dirs.add(ps)
                    rel_paths.append(ps)
            full.write_bytes(data)
            rel_paths.append(rel)
        cpio_raw = subprocess.run(
            [str(bb), "cpio", "-H", "newc", "-o"],
            input=("\n".join(rel_paths) + "\n").encode(),
            cwd=str(rd),
            capture_output=True,
            check=True,
        ).stdout
        gz_cpio = gzip.compress(cpio_raw)
        kernel = b"FLOWKERNEL" * 100
        align = lambda b: b + (b"\x00" * (page_size - len(b) % page_size) if len(b) % page_size else b"")
        hdr = bytearray(page_size)
        struct.pack_into(
            "<8s10I", hdr, 0,
            b"ANDROID!", len(kernel), 0x80008000, len(gz_cpio), 0x81000000,
            0, 0, 0x80000100, page_size, 2, 0,
        )
        struct.pack_into("<I", hdr, 1644, 1660)
        boot_img = cdir / "boot.img"
        boot_img.write_bytes(bytes(hdr) + align(kernel) + align(gz_cpio))

        work = cdir / "unpack"
        work.mkdir()
        u = subprocess.run([str(mb), "unpack", "-h", str(boot_img)], cwd=str(work), capture_output=True)
        assert u.returncode == 0, f"magiskboot unpack failed on {name}: {u.stderr}"
        ramdisk = work / "ramdisk.cpio"
        assert ramdisk.is_file() and ramdisk.read_bytes()[:6] == b"070701"
        t = subprocess.run([str(mb), "cpio", str(ramdisk), "test"], capture_output=True)
        assert t.returncode == expected_rc, f"{name}: expected rc={expected_rc}, got {t.returncode}"


def run_anykernel_tests() -> None:
    ak_path = ROOT / "AnyKernel3/anykernel.sh"
    subprocess.run(["sh", "-n", str(ak_path)], check=True)
    subprocess.run(["bash", "-n", str(ak_path)], check=True)

    bb_path = ROOT / "AnyKernel3/tools/busybox"
    mb_path = ROOT / "AnyKernel3/tools/magiskboot"
    shells: list[tuple[str, list[str]]] = [("sh", ["sh"])]
    have_arm64_tools = _can_exec_arm64_tool(bb_path) and _can_exec_arm64_tool(mb_path)
    if have_arm64_tools:
        subprocess.run([str(bb_path), "ash", "-n", str(ak_path)], check=True)
        shells.append(("busybox_ash", [str(bb_path), "ash"]))

    with tempfile.TemporaryDirectory(prefix="flow-rc7-ak3-") as tmp:
        tmp_root = Path(tmp)

        for sh_label, sh_cmd in shells:
            # 1. First flash verifies split_boot -> magiskboot -> backup -> flash_boot -> sync ordering
            rc, ui, events, sd = run_anykernel_case(tmp_root, f"{sh_label}_first_flash", shell_cmd=sh_cmd)
            assert rc == 0, ui
            assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"STOCK_BOOT_IMAGE"
            assert not (sd / "backup_boot_pre_flow.img.tmp").exists()
            assert "Backing up pre-Flow image .. OK" in ui
            assert "flash_boot" in events
            sb_idx = events.index("split_boot")
            mb_idx = next(i for i, e in enumerate(events) if e.startswith("magiskboot:"))
            dd_idx = next(i for i, e in enumerate(events) if e.startswith("dd:"))
            fb_idx = events.index("flash_boot")
            assert sb_idx < mb_idx < dd_idx < fb_idx, events
            assert fb_idx + 1 < len(events) and events[fb_idx + 1] == "sync", events

            # 2. Second flash preserves existing stock backup (never overwrites!)
            rc, ui, events, sd = run_anykernel_case(
                tmp_root,
                f"{sh_label}_second_flash",
                preexisting_boot_backup=b"CLEAN_STOCK_BOOT",
                boot_dev_bytes=b"DIRTY_FLOW_RC6_BOOT",
                shell_cmd=sh_cmd,
            )
            assert rc == 0, ui
            assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"CLEAN_STOCK_BOOT"
            assert not any(e.startswith("dd:") for e in events), events
            assert "Preserving existing pre-Flow backup .. OK" in ui
            fb_idx = events.index("flash_boot")
            assert events[fb_idx + 1] == "sync", events

            # 2b. Preexisting 0-byte boot backup must be replaced, never preserved
            rc, ui, events, sd = run_anykernel_case(
                tmp_root,
                f"{sh_label}_zero_preexisting_backup",
                preexisting_boot_backup=b"",
                boot_dev_bytes=b"RECOVERED_STOCK_BOOT",
                shell_cmd=sh_cmd,
            )
            assert rc == 0, ui
            assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"RECOVERED_STOCK_BOOT"
            assert not (sd / "backup_boot_pre_flow.img.tmp").exists()
            assert "Backing up pre-Flow image .. OK" in ui
            assert "Preserving existing pre-Flow backup" not in ui
            fb_idx = events.index("flash_boot")
            assert events[fb_idx + 1] == "sync", events

            # 3. Failed dd removes .tmp and never leaves corrupt backup_boot_pre_flow.img
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_dd_fail", dd_fail_boot=True, shell_cmd=sh_cmd
            )
            assert rc == 0, ui
            assert not (sd / "backup_boot_pre_flow.img").exists()
            assert not (sd / "backup_boot_pre_flow.img.tmp").exists()
            assert "Pre-Flow backup failed; proceeding..." in ui
            assert "flash_boot" in events

            # 3b. Zero-byte dd output must NOT commit a 0-byte backup_boot_pre_flow.img
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_dd_zero", dd_zero_boot=True, shell_cmd=sh_cmd
            )
            assert rc == 0, ui
            assert not (sd / "backup_boot_pre_flow.img").exists()
            assert not (sd / "backup_boot_pre_flow.img.tmp").exists()
            assert "Pre-Flow backup failed; proceeding..." in ui
            assert "flash_boot" in events
            fb_idx = events.index("flash_boot")
            assert events[fb_idx + 1] == "sync", events

            # 4. BakaSU aborts on magiskboot cpio test rc=1 (Magisk) BEFORE writing any backup (P1)
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_bakasu_rc1", flavor="BakaSU", magiskboot_rc=1,
                boot_dev_bytes=b"MAGISK_POISONED_BOOT", shell_cmd=sh_cmd
            )
            assert rc != 0
            assert "flash_boot" not in events
            assert not (sd / "backup_boot_pre_flow.img").exists()
            assert not (sd / "backup_boot_pre_flow.img.tmp").exists()
            assert not any(e.startswith("dd:") for e in events), events
            assert "Magisk detected in boot ramdisk (rc=1)" in ui

            # 4b. P1 recovery flow: after Magisk abort, user restores stock boot.img and reflashes -> clean stock backup
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_bakasu_rc1_then_stock", flavor="BakaSU", magiskboot_rc=0,
                boot_dev_bytes=b"RESTORED_STOCK_BOOT", shared_sdcard=sd, shell_cmd=sh_cmd
            )
            assert rc == 0, ui
            assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"RESTORED_STOCK_BOOT"
            assert "Backing up pre-Flow image .. OK" in ui

            # 5. BakaSU aborts on magiskboot cpio test rc=2 (unsupported/legacy root) BEFORE backup
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_bakasu_rc2", flavor="BakaSU", magiskboot_rc=2, shell_cmd=sh_cmd
            )
            assert rc != 0
            assert "flash_boot" not in events
            assert not (sd / "backup_boot_pre_flow.img").exists()
            assert not any(e.startswith("dd:") for e in events), events
            assert "rc=2" in ui

            # 6. BakaSU aborts on magiskboot cpio test rc=3 (any other non-zero) BEFORE backup
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_bakasu_rc3", flavor="BakaSU", magiskboot_rc=3, shell_cmd=sh_cmd
            )
            assert rc != 0
            assert "flash_boot" not in events
            assert not (sd / "backup_boot_pre_flow.img").exists()
            assert not any(e.startswith("dd:") for e in events), events
            assert "rc=3" in ui

            # 6b. split_boot failure aborts BEFORE creating any backup
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_split_fail", split_boot_fail=True, shell_cmd=sh_cmd
            )
            assert rc != 0
            assert "flash_boot" not in events
            assert not (sd / "backup_boot_pre_flow.img").exists()
            assert not any(e.startswith("dd:") for e in events), events

            # 6c. P2 stale-DTB / pre-Zero-DTB Flow upgrade warning (raw + gzipped + format string ahead of banner)
            # Also verifies P1+P2 interaction: upgrading from Flow 2.0 without an existing backup must NOT poison
            # /sdcard/backup_boot_pre_flow.img with Flow 2.0's stale-DTB boot image!
            for tag, prev_k in (
                ("flow20", b"\x00Linux version %s (%s)\x00junk\x00Linux version 5.15.207-Flow-2.0-Aphelion (bagaasadit@android-build) #1 SMP\x00"),
                ("flow124", b"\x00Linux version 5.15.207-Flow-1.2.4 (bagaasadit@android-build) #1 SMP\x00"),
                ("flow21b1", b"\x00Linux version 5.15.207-Flow-2.1-beta1 (bagaasadit@android-build) #1 SMP\x00"),
                ("flow25b2", b"\x00Linux version 5.15.207-Flow-2.5-beta2 (bagaasadit@android-build) #1 SMP\x00"),
                ("flow25rc1", b"\x00Linux version 5.15.207-Flow-2.5-rc1 (bagaasadit@android-build) #1 SMP\x00"),
                ("flow20_gz", gzip.compress(b"\x00Linux version %s (%s)\x00Linux version 5.15.207-Flow-2.0-Aphelion (bagaasadit@android-build)\x00")),
            ):
                rc, ui, events, sd = run_anykernel_case(
                    tmp_root, f"{sh_label}_p2_warn_{tag}", prev_kernel_bytes=prev_k,
                    boot_dev_bytes=b"STALE_FLOW_2_0_BOOT", shell_cmd=sh_cmd
                )
                assert rc == 0, f"{tag}: {ui}"
                assert "flash_boot" in events
                assert "WARNING: Upgrading from pre-Zero-DTB Flow Kernel!" in ui, f"{tag}: {ui}"
                assert "stock boot.img" in ui, f"{tag}: {ui}"
                assert "backup_boot_pre_flow.img" not in ui, f"{tag} falsely cited absent backup: {ui}"
                assert not (sd / "backup_boot_pre_flow.img").exists(), f"{tag} poisoned pre-Flow backup!"
                assert "Current boot is already Flow Kernel; skipped pre-Flow backup" in ui, f"{tag}: {ui}"
                assert "Done. Backup saved" not in ui, f"{tag}: {ui}"

            # 6c2. P2 upgrade from Flow 2.0 WITH preexisting stock backup: preserves it & cites it in warning
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_p2_warn_with_backup",
                prev_kernel_bytes=b"\x00Linux version 5.15.207-Flow-2.0-Aphelion (bagaasadit@android-build) #1 SMP\x00",
                preexisting_boot_backup=b"GENUINE_STOCK_BOOT",
                boot_dev_bytes=b"STALE_FLOW_2_0_BOOT",
                shell_cmd=sh_cmd,
            )
            assert rc == 0, ui
            assert "WARNING: Upgrading from pre-Zero-DTB Flow Kernel!" in ui
            assert "backup_boot_pre_flow.img" in ui
            assert "Preserving existing pre-Flow backup .. OK" in ui
            assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"GENUINE_STOCK_BOOT"

            # 6d. P2 zero false positives on stock ROM, Flow 2.5-rc2+, rc10, Helios, and non-Zero-DTB zip
            for tag, prev_k, inc_dtb, expect_backup in (
                ("stock", b"\x00Linux version %s (%s)\x00Linux version 4.14.355-Infinity-X (builder@host) #1 SMP\x00", False, True),
                ("flow25rc2", b"\x00Linux version 5.15.207-Flow-2.5-rc2 (bagaasadit@android-build) #1 SMP\x00", False, False),
                ("flow25rc8", b"\x00Linux version 5.15.207-Flow-2.5-rc8 (bagaasadit@android-build) #1 SMP\x00", False, False),
                ("flow25rc9", b"\x00Linux version 5.15.207-Flow-2.5-rc9 (bagaasadit@android-build) #1 SMP\x00", False, False),
                ("flow25rc10", b"\x00Linux version 5.15.207-Flow-2.5-rc10 (bagaasadit@android-build) #1 SMP\x00", False, False),
                ("flow25helios", b"\x00Linux version 5.15.207-Flow-2.5-Helios (bagaasadit@android-build) #1 SMP\x00", False, False),
                ("with_dtb", b"\x00Linux version 5.15.207-Flow-2.0-Aphelion (bagaasadit@android-build) #1 SMP\x00", True, False),
            ):
                rc, ui, events, sd = run_anykernel_case(
                    tmp_root, f"{sh_label}_p2_clean_{tag}",
                    prev_kernel_bytes=prev_k, include_dtb=inc_dtb, shell_cmd=sh_cmd
                )
                assert rc == 0, f"{tag}: {ui}"
                assert "flash_boot" in events
                assert "WARNING: Upgrading from pre-Zero-DTB Flow Kernel!" not in ui, f"{tag}: {ui}"
                if expect_backup:
                    assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"STOCK_BOOT_IMAGE", tag
                else:
                    assert not (sd / "backup_boot_pre_flow.img").exists(), f"{tag} should not save Flow boot as pre-Flow"

            # 7. Vanilla allows rc=1 and rc=2
            for code in (1, 2):
                rc, ui, events, _ = run_anykernel_case(
                    tmp_root, f"{sh_label}_vanilla_rc{code}", flavor="Vanilla", magiskboot_rc=code, shell_cmd=sh_cmd
                )
                assert rc == 0, ui
                assert "flash_boot" in events

            # 8. Unmounted /data skips backup and still flashes + syncs
            rc, ui, events, sd = run_anykernel_case(
                tmp_root, f"{sh_label}_no_data", data_mounted=False, shell_cmd=sh_cmd
            )
            assert rc == 0, ui
            assert f"/data not mounted; skipped {sd} backup" in ui
            assert not (sd / "backup_boot_pre_flow.img").exists()
            fb_idx = events.index("flash_boot")
            assert events[fb_idx + 1] == "sync", events

            # 9. dtbo.img backup guard & post-dtbo sync
            rc, ui, events, sd = run_anykernel_case(
                tmp_root,
                f"{sh_label}_dtbo_second_flash",
                include_dtbo=True,
                preexisting_boot_backup=b"CLEAN_BOOT",
                preexisting_dtbo_backup=b"CLEAN_DTBO",
                dtbo_dev_bytes=b"DIRTY_DTBO",
                shell_cmd=sh_cmd,
            )
            assert rc == 0, ui
            assert (sd / "backup_dtbo_pre_flow.img").read_bytes() == b"CLEAN_DTBO"
            dtbo_idx = events.index("flash_generic:dtbo")
            assert events[dtbo_idx + 1] == "sync", events

            # 9b. Preexisting 0-byte dtbo backup must be replaced when dtbo.img is present
            rc, ui, events, sd = run_anykernel_case(
                tmp_root,
                f"{sh_label}_dtbo_zero_preexisting",
                include_dtbo=True,
                preexisting_boot_backup=b"CLEAN_BOOT",
                preexisting_dtbo_backup=b"",
                dtbo_dev_bytes=b"RECOVERED_DTBO",
                shell_cmd=sh_cmd,
            )
            assert rc == 0, ui
            assert (sd / "backup_boot_pre_flow.img").read_bytes() == b"CLEAN_BOOT"
            assert (sd / "backup_dtbo_pre_flow.img").read_bytes() == b"RECOVERED_DTBO"
            dtbo_idx = events.index("flash_generic:dtbo")
            assert events[dtbo_idx + 1] == "sync", events

        if have_arm64_tools:
            _run_real_magiskboot_tests(tmp_root, mb_path, bb_path)

        # 10. Verify CONFIG_LOCALVERSION guard and build.sh sed stamping on both flavors
        for prerelease_lv, expected_id in (
            ("-Flow-2.5-rc7", "2.5-rc7"),
            ("-Flow-2.5-beta1", "2.5-beta1"),
            ("-Flow-2.5-alpha", "2.5-alpha"),
            ("-Flow-2.5-test", "2.5-test"),
        ):
            assert _PRERELEASE_MARKER_RE.search(prerelease_lv) is not None, prerelease_lv
            assert _validate_localversion(prerelease_lv) == expected_id
        for release_lv, expected_id in (
            ("-Flow-2.5-Helios", "2.5-Helios"),
            ("-Flow-2.0-Aphelion", "2.0-Aphelion"),
            ("-Flow-2.5-Alphard", "2.5-Alphard"),
            ("-Flow-2.5-Testudo", "2.5-Testudo"),
            ("-Flow-2.5-Betelgeuse", "2.5-Betelgeuse"),
        ):
            assert _PRERELEASE_MARKER_RE.search(release_lv) is None, release_lv
            assert _validate_localversion(release_lv) == expected_id
        for bad_lv in (
            "",
            "-Flow-",
            "-Other-2.5",
            "-Flow-2.5-rc7-Helios",
            "-Flow-2.5-Helios-rc7",
            "-Flow-2.5-Helios-rc",
            "-Flow-2.5-beta1-Helios",
            "-Flow-2.5-alpha-Helios",
            "-Flow-2.5-test-Helios",
            "-Flow-2.5-RC7-helios",
            "-Flow-2.5-rcHelios",
            "-Flow-2.5-betaHelios",
            "-Flow-2.5-alphaHelios",
            "-Flow-2.5-testHelios",
            "-Flow-2.5-rchelios",
            "-Flow-2.5-Helios_rc7",
            "-Flow-2.5-Helios.rc7",
        ):
            try:
                _validate_localversion(bad_lv)
            except AssertionError:
                pass
            else:
                raise AssertionError(f"expected localversion rejection for {bad_lv!r}")

        defconfig = (ROOT / "arch/arm64/configs/vendor/xiaomi/miatoll_defconfig").read_text()
        m = re.search(r'^CONFIG_LOCALVERSION="([^"]+)"', defconfig, re.M)
        assert m, "CONFIG_LOCALVERSION missing in miatoll_defconfig"
        localver = m.group(1)
        _validate_localversion(localver)

        stamp_versions = [localver]
        if "-Flow-2.5-Helios" not in stamp_versions:
            stamp_versions.append("-Flow-2.5-Helios")

        for lv in stamp_versions:
            flow_id = _validate_localversion(lv)
            flow_ver_display = flow_id.replace("-", " ")
            flow_title = f"Flow {flow_ver_display}"
            is_prerelease = _PRERELEASE_MARKER_RE.search(lv) is not None

            for flavor in ("BakaSU", "Vanilla"):
                ak_dir = tmp_root / f"stamp_{flow_id}_{flavor}"
                shutil.copytree(ROOT / "AnyKernel3", ak_dir)
                root_desc = "Vanilla (Non-KSU / Magisk OK)" if flavor == "Vanilla" else "BakaSU + SUSFS"
                cmd = f"""
set -euo pipefail
sed -i -E "s|^([[:space:]]*).*[[:space:]]+•([[:space:]]+miatoll)|     {flow_ver_display}  •\\2|" "{ak_dir}/banner"
sed -i -E "s|^kernel\\.string=.*|kernel.string={flow_title} ({flavor}) by bagaasadit|" "{ak_dir}/anykernel.sh"
sed -i -E "s|^FLOW_FLAVOR=.*|FLOW_FLAVOR={flavor}|" "{ak_dir}/anykernel.sh"
sed -i -E "s|(Version[[:space:]]*:[[:space:]]*)[^\\"]+(\\"?;?)|\\1{flow_ver_display}\\2|" "{ak_dir}/anykernel.sh"
sed -i -E "s|(Root[[:space:]]*:[[:space:]]*)[^\\"]+(\\"?;?)|\\1{root_desc}\\2|" "{ak_dir}/anykernel.sh"
sh -n "{ak_dir}/anykernel.sh"
"""
                subprocess.run(["bash", "-c", cmd], check=True)
                if have_arm64_tools:
                    subprocess.run([str(bb_path), "ash", "-n", str(ak_dir / "anykernel.sh")], check=True)
                stamped = (ak_dir / "anykernel.sh").read_text()
                banner = (ak_dir / "banner").read_text()
                assert flow_ver_display in banner
                assert f"kernel.string={flow_title} ({flavor}) by bagaasadit" in stamped
                assert f"FLOW_FLAVOR={flavor}" in stamped
                assert f"Version    : {flow_ver_display}" in stamped
                assert f"Root       : {root_desc}" in stamped
                if is_prerelease:
                    assert "helios" not in stamped.lower(), f"leaked codename in stamped anykernel.sh for {lv}"
                    assert "helios" not in banner.lower(), f"leaked codename in stamped banner for {lv}"

    sh_names = "+".join(s[0] for s in shells)
    extra = ", real magiskboot unpack+cpio test (0/1/2)" if have_arm64_tools else ""
    print(
        f"AnyKernel3/anykernel.sh tests ({sh_names}): backup guard & post-cpio-test ordering (P1), "
        f"pre-Zero-DTB Flow-2.0 upgrade warning (P2), magiskboot rc=0/1/2/3 (BakaSU & Vanilla), "
        f"post-flash sync, and build.sh stamping{extra} passed"
    )


if __name__ == "__main__":
    run_c_tests()
    run_anykernel_tests()
