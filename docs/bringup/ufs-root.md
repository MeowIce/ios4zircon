# UFS root on xnusys — measured 2026-12-11

The iOS 16.7.16 root filesystem is on the phone's flash and XNU runs with it. This page records what is
proven, what the loader had to be fixed to do, and the one thing still standing between this and a booted
user space.

## The image

| | |
|---|---|
| Source | `iPhone10,3,iPhone10,6_16.7.16_20H392_Restore.ipsw` — verified `d22ap` (iPhone X), `20H392` |
| Extracted | rootfs 8.8 GB / 179,442 files, SystemOS cryptex 2.5 GB, App cryptex 10 MB |
| dyld shared cache | 50 chunks, 2.5 GB, from the SystemOS cryptex |
| `select-system.py` | ran **unchanged** on 16.7.16: 43,259 files, 2885 MB |
| `system.apfs` | built by `mkapfs.py -z`: 5.75 GiB, 184,504 files, 137,030 dirs, 2,243 symlinks |
| Placement | `xnusys`, partition 94, sectors `60379128..62476279`, 8.00 GiB, written at 583 MB/s |

Build machine notes: the IPSW's inner DMGs are recovered with `7z e`; extraction **must** happen on WSL's ext4,
not on the Windows 9p mount (321 MB in 12 min there vs 8.8 GB in ~2 min here).

## The GPT change (owner-authorised wipe of userdata's tail)

The phone's table had all 94 entries used, so `xnusys` reused the `flashinfo` entry (a 16 MB factory log
region), moved to the 8 GiB tail cut from `userdata`:

```
userdata 93: 3391488 .. 62476279  ->  3391488 .. 60379127   (225.4 GiB -> 217.4 GiB)
xnusys   94: (was flashinfo)      ->  60379128 .. 62476279  (8.00 GiB)
```

## Resolved: the volume mounts and user space runs (later on 2026-12-11)

The "Not claimed" section below is superseded. These lines are from the phone:

```
ufs: 1 partitions of the phone's storage as /dev/ufs_NAME and /dev/rufs_NAME, read only
ufs: DKIOCGETBLOCKSIZE part 0 -> 4096
ufs: block 0 of xnusys at 0 of 8589934592 bytes: bytes 32..36 4e 58 53 42 (err 0)

apfs: container 0 at 0 (devsize 8589934592): read 0, magic NXSB
apfs: container 1 at 5054513152 (devsize 8589934592): read 0, magic NXSB
apfs: container 2 at 6179069952 (devsize 8589934592): read 0, magic NXSB
apfs: volume 0 "System" of container 0 (at 0 MB): 184504 files, 137030 directories
apfs: volume 0 "App" of container 2 (at 6964 MB): 2190 files, 163 directories

[ ok ] mount the iOS volume read only
[ ok ] the iOS volume is the root, the RAM part of the boot on /private/preboot
[ ok ] the OS cryptex (/dev/ufs_xnusys,c=1) on /private/preboot/Cryptexes/OS
[ ok ] the App cryptex (/dev/ufs_xnusys,c=2) on /private/preboot/Cryptexes/App
[ ok ] mount a memory filesystem on /private/var
[ ok ] read a 300 KB file and verify every byte
[ ok ] mmap the file and verify every byte (page-in)
[ ok ] shared mapping: what is stored through memory is seen by read()
[ ok ] fork
[ ok ] exec a second program from the image, collect its exit status
[ ok ] pipe from a child process
```

`init` reports **73 checks passing, 2 failing**. The two failures are mount points that already exist
(`synthetic directory /flash/redwood: File exists`) and the staged-applications copy; neither stops
anything that follows. Processes fork, exec, pipe, mmap and do full read/write filesystem I/O on the
iOS volume, so user space is running.

### Three defects that had to be fixed for the mount

1. **The page's address.** `ml_io_map_unmappable()` only reaches inside the XNU window; `lb` sat at
   `0x400a0000`, below `XNU_PHYS_BASE`. Now at `XNU_PHYS_BASE + 0x06000000`.
2. **`sizeof(struct loader_block)`.** 11008, not 10624: `native`, `loader_native` and `kernel_native`
   follow `part[]`, and `native` alone lands at 10624. `_Static_assert`s pin both.
3. **Cache coherence, both ways.** The loader runs with its caches on, so a DMA into `ufs_buf` needs
   `dc civac` before the doorbell and after completion, and the kernel's mailbox needs the same on
   `ask`/`answer` -- core 7 writes them and core 0 reads them.

The LBA is partition-relative and `start_lba` was missing too: without it "block 0" read the GPT and
APFS saw zeroes where `NXSB` had to be (`apfs_vfsops.c:1046`, `EINVAL`).

## Still standing: the dyld shared cache

`/bin/hello_dyn` is the last check and fails: `Library not loaded: /usr/lib/libSystem.B.dylib`, which
lives only in the shared cache. The cache is where dyld looks
(`System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64.*`, 56 entries in container 1), and
`/System/Cryptexes/OS` is a symlink to `/private/preboot/Cryptexes/OS` in the volume, but
`shared_region_check_np` reports no region: `vm_shared_region_start_address() failed`. That is the
kernel's shared-region path, not the storage one.

### The boot request now goes through misc (measured later the same day)

`/dev/pmsg0` is dead on this Android build: `printf ... > /dev/pmsg0` returns 0 and the bytes never
appear in `pmsg-ramoops-0` (the zone is full at 65524 bytes and Linux's pmsg drops writes into it).
The request is written to `misc` instead, one megabyte in -- the first kilobytes are the bootloader
control block, which rewrote the head of a request left at 2048. This works:

```
misc asks for XNU
misc said XNU
Darwin Kernel Version 22.5.0 ... xnu-8796.121.2-dirty
=== init: process 1, started as /redwood/sbin/init ===
[ ok ] mount the iOS volume read only
73 checks pass, 2 fail
```

Three conditions in `mtkloader`: `ufs_for_xnu()` runs even when pmsg had no request, the misc read
happens *before* the transfer list is stopped (after that every request times out with
`no completion in 2000 ms` / `no GPT on LUN 2`), and the early `if (!boot_choice(...)) chain_android()`
is gone, since it took Android before anything could look in misc.

Write the request with:

```
adb shell 'su -c "printf DARWIN-REDWOOD:BOOT-XNU | dd of=/dev/block/by-name/misc bs=1 seek=1048576 conv=notrunc"'
```

### dyld: what is left, precisely

`hello_dyn` reports `Library not loaded: /usr/lib/libSystem.B.dylib`, and that file exists **nowhere on
disk** -- not in the cryptex either. It exists only inside the shared cache, so dyld must map the cache
before the symbol can resolve. Measured: only two page-ins happen, both for `hello_dyn`'s own binary;
the cache is never read, and `shared_region_map_and_slide_2_np` is never called. The paths all resolve
from init's own context (`stat` returns 0 for the directory, the cache file, and both cryptex links),
and `DYLD_SHARED_REGION=private` for the child changes nothing. The next step is dyld's own cache
validation, which fails silently before any I/O.

Both CRCs recomputed and verified, 94 partitions, **zero overlaps**. `sgdisk` refuses to write while
`/data` is mounted, so the table was edited offscreen and the 34 GPT sectors written with `dd`. Android
still boots and `/data` is intact — only the unused tail was given away.

## What the loader proved

```
ZIRCON-UFSOK 3994ff8      LBA 60,379,128 = the first sector of xnusys, exactly
ZIRCON-UFSBLK 200000      2,097,152 blocks x 4096 = 8.00 GiB
XNU-RET r=0 c=0           the kernel ran and returned through its own loader_return
```

The loader scanned the GPT, found `xnusys`, handed a live UFS controller to the kernel with
`ufs_root=1 ufs_lun=2 ufs_lba=… ufs_blocks=…`, and XNU ran.

## Loader bugs fixed to get here

| Bug | Effect | Fix |
|---|---|---|
| a stale `MARK_DONE` was never cleared and was tested **before** the boot request | the boot after any return went straight to Android; a `BOOT-XNU` request was swallowed | request read first; `marker_set(0)` clears both flags; `boot_choice()` takes the already-read value |
| `plog_flush` was `static inline` in the header, `static` in the `.c` | the console stayed in cache and Android's ramoops init wiped it | real inline in `mtkdbg.h`, called per newline |
| run flags lived at `MARKER_PA` (firmware-reserved, reads 0) | rescue path never ran | flags in the pmsg zone |
| `marker_get()` ran before `lk_facts_read()` | read address 0 | moved after zone setup |
| `save_log` kept the XNU log only in the console zone | lost on the next boot | the tail is mirrored into the pmsg zone too |

## The blocker

`console-ramoops-0` holds 71 bytes after a UFS-root run — Android's ramoops init resets that zone on every
boot — while the pmsg zone is shared with Android's own pmsg traffic and wraps, so the mirrored XNU log
scrolls away. The kernel's own lines (mount result, launchd, panic text) are therefore still unread.

Next step is a log channel that is neither: a small reserved area claimed for the loader alone, or reading
the ring back over USB during the run instead of after it. The `xl` flow in the reference does the latter,
and its loader takes commands over USB; this port's loader does not yet.

## Not claimed

That iOS boots. The kernel runs with the UFS root attached, but no line has yet been read that shows the
APFS volume mounted off `xnusys`, and `/sbin/launchd` being executed off it. Unproven stays unproven.
