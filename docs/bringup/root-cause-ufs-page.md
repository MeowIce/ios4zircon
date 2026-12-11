# Why XNU ends before user space on zircon — root cause, 2026-12-11

## The chain, and where it stops

```
LK -> mtkloader (boot_a)
       UFS bring-up to HS-G4, 2+2 lanes, link up          <- works
       finds xnusys: LBA 60379128, 2097152 blocks (8 GiB) <- works, proven by ZIRCON-UFSOK/UFSBLK
       hands the controller to XNU
XNU    kernel starts, VM bootstrap, IOKit, mig tables     <- works
       ends right after mig_table_max_displ                <- stops here
       returns through loader_return: r=0, tasks 1, processes 0, initproc 0
```

`processes 0` is the decisive number: **no BSD process was ever created**, so nothing mounted a root and
nothing exec'd `/sbin/launchd`.

## The cause, read from the kernel source

`bsd/dev/redwood_ufs.c`, `redwood_ufs_init()`:

```c
if (!PE_parse_boot_argn("ufs_shared_pa", &pa, sizeof(pa)) || pa == 0) {
        return;                 /* the loader was not asked for ufs=2: there is nothing to read through */
}
```

The kernel does **not** read the disk itself for `ufs_root=1`. It reads every partition **through a page the
loader publishes**: `struct loader_block`, magic `"RDWBLOCK"`, version 3, with an `ask{request,part,lba,count,op}`
/ `answer{answered,status,...}` mailbox and a shared buffer. `mtkloader` never published that page and never
passed `ufs_shared_pa=`, so `redwood_ufs_init()` returned at its first line and the kernel had no root medium.

`ufs_native=1` does not help either: `ufs_native_map()` wants the loader to lend a transfer-list area
(`ufs_page->native.*`), which also comes from that same missing page, so it fails and the driver calls
`loader_return()` right there — which is exactly the `tasks 1, processes 0` return.

## Why it cannot simply be added to this loader

The reference serves that page from **UEFI, which stays resident on core 0** while XNU runs on the others
(`xnuloader/loader.c`: "Boot services are never exited: UEFI stays resident outside XNU's memory", "this loader
already serves the kernel from core 0 while the kernel runs on another").

`mtkloader` is entered by LK as a Linux Image and **jumps** into XNU (`run_xnu()`); it has no host to stay
resident under. Something must therefore answer `ask` while the kernel runs, and this loader has no such thread.

## The three ways forward

1. **A resident server on a core XNU does not take.** Park one core in a `lb_loop` before the jump, keep it out
   of the device tree handed to XNU (the loader already has `core_order`/`XNU_CORES` machinery and a watcher
   slot for exactly this shape). The kernel then must run with `cpus<=7`.
2. **The kernel's own driver, given what it needs.** `ufs_native=1` needs the `native` fields of the page: the
   controller PA, an area, UCD offsets and slot count. Supplying those from this loader is a smaller change than
   a server, because after the handover the kernel drives the controller with no help.
3. **A UEFI host.** What the base project actually does; out of reach here because there is no Mu-Silicium
   platform for MT6886 and no `fastboot boot`.

Option 2 is the one to try first: it is a struct and a few constants, and it needs no resident code.

## What is already proven and not in question

- The image: iOS 16.7.16 root, 184,504 files, valid APFS container (`NXSB`, 4096-byte blocks).
- The placement: `xnusys`, 8.00 GiB, written and hash-verified.
- The loader: UFS up, GPT read, partition found, controller handed over, checkpoints in pmsg.
- The kernel: starts, and returns cleanly with its log.

Only the storage handover contract is missing.

## Option 2 ruled out (2026-12-11, later)

`bsd/dev/redwood_ufshc.c` line 76 pins the controller:

```c
#define UFSHC_PHYS          0x1d84000ULL   /* ufshc@1d84000, "ufs_mem", in the phone's Android device tree */
```

and `ufshc_probe()` line 1154 rejects anything else:

```c
if (loader->hc_pa != UFSHC_PHYS || loader->area_pa == 0 || ...) return false;
```

zircon's UFSHC is at `0x112b0000` (`platform.h`, from the phone's own device tree). No loader page can
satisfy that comparison: it is a compile-time constant for another SoC. The prebuilt
`mach.development.bcm2837` in the base repository therefore boots on this phone but cannot drive its
storage, which is consistent with every run so far.

Consequence: the kernel must be rebuilt from source with `UFSHC_PHYS` set to `0x112b0000`, and the tree
checked for other MT6768/MT6985 constants. That needs theos with the Linux cctools and the iPhoneOS16.5
SDK (`xnu-deps/setup.sh`), not a source edit alone.

The loader-side work is not wasted: `struct loader_block` ("RDWBLOCK" v3) plus `ufs_shared_pa=` is
exactly what `redwood_ufs_init()` reads, and the field layout and validation rules are now known:

| field | required value |
|---|---|
| `magic` | `0x4b434f4c42574452` "RDWBLOCK" |
| `version` | 3 |
| `size` | `sizeof(struct loader_block)` |
| `parts` | ≤ 160 |
| `buffer_pa` | a kernel-readable buffer, `buffer_size` bytes |
| `native.hc_pa` | must equal the compiled `UFSHC_PHYS` (the 0x1d84000 problem) |
| `native.slots` | must equal 32 |
| `native.ucd_offset` | ≥ 32 × 32, 128-aligned |
| `native.ucd_size` | ≥ `1024 + 16 × (slot_buffer / 256K + 1)`, 128-aligned |
| `native.area_size` | ≥ `ucd_offset + 32 × ucd_size` |

## Resolved, measured on the phone (2026-12-11, after the rebuild)

The page works. Everything above that says otherwise is superseded by these runs.

```
loader page at 0x146000000: ufs_xnusys, 2097152 blocks
ufs: 1 partitions of the phone's storage as /dev/ufs_NAME and /dev/rufs_NAME, read only,
     through the loader's page at 146000000 and its 24 KB buffer
ufs: DKIOCGETBLOCKSIZE part 0 -> 4096
ufs: first read: part 0 blkno 0 bsize 4096 len 4096 size 8589934592
```

Three things had to be right, and each was found by a run:

1. **The page's address must be inside the XNU window.** `ml_io_map_unmappable()` only reaches memory the
   kernel was given; the loader's own `lb` sat at `0x400a0000`, below `XNU_PHYS_BASE` (`0x140000000`). The
   magic then read as garbage and `redwood_ufs_init()` returned with no message. It is now at
   `XNU_PHYS_BASE + 0x06000000` and the buffer at `+0x06010000`.
2. **`sizeof` must match.** The kernel's `struct loader_block` carries `native`, `loader_native` and
   `kernel_native` after `part[]`: **11008 bytes**, with `native` at 10624. A page that stopped at `part[]`
   was 10624 and refused by size alone. `_Static_assert`s in the loader now pin both numbers.
3. **The request's LBA is partition-relative.** `ufs_read_mailbox()` sends `lba` counted from the partition's
   first block; the device counts from the unit's first. Without `start_lba` added, "block 0" read the GPT
   and APFS saw `00 00 00 00` where `NXSB` had to be, so `mount` returned `EINVAL` from
   `apfs_vfsops.c:1046`. Fixed in `lb_answer_once()` as `start_lba + lba + off`.

## Where it stands now

This is the boot that works: `flashboot.apfs` (4 MB) as `md0`, `root.apfs` (4 MB) as `md1`,
`rd=md0 root_apfs=ufs_xnusys`. User space starts and reaches the storage:

```
=== init: process 1, started as /redwood/sbin/init ===
-- the iOS root volume on /dev/ufs_xnusys as the root --
[ ok ] sysctl: kernel identifies itself
```

What is left is the block read returning the right bytes, and the loader answering until the kernel
has what it needs. The kernel is on core 7 (`XNU_BOOT_CORE=7`) so that core 0 can answer
(`lb_serve()`), which is the shape the reference uses.
