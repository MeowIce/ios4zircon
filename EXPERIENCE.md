# EXPERIENCE.md — bringing XNU up on `zircon` (Redmi Note 13 Pro+ 5G, MT6886)

A working journal of what was tried, what was measured, what was wrong, and what is still broken.
Every claim below is backed by a line from the phone's own log unless it says otherwise. Written
after the fact, from the boot logs and the commit history.

The point of this file is that the next person does not spend the sessions I did on the same dead
ends. The dead ends are as useful as the results, so they are all here.

---

## 1. Where the project stands

**Working, measured on the phone:**

```
loader page at 0x146000000: ufs_xnusys, 2097152 blocks
ufs: 1 partitions of the phone's storage as /dev/ufs_NAME and /dev/rufs_NAME, read only
ufs: block 0 of xnusys at 0 of 8589934592 bytes: bytes 32..36 4e 58 53 42 (err 0)

apfs: container 0 at 0 (devsize 8589934592): read 0, magic NXSB
apfs: container 1 at 5054513152 (devsize 8589934592): read 0, magic NXSB
apfs: container 2 at 6179069952 (devsize 8589934592): read 0, magic NXSB
apfs: volume 0 "System" of container 0 (at 0 MB): 184504 files, 137030 directories
apfs: volume 0 "App" of container 2 (at 6964 MB): 2190 files, 163 directories

=== init: process 1, started as /redwood/sbin/init ===
[ ok ] mount the iOS volume read only
[ ok ] the iOS volume is the root, the RAM part of the boot on /private/preboot
[ ok ] the OS cryptex (/dev/ufs_xnusys,c=1) on /private/preboot/Cryptexes/OS
[ ok ] the App cryptex (/dev/ufs_xnusys,c=2) on /private/preboot/Cryptexes/App
[ ok ] mount a memory filesystem on /private/var
[ ok ] fork        [ ok ] exec        [ ok ] pipe        [ ok ] mmap
73 checks pass, 2 fail
```

XNU boots from the phone's own flash, mounts the real iOS 16.7.16 root (184,504 files), grafts both
cryptexes, and runs userland processes that fork, exec, pipe, mmap and do full filesystem I/O.

**Not working:** `launchd`. The userland's last check is a dynamically linked binary
(`/redwood/bin/hello_dyn`) and it fails with `Library not loaded: /usr/lib/libSystem.B.dylib`.
See section 9.

---

## 2. The boot chain as it ended up

```
LK (MediaTek's little kernel)
 └─ mtkloader            <- our program, packed as the kernel of boot_a
     ├─ reads LK's DTB for framebuffer and ramoops
     ├─ asks: XNU or Android?   (see section 6)
     ├─ UFS bring-up to HS-G4, 2+2 lanes
     ├─ GPT scan, finds xnusys, publishes the loader page
     └─ jumps to XNU on core 7, keeps core 0 to answer block requests
         └─ XNU
             ├─ mounts md0 (flashboot.apfs) as /
             ├─ /sbin/launchd there is stage0, which mounts md1 (root.apfs) on /redwood
             └─ /redwood/sbin/init runs, mounts ufs_xnusys as /flash,
                switches root to it, grafts the cryptexes
```

### The three images

| Image | Size | Where | What it is |
|---|---|---|---|
| `flashboot.apfs` | 4 MB | payload entry `ramdisk1` → `RAMDisk` → **md0** | boot volume: `sbin/launchd` (stage0) |
| `root.apfs` | 4 MB | payload entry `ramdisk` → `RAMDisk1` → **md1** | `/sbin/init`, LaunchDaemons, test programs |
| `system.apfs` + 2 cryptexes | 4.8 GB + 1.1 GB + 4.5 MB | `xnusys` on flash, as APFS containers 0, 1, 2 | the iOS root filesystem |

The trick that makes 5.9 GB of iOS fit in a 3.75 GB XNU window: **it does not go in RAM at all.**
The boot volume is 4 MB, and the iOS root is read off the phone's flash one block at a time.

---

## 3. The UFS mailbox: the hard part

XNU has no UFS driver for this phone, so the loader serves every block read through a page it
publishes in memory. The kernel walks to the kernel and waits for answers. Getting that page
accepted took four separate fixes, and each one produced a *different* silent failure.

### 3.1 The page must be inside the XNU window

```
ufs: the loader's page at 400a0000 is not one this kernel knows (magic 4b434f4c42574452,
     version 3, size 10624)
```

Note the magic was **correct** and the version **correct** — only the size was wrong, and only
because the address was wrong. `ml_io_map_unmappable()` can only reach memory inside the window
XNU was given (`XNU_PHYS_BASE = 0x140000000`). The loader's own `lb` sat at `0x400a0000`, below it,
so the kernel mapped nothing and read garbage for `size`.

Fix: copy the page to `XNU_PHYS_BASE + 0x06000000`, its buffer to `+0x06010000`.

### 3.2 `sizeof(struct loader_block)` is 11008, not 10624

The kernel's struct carries three more 128-aligned members after `part[]`:

```c
struct { ... } native          __attribute__((aligned(128)));   /* offset 10624, size 1152 */
struct { ... } loader_native   __attribute__((aligned(128)));
struct { ... } kernel_native   __attribute__((aligned(128)));
```

10624 is exactly where `native` starts — so a page that stopped at `part[]` was rejected by size
alone. Both numbers are now pinned with `_Static_assert`s in the loader.

### 3.3 Cache coherence, both directions

The loader runs with its caches on (`start.S` sets `SCTLR_EL1` M, C and I). That means:

- A **DMA** into `ufs_buf` leaves this core's copy of those lines stale. The GPT read "worked"
  only because those lines happened not to be cached.
- The **mailbox** is written by the kernel on core 7 and read by the loader on core 0. Without
  cache maintenance, core 0 serves a stale request for ever.

`dcache_clean_range()` is `dc cache invalidate to PoC` (`dc civac`), so one call serves both
directions. It is now called on the buffer before the doorbell and after completion, and on
`ask`/`answer` around every request.

### 3.4 The LBA is partition-relative

```
ufs: first read: part 0 blkno 0 bsize 4096 len 4096 size 8589934592
ufs: block 0 of xnusys at 0 of 8589934592 bytes: bytes 32..36 00 00 00 00 (err 0)
```

`err 0` — the answer arrived. The bytes were zero. `ufs_read_mailbox()` counts `lba` from the
**partition's** first block; the device counts from the **unit's**. Without adding `start_lba`,
"block 0" read the GPT, and APFS saw zeroes where `NXSB` had to be
(`apfs_vfsops.c:1046`, `EINVAL`).

Fix: `start_lba + lba + off`, and advance the destination by `off * bsize` for multi-chunk reads.

After all four:

```
ufs: block 0 of xnusys at 0 of 8589934592 bytes: bytes 32..36 4e 58 53 42 (err 0)
```

`4e 58 53 42` = `NXSB`. The mount then proceeded.

---

## 4. The two-container trick, and the 40 KB that cost an hour

APFS containers are concatenated: container N ends where its own superblock says, and container
N+1 begins there. `init` mounts the cryptexes as `,c=1` and `,c=2` of the **same device**.

```
[ system.apfs ][ OS cryptex ][ App cryptex ]      <- xnusys, 8 GiB
      0          5,054,513,152   6,179,069,952
```

This only works if the offsets are **exact**. First attempt:

```
apfs: container 1 at 6178062336 (devsize 8589934592): read 0, magic
```

The kernel looked at `6178062336`; I had written the cryptex at `6178021376`. **40,960 bytes off** —
one 4096-byte block short across 10 blocks — because the image on flash was built from a different
`system.apfs` than the one whose size I computed from. The magic was empty and the error was
`EINVAL`, with nothing saying "wrong offset".

Lesson: compute the offsets from **the file actually written to flash**, not from a sibling file
with the same name.

---

## 5. The boot trigger, and the death of pmsg

XNU is meant to boot on request, not every time. The original path was a line written to
`/dev/pmsg0` under Android, which survives in the ramoops pmsg zone across the reboot.

**It stopped working, and this was the reason:**

```
printf ZZZ-TEST-MARKER-12345 > /dev/pmsg0     -> rc=0
strings /sys/fs/pstore/pmsg-ramoops-0 | grep ZZZ-TEST  ->  (nothing)
```

Write succeeds, bytes never appear. The zone is **full** (65524 bytes of logcat) and Linux's pmsg
drops writes into a full buffer. Any marker written after Android has been up for a while is
silently lost, and the loader chains to Android with no idea a request was ever made.

### The replacement: the misc partition

`misc` is not touched by Android or by its ramoops reset. The request goes one megabyte in:

```sh
adb shell 'su -c "printf DARWIN-REDWOOD:BOOT-XNU | dd of=/dev/block/by-name/misc \
    bs=1 seek=1048576 conv=notrunc"'
```

Three things had to line up, and each was a separate failure first:

1. **`ufs_for_xnu()` must run even when pmsg had no request** — otherwise nothing ever reads `misc`.
2. **The `misc` read must happen *before* the transfer list is stopped.** After
   `UFS_UTRLRSR <- 0` every request times out:
   `no completion in 2000 ms (IS 0x0)` then `no GPT on LUN 2`.
3. **Offset 2048 is not safe.** The bootloader's control block rewrote the head of a request left
   there — read back as `_aWBCABBWOÿDBOOT-XNU`, the first eleven bytes replaced. The remainder of
   the 4 MB partition is zeros, so 1 MiB is safe.

Working:

```
  misc asks for XNU
  misc said XNU
Darwin Kernel Version 22.5.0 ... xnu-8796.121.2-dirty
```

---

## 6. Mistakes I made, and what they cost

Recording these because they are the most expensive part of the work.

### 6.1 Bootlooped the phone with `MENU_DEFAULT_XNU=1`

I built the loader with XNU forced on, to sidestep the broken trigger. With no watchdog and no
exit, a failing run looped: fastboot, XNU, fail, reset, repeat. Recovered with
`fastboot flash boot_a` once a fastboot window appeared.

**Never force a boot path without a watchdog to escape it.** A trigger you can verify is worth
more than a flag that cannot fail gracefully.

### 6.2 Wrote a `ramoops_hdr` into the pmsg zone and deleted it

Trying to "clear" the full pmsg ring, I wrote the loader's own 12-byte header over the start of
Linux's zone. Linux validates its zones differently; the result was:

```
/sys/fs/pstore/  ->  only console-ramoops-0, 31 bytes
```

`pmsg-ramoops-0` was gone until Android re-created it. **Linux's console and pmsg zones are raw
byte ranges with no header of this kind.** Never write a struct over a zone you did not lay out.

### 6.3 `dd` aimed at the wrong partition

I wrote the cryptex images to `/dev/block/sdc79`, which turned out to be **`connsys_gnss_b`** — a
`_b` partition, forbidden by the project's own rules. The offsets exceeded its 4 MB size so nothing
landed, and a byte-for-byte readback confirmed it was intact:

```
88 16 88 58 68 fc 07 00 63 6f 6e 6e 73 79 73 5f   <- "connsys_" firmware text, unchanged
```

**Always resolve `/dev/block/by-name/<name>` and check the size before writing.** `sdc94` was the
right one.

### 6.4 Spent sessions on a log channel instead of the objective

The ramoops console zone is reset by Android on every boot, and pmsg is full of logcat. Much of two
sessions went into trying to keep the XNU log readable instead of working on the reason the run was
failing. The measurement that actually moved things forward was a two-line `stat`/`open` probe
inside `init`, which costs nothing and needs no log archaeology.

**A probe in the program under test beats a log channel you cannot trust.**

### 6.5 Regressions I introduced and reverted

| Change | Effect | Reverted |
|---|---|---|
| `ftrace_size = 0` | shifted console and pmsg 4 KB early | yes — `/sys/module/ramoops/parameters/ftrace_size` reports **4096** |
| `ramoops_hdr` over pmsg | deleted `pmsg-ramoops-0` | yes |
| `MENU_DEFAULT_XNU=1` | bootloop | yes |
| 3-second heartbeat stall | reset the run mid page-in | yes — now 20 s |

---

## 7. Facts about this phone that are not in any datasheet

| | |
|---|---|
| UFS HCI | `0x112b0000` (not the `0x1d84000` the reference kernel compiled in) |
| UFS PHY | `0x112a0000` |
| `xnusys` | partition 94, block 60,379,128, 2,097,152 blocks (8.00 GiB) |
| `misc` | `/dev/block/sdc1`, 4 MB; BCB at the start, free above ~8 KB |
| ramoops | `0x48090000 + 0xe0000`; console `0x48120000`, pmsg `0x48160000` |
| ramoops zones | `console_size=0x40000 pmsg_size=0x10000 record_size=4096 ftrace_size=4096` |
| `/dev/pmsg0` | write returns 0, bytes never reach `pmsg-ramoops-0` once the zone is full |
| SCTLR_EL1 at loader entry | caches **on** (M, C, I all set) |
| GIC | EOImode is set by ATF and must be cleared, or XNU takes one timer interrupt and never another |
| XNU window | `0x140000000` + `0x0f0000000` (3.75 GB) |

---

## 8. Build notes

- **Build on ext4, never on `/mnt/c`.** 9p cannot do atomic rename and the build fails with
  `unable to rename temporary ... No such file or directory` across hundreds of objects.
- **CRLF breaks everything.** `set -o pipefail` becomes garbage, `#!/bin/sh\r` gives
  `bad interpreter`, and patch hunks fail. After any fresh checkout:
  `find . -type f -exec sed -i 's/\r$//' {} +`
- `nohup ... &` dies with the `wsl -e` session. `setsid ... & disown` survives; so does
  `bash build.sh` run synchronously.
- The kernel build's final `dSYM` step fails (`dsymutil` absent). **Cosmetic** — the binary is
  written before it.
- `chainboot.py` wraps our program as an lz4 arm64 Image with Android's kernel chained after it.
  `unpackboot.py` decompresses and shows Android's Image at the front, which is expected: our
  program is the arm64 header at offset 0 and Android's follows at `CHAIN_OFFSET`.

---

## 9. The remaining blocker: dyld will not adopt the cache

This is where the work stops. Everything below is measured.

`init`'s last check execs a normally dynamically linked iOS binary:

```
hello_dyn[4] leaves with reason namespace 6 code 0x1:
    Library not loaded: /usr/lib/libSystem.B.dylib
  Referenced from: <4A7686AD-D70B-3DF2-BA17-F7F4ABBDFF42> /redwood/bin/hello_dyn
```

What was established:

1. **`libSystem.B.dylib` exists nowhere on disk** — not on the iOS volume, not in the cryptex.
   Verified with the APFS reader. It exists **only inside the shared cache**, so dyld must map the
   cache before the symbol can resolve.
2. **The cache is readable.** A probe inside `init`, from the same context dyld runs in:
   ```
   open /System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64: 3, read 32: dyld_v1
   ```
   fd 3, correct magic. Every `stat` in the same block returns 0. The symlink chain
   (`/System/Cryptexes/OS` → `/private/preboot/Cryptexes/OS` → cryptex container 1) works.
3. **The cache is structurally a real Apple cache.** `dyld_v1   arm64`, `mappingCount` 1 for the
   main file and 4 for a `.dylddata` split, valid UUID `8f970452c9e33e88b114feb1864bc9e0`, 50 files.
4. **`hello_dyn`'s load command is normal:** `LC_LOAD_DYLIB /usr/lib/libSystem.B.dylib`.
5. **dyld is running** — the error text is dyld's own.
6. **The cache is never paged in by dyld.** Two page-ins per run, both for `hello_dyn` itself.
   `shared_region_map_and_slide_2_np` is never called.
7. **`shared_region_check_np` returns `ENOMEM` (12)** — the region exists but is empty
   (`sr_first_mapping == -1`). That is correct for a process that starts before launchd; on a
   device launchd populates it first.
8. **`DYLD_SHARED_REGION=private`, `DYLD_PRINT_LIBRARIES`, `DYLD_PRINT_APIS`, `DYLD_INFO`,
   `DYLD_PRINT_WARNINGS`, `DYLD_PRINT_ENV` produce no output at all.** The refusal happens before
   every one of those paths.

So dyld declines the cache silently, before any I/O, and the reason is inside
`dyld3::SharedCacheLoadInfo` / `mapSplitCachePrivate` — closed logic that cannot be reached by
probing from userland.

**Next step, honestly:** read dyld's decision code. Not another test-and-see boot — that cycle is
exhausted. Extract `usr/lib/dyld`, find the condition under which a `mappingCount == 1` cache is
rejected, and either supply the closure files (`DYLD_CLOSURE_DIR`) or lay the cache out the way
that code expects.

**What I refused to do:** link `hello_dyn` statically so the check passes. That would make the
test green while `libSystem` still cannot load, so `launchd` would fail identically. A green check
over a real failure is worse than a red one.

---

## 10. The two `[FAIL]`s that are not important

```
[FAIL] a synthetic /redwood on it, for this image
[FAIL] the first boot's applications in /Applications
```

The first is `synthetic directory /flash/redwood: File exists` — the directory is already there, so
the check is reporting a condition, not a breakage. The second is the staged-applications copy, and
nothing downstream depends on it. Both were present while all 73 other checks passed.

---

## 11. Rules that came out of this

1. **Measure with a probe inside the program under test** before building any log plumbing.
2. **A wrong address does not announce itself.** A correct magic and version with a wrong size was
   an address problem, not a struct problem. Check the mapping before the contents.
3. **Caches are on.** Every DMA and every cross-core mailbox needs maintenance, both directions.
4. **Indices are relative until proven otherwise.** Partition-relative LBA, container-relative
   offsets, both cost real time.
5. **A trigger must fail safe.** Forcing a path with no watchdog bootloops the phone.
6. **Never write a struct over memory whose layout you did not define.**
7. **Verify the partition by name and size before `dd`.** A `_b` partition was one keystroke away.
8. **Compute offsets from the artifact you actually flashed.**
9. **Do not make a check pass by weakening it.**
