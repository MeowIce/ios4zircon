# Log road on zircon — the probe result, 2026-12-11

The question: why does XNU's console never reach the next Android boot, and where can a loader keep a
log that survives a reset on this phone? Answered by instrumenting the loader and reading the panel and
pstore, not by reasoning about the hardware.

## What was measured

| Probe | Address | Result |
|---|---|---|
| Reserved pstore DRAM, fixed word | `0x48080000` (first page of `48080000-4817ffff reserved`, 64 KiB below ramoops) | Magic `ZRPO` never appeared; the page read back **the same garbage on two consecutive boots** (`pm=0xcceeddff`) |
| Linux System RAM, fixed word | `0x23efe0000` (inside `140000000-23effffff System RAM`) | Read back garbage (`0xbac01707`), Android had overwritten it |
| ramoops console zone | `0x4811f000` (computed by Linux's `ramoops_probe` layout; the loader prints it) | Only the **last two lines** ever survived: `boot: Android` / `starting Android` |
| ramoops pmsg zone | `0x48160000` | A flag written from Android to `/dev/pmsg0` **did** survive a reboot (`PROBE-2` was found after restart), so this zone is the one durable channel |

## What this means

1. **Reserved DRAM is not preserved across a reset here.** The pstore block is `no-map`, but the loader's
   writes into it do not survive; whether the block is cleared by the preloader or the writes never reach
   DRAM through the loader's cached mapping is undecided by this probe and does not need deciding now.
2. **A log written only in cache is lost.** `plog_putc` wrote through a cacheable mapping and nothing
   flushed it, so every line except those written after the final flush disappeared when Android's
   ramoops init reset the zone. Fixed: `plog_flush()` is now a real inline in `mtkdbg.h` and runs on every
   newline. **This fix has not yet been shown to keep a longer log** — it was made after the last
   instrumented boot that still showed two lines, and the following boots were probe builds.
3. **pmsg is the only channel proven to survive a reboot**, which is why the run/done flags live there now.

## The loader fixes this session produced

| Bug | How it showed | Fix |
|---|---|---|
| `plog_flush` declared `static inline` in the header, defined `static` in the `.c` — two different functions, the header's calls bound to an empty one | Only 31 bytes in `console-ramoops-0`; disassembly showed the inlined call doing nothing | real inline in `mtkdbg.h`, called per newline |
| Run flag at `MARKER_PA 0x23f000000`, a firmware-reserved range that reads 0 | `marker` printed a stale `MARK_DONE` (`0x4e44584e`) and the rescue path never ran | flags in the pmsg zone |
| `marker_get()` ran before `lk_facts_read()` moved the zones | `pmsg 0x48160000` printed, but the read happened at address 0 | moved after zone setup |
| Stale `MARK_DONE` shadowed a fresh `MARK_RUNNING` | the boot after a return went straight to Android | RUNNING outranks DONE |

## XNU on the phone

The panel showed the loader's `xnu_returned()` block — the "what the screen showed when XNU came back"
screen — which means the kernel **started and returned to the loader**, not that it hung. Its reason and
code were printed on that screen and were not captured before Android came back. That is the next thing
to capture, and with the unflushed-cache bug now fixed the pmsg zone is the place to put it.
