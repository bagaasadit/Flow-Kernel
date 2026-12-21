### AnyKernel3 Ramdisk Mod Script
## osm0sis @ xda-developers

### AnyKernel setup
# global properties
properties() { '
kernel.string=Flow 2.0 Aphelion by bagaasadit
do.devicecheck=1
do.modules=0
do.systemless=1
do.cleanup=1
do.cleanuponabort=0
device.name1=miatoll
device.name2=curtana
device.name3=joyeuse
device.name4=excalibur
device.name5=gram
device.name6=curtana_in_rf
supported.versions=
supported.patchlevels=
supported.vendorpatchlevels=
'; } # end properties


# boot shell variables
BLOCK=boot
IS_SLOT_DEVICE=0
RAMDISK_COMPRESSION=auto;
PATCH_VBMETA_FLAG=auto;
FLOW_FLAVOR=BakaSU

# import functions/variables and setup patching - see for reference (DO NOT REMOVE)
. tools/ak3-core.sh;

ui_print " ";
ui_print "  Project    : Flow Kernel";
ui_print "  Version    : 2.0 Aphelion";
ui_print "  Device     : miatoll (AOSP 4.14 OSS)";
ui_print "  Kernel     : Linux 4.14.357 (5.15.207)";
ui_print "  Root       : BakaSU + SUSFS";
ui_print "  Maintainer : bagaasadit";
ui_print "  ─────────────────────────────────";
ui_print " ";

BACKUP_OK=0
if mountpoint -q /data; then
	BOOT_DEV="/dev/block/bootdevice/by-name/boot";
	[ -e "$BOOT_DEV" ] || BOOT_DEV="/dev/block/by-name/boot";
	if [ -e "$BOOT_DEV" ] && dd if="$BOOT_DEV" of=/sdcard/backup_boot_pre_flow.img >/dev/null 2>&1; then
		BACKUP_OK=1;
		if [ -f "$AKHOME/dtbo.img" ]; then
			DTBO_DEV="/dev/block/bootdevice/by-name/dtbo";
			[ -e "$DTBO_DEV" ] || DTBO_DEV="/dev/block/by-name/dtbo";
			if [ ! -e "$DTBO_DEV" ] || ! dd if="$DTBO_DEV" of=/sdcard/backup_dtbo_pre_flow.img >/dev/null 2>&1; then
				BACKUP_OK=0;
			fi;
		fi;
	fi;
	if [ "$BACKUP_OK" = "1" ]; then
		ui_print "  • Backing up pre-Flow image .. OK";
	else
		ui_print "  [!] Pre-Flow backup failed; proceeding...";
	fi;
else
	ui_print "  • /data not mounted; skipped /sdcard backup";
fi;

## AnyKernel install

split_boot || abort "split_boot failed";
ui_print "  • Unpacking boot image ......... OK";

if [ "$FLOW_FLAVOR" = "BakaSU" ] && [ -f "$SPLITIMG/ramdisk.cpio" ]; then
	_mb="";
	[ -x "$BIN/magiskboot" ] && _mb="$BIN/magiskboot";
	[ -z "$_mb" ] && command -v magiskboot >/dev/null 2>&1 && _mb="magiskboot";
	if [ -n "$_mb" ]; then
		"$_mb" cpio "$SPLITIMG/ramdisk.cpio" test >/dev/null 2>&1;
		if [ $? -eq 1 ]; then
			abort "Magisk detected in boot ramdisk! Flashing Flow Kernel BakaSU over Magisk causes a dual-root bootloop. Restore stock boot.img first, or flash Flow Kernel Vanilla (Non-KSU).";
		fi;
	fi;
fi;

flash_boot || abort "flash_boot failed";
ui_print "  • Flashing kernel (Image.gz) ... OK";

if [ -f "$AKHOME/dtbo.img" ]; then
	flash_generic dtbo || abort "flash_dtbo failed";
	ui_print "  • Flashing dtbo ................ OK";
else
	ui_print "  • Preserving ROM dtb & dtbo .... OK";
fi;

ui_print " ";
ui_print "  ─────────────────────────────────";
if [ "$BACKUP_OK" = "1" ]; then
	ui_print "  Done. Backup saved in /sdcard.";
else
	ui_print "  Done.";
fi;
ui_print " ";

## end install
