/*
 * platform.h: what mtkloader needs to know of the Redmi Note 13 Pro+ 5G (zircon, Xiaomi), MediaTek
 * Dimensity 7200-Ultra (MT6886).
 *
 * Adapted from TheFormidable/hakios-device-duchamp mtkloader/platform.h (MIT), commit
 * 1db5b6d00e583733426ae7863821b8cd55f0c74a. Each value says where it came from:
 *
 *   [dtb]   this phone's device tree, xiaomi-redmi-note-13p-zircon/android_kernel_xiaomi_zircon,
 *           zircon-t-oss, commit b012af2, arch/arm64/boot/dts/mediatek/mt6886.dts (node named in the
 *           comment). Addresses read, nothing copied.
 *   [cfg]   zircon-development/android_device_xiaomi_zircon, lineage-22.1, BoardConfig.mk.
 *   [phone] not in a tree: LK fills it in at every boot or it is only seen on a running phone. The
 *           loader reads what it can from LK's tree (mtkfdt.h); the value here is a fallback and is
 *           wrong until a probe log says otherwise.
 *   [agent] read from the phone with adb, 2026-12-11 (docs/bringup/device.md).
 *
 * Nothing here has run on a zircon yet.
 */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>

#define PLAT_NAME               "Redmi Note 13 Pro+ 5G (zircon, MT6886)"
#define PLAT_BOARD              "zircon"

/* ---- console UART: uart0 serial@11001000 "mediatek,mt6577-uart" [dtb] (MT6768 was 0x11002000) ---- */
#define PLAT_UART_BASE          0x11001000ULL

/* ---- watchdog: TOPRGU, watchdog@1c007000 "mediatek,mt6589-wdt" [dtb]. NOT 0x1c00a000 (MT6897) nor
 * 0x10007000 (MT6768). ---- */
#define PLAT_TOPRGU_BASE        0x1c007000ULL

/* ---- GIC-600 (GICv3): dist 0x0c400000 (0x40000), redistributors 0x0c440000 (0x200000), 0x20000 apart
 * [dtb]. The kernel's arm-io range, as in the reference. ---- */
#define PLAT_GICD_BASE          0x0c400000ULL
#define PLAT_GICD_SIZE          0x40000ULL
#define PLAT_GICR_BASE          0x0c440000ULL
#define PLAT_GICR_SIZE          0x200000ULL
#define PLAT_GICR_STRIDE        0x20000ULL
#define PLAT_IO_BASE            0x0c000000ULL
#define PLAT_IO_SIZE            0x14000000ULL

/* ---- cores [dtb]: cpu@0..5 MPIDR 0x000..0x500 (labeled a55; die is Cortex-A510), cpu@100/@101
 * 0x600/0x700 (labeled a78; die is Cortex-A715). Big first after the boot core. ---- */
#define PLAT_CORE_ORDER         { 0, 6, 7, 1, 2, 3, 4, 5 }
#define PLAT_FIRST_BIG_CORE     2
#define PLAT_MPIDR(core)        ((uint32_t)(core) << 8)

/* ---- display: 1220x2712 CSOT "n16u_42_02_0a_dsc_vdo", DSC video mode [dtb]. OVL0 at 0x14002000,
 * disp-mutex0 at 0x14001000 [dtb]; OVL registers unproven on this SoC, so PLAT_OVL_TOUCH stays 0. ---- */
#define PANEL_W                 1220u
#define PANEL_H                 2712u
#define PLAT_FB_SCALE           2
#define PLAT_OVL0_BASE 0x14002000ULL
#define PLAT_OVL1_2L_BASE 0x14004000ULL
#define PLAT_OVL_TOUCH          0
#define PLAT_DISP_MUTEX_BASE    0x14001000ULL
/* LK's framebuffer [phone: measured 2026-12-11 from /proc/device-tree/chosen/atag,videolfb:
 * fb_base 0xfd91f000, vramSize 0x26e0000, panel "n16u_42_02_0a_dsc_vdo_lcm_drv"; /proc/iomem lists
 * fd91f000-ffffefff reserved. The loader reads it from LK's tree at run time; these are the fallbacks. */
#define PLAT_LK_FB_BASE         0xfd91f000ULL
#define PLAT_LK_FB_SIZE         0x26e0000ULL
#define PLAT_LK_FB_PITCH        (1248u * 4u)
#define PLAT_FB_PITCH_MAX       (2048u * 4u)

/* ---- DRAM [phone: /proc/iomem, 2026-12-11] ----
 * 8 GB [agent: MemTotal 7,538,620 kB]; DRAM ends at 0x240000000. The low 4 GB is fragmented by LK,
 * Android, TEE, SCP and the framebuffer (fd91f000-ffffefff), so XNU gets the contiguous 5 GB region:
 * /proc/iomem has "140000000-23effffff : System RAM" with only 234c10000..23e2e3fff reserved inside.
 * 0x140000000 + 0x0f0000000 = 0x230000000, clear of that hole. ---- */
#define PLAT_DRAM_TOP           0x240000000ULL
#define PLAT_XNU_PHYS_BASE      0x140000000ULL
#define PLAT_XNU_MEM_SIZE       0x0f0000000ULL

/* ---- image / chain [cfg]: BOARD_KERNEL_BASE 0x3fff8000, BOARD_KERNEL_OFFSET 0x8000, TAGS_OFFSET 0x07c88000 ---- */
#define PLAT_KERNEL_PA          0x3fff8000ULL
#define PLAT_ANDROID_PA         0x40000000ULL
#define PLAT_CHAIN_STUB_PA      0x4a000000ULL   /* [phone] */
#define PLAT_DTB_PA             0x47c80000ULL

/* ---- run marker and panic log [phone: in DRAM no one else writes; /proc/iomem shows
 * 23f000000-23f1fffff reserved, above the XNU window] ---- */
#define PLAT_MARKER_PA          0x23f000000ULL
#define PLAT_PANIC_LOG_BASE     0x23f080000ULL
/* Debug probe record: the first page of the reserved pstore block, which Android maps no-map and
 * never touches, 64 KiB below where ramoops starts (/proc/iomem: 48080000-4817ffff reserved,
 * ramoops at 48090000). Written by the loader on every way out, read back on the next boot.
 * The first attempt used 0x23efe0000, inside Linux's System RAM, and Android overwrote it -- the
 * probe read back as garbage, which is how that was learned. */
#define PLAT_PROBE_PA           0x48080000ULL
#define MARK_RUNNING            0x4e52584eu /* "NXRN" */
#define MARK_DONE               0x4e44584eu /* "NXDN" */

/* ---- ramoops [phone: measured 2026-12-11, evidence in docs/bringup/xnu-first-run.md] ----
 * cmdline: ramoops.mem_address=0x48090000 mem_size=0xe0000 console_size=0x40000 pmsg_size=0x10000.
 * The constants below are only the fallback for when LK's tree cannot be read. The real zones are
 * walked by lk_facts_ramoops_zones() as Linux's ramoops_probe() lays them out, which on this phone
 * is the dump records over 0x90000 first, console at 0x48120000 (0x40000), pmsg at 0x48160000
 * (0x10000) -- the addresses the loader prints as "marker: ... pmsg 0x48160000 console 0x4811f000",
 * and the ones a marker written to /dev/pmsg0 has been proven to reach. Do not "correct" these to
 * those: they are a different path. ---- */
#define PLAT_RAMOOPS_CONSOLE      0x48090000ULL
#define PLAT_RAMOOPS_CONSOLE_SIZE 0x40000u
#define PLAT_RAMOOPS_PMSG         0x480d0000ULL
#define PLAT_RAMOOPS_PMSG_SIZE    0x10000u

/* ---- storage: UFS, ufshci@112b0000 "mediatek,mt8183-ufshci" [dtb] ---- */
#define PLAT_UFSHCI_BASE        0x112b0000ULL
#define PLAT_UFSPHY_BASE        0x112a0000ULL

/* ---- touch: N16U Goodix GT9916R, SPI3_A function 2, iovdd MT6368 VIBR [dtb] ---- */
#define PLAT_SPI3_BASE          0x11013000ULL
#define PLAT_TOUCH_RESET_GPIO   1
#define PLAT_TOUCH_IRQ_GPIO     96
#define PLAT_TOUCH_AVDD_GPIO    132
#define PLAT_TOUCH_CLK_GPIO     141
#define PLAT_TOUCH_CS_GPIO      142
#define PLAT_TOUCH_MOSI_GPIO    143
#define PLAT_TOUCH_MISO_GPIO    144

/* ---- keys: keypad kp@1c00e000 (volume up), power/volume-down on the PMIC through SPMI [dtb] ---- */
#define PLAT_KEYPAD_BASE        0x1c00e000ULL
#define PLAT_SPMI_BASE          0x1c804000ULL   /* spmi@1c804000: MT6363 + MT6368 */

/* ---- GPU: Mali-G610 MC4 (CSF), mali@13000000; GPUEB 0x13c00000, MFG_TOP 0x13fbf000, MFG_PLL 0x13fa0000,
 * GPUSYS 0x13f91000, SPM 0x1c001000 [dtb] ---- */
#define PLAT_MALI_BASE          0x13000000ULL

/* ---- Wi-Fi/BT: CONNSYS, wifi@18000000, EMI 0x1400000 [dtb] ---- */
#define PLAT_CONNSYS_BASE       0x18000000ULL

#endif /* PLATFORM_H */
