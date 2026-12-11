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
