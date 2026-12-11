# XNU on zircon: what boots, measured 2026-12-11

The chain works. Every line below is from a phone boot, read back from ramoops after the loader returned.

## The run

| Step | Evidence |
|---|---|
| Loader takes the request | `DARWIN-REDWOOD:BOOT-XNU` written to `/dev/pmsg0`, loader starts XNU |
| Kernel starts | `Darwin Kernel Version 22.5.0 ... DEVELOPMENT_ARM64_BCM2837`, `vm_page_bootstrap: 240497 free pages` |
| VM, NVRAM, threads | `VM bootstrap done`, `IONVRAM.cpp: ... _bankSize=0x2000`, `Panicked task ... 33 threads` in the earlier panic path |
| Memory device | `Added memory device md0/rmd0 (01000000/0D000000) at FFFFFFF0082E0000 for 0000000000400000` |
| APFS root | `apfs: volume 0 "redwood" of container 0 (at 0 MB): 6 files, 5 directories, 60 blocks of 4096 used` |
| Init | `load_init_program: attempting to load /sbin/launchd` — no errno, so the file was found and exec'd |
| Orderly end | `Killing all processes`, `vfs_unmountall(system)`, `CPU halted`, `PMRD: sysPowerDownHandler` |
| Loader record | `XNU-RET r=0 c=0 e=22a51a251a f=40080194` in the pmsg zone |

`r=0` is the kernel's orderly-end reason: stage0 ran and called `loader_return()` by design.

## The two panics that had to be cleared first

| Panic | Cause | Fix |
|---|---|---|
| `IOFindBSDRoot: specified root memory device, md0, has not been configured` | payload carried no `ramdisk`; `rd=md0` asked for a device that did not exist | put an APFS image in the payload as `ramdisk`, built with the base repo's `tools/apfs/mkapfs.py` |
| `Process 1 exec of /sbin/launchd failed, errno 2` | the root volume had a shell script at `/sbin/launchd` | put the real `prebuilt/userland/stage0` there (Mach-O) |

## Why it ends instead of continuing

`userland/src/stage0.c` is written for the two-image layout: the root (`md0`) is a small image whose
`/sbin/launchd` is stage0, and stage0 mounts **`/dev/md1`** — the big system image — on `/redwood`, then hands
over to the real init. With no `md1` in the payload, stage0 prints its mount failure and returns to the loader.
That is the designed path, not a fault.

The next real step is therefore the system image: an iOS 16 user space laid out from an IPSW on the builder's own
machine (`refs/hakios-xnu-kernel/ios165/fetch.sh` + `userland/build.sh`), which needs theos with the Linux
cctools and the iPhoneOS16.5 SDK. It is several GB and is never committed.

## Loader fixes this required (all measured, all in `device/zircon/mtkloader/`)

1. `plog_flush` was `static inline` in `mtkdbg.h` and `static` in `mtkloader.c`: two different functions, so the
   header's calls did nothing and the log stayed in cache until Android reset the zone. Now a real inline, called
   on every newline — which is why the whole kernel log came through this time.
2. Run flags moved from `MARKER_PA` (firmware-reserved on this SoC, reads 0) into the pmsg zone, the only channel
   proven to survive a reset.
3. `marker_get()` moved after `lk_facts_read()`, and RUNNING now outranks a stale DONE.
4. `xnu_returned()` writes `XNU-RET r= c= e= f=` into pmsg as its first act.
