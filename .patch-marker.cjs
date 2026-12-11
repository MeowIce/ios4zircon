const fs = require("fs");
const p = "device/zircon/mtkloader/mtkloader.c";
let s = fs.readFileSync(p, "utf8");
let n = 0;
function rep(from, to) {
  if (!s.includes(from)) { console.error("MISS:", JSON.stringify(from.slice(0, 70))); process.exit(1); }
  s = s.replace(from, to); n++;
}

rep(
`/* Run state, kept in DRAM across the watchdog reset (three copies: a bit may flip). */
#define MARKER_PA           PLAT_MARKER_PA
#define MARK_RUNNING        0x4e52584eu /* "NXRN" */
#define MARK_DONE           0x4e44584eu /* "NXDN" */
`,
`/* Run state. The flags live in the ramoops pmsg zone, not at MARKER_PA: that address is a
 * firmware-reserved range on the MT6886 (/proc/iomem 23f000000-23f1fffff) and read 0 at every boot,
 * so the rescue path never ran and XNU's log was never saved. The pmsg zone is proven to survive a
 * reset -- the XNU boot request travels in it. */
#define MARKER_PA           PLAT_MARKER_PA
#define MARK_RUNNING        0x4e52584eu /* "NXRN" */
#define MARK_DONE           0x4e44584eu /* "NXDN" */

static const char run_flag[] = "ZIRCON-RUNNING";
static const char done_flag[] = "ZIRCON-XNU-DONE";
static int pmsg_put(const char *flag, uint32_t n);
static int pmsg_take(const char *flag, uint32_t n);
`);

rep(
`static void marker_set(uint32_t v)
{
	for (int i = 0; i < 3; i++) {
		wr32(MARKER_PA + 64 * i, v);
	}
}

static uint32_t marker_get(void)
{
	uint32_t a = rd32(MARKER_PA), b = rd32(MARKER_PA + 64), c = rd32(MARKER_PA + 128);
	return (a == b || a == c) ? a : (b == c ? b : 0);
}`,
`static void marker_set(uint32_t v)
{
	if (v == MARK_RUNNING) {
		pmsg_put(run_flag, sizeof(run_flag) - 1);
	} else if (v == MARK_DONE) {
		pmsg_put(done_flag, sizeof(done_flag) - 1);
	}
}

static uint32_t marker_get(void)
{
	if (pmsg_take(done_flag, sizeof(done_flag) - 1)) {
		return MARK_DONE;
	}
	if (pmsg_take(run_flag, sizeof(run_flag) - 1)) {
		return MARK_RUNNING;
	}
	return 0;
}`);

rep(
`static int xnu_requested(void)
{
	return pmsg_take(boot_xnu_flag, sizeof(boot_xnu_flag) - 1);
}`,
`/* Append a flag to the zone and clean the cache, so the next loader reads it from DRAM. */
static int pmsg_put(const char *flag, uint32_t n)
{
	volatile struct ramoops_hdr *h = (volatile struct ramoops_hdr *)RAMOOPS_PMSG;
	volatile char *d = (volatile char *)(RAMOOPS_PMSG + sizeof(struct ramoops_hdr));
	uint32_t cap = RAMOOPS_PMSG_SIZE - sizeof(struct ramoops_hdr);

	if (!RAMOOPS_PMSG || RAMOOPS_PMSG_SIZE <= sizeof(struct ramoops_hdr)) {
		return 0;
	}
	if (h->sig != RAMOOPS_SIG || h->size > cap) {
		h->sig = RAMOOPS_SIG;
		h->start = 0;
		h->size = 0;
	}
	for (uint32_t k = 0; k < n; k++) {
		d[h->start] = flag[k];
		if (++h->start == cap) {
			h->start = 0;
		}
		if (h->size < cap) {
			h->size++;
		}
	}
	dcache_clean_range(RAMOOPS_PMSG, RAMOOPS_PMSG_SIZE);
	return 1;
}

static int xnu_requested(void)
{
	return pmsg_take(boot_xnu_flag, sizeof(boot_xnu_flag) - 1);
}`);

rep(
`	if (mark == MARK_RUNNING) {
		rescue_log();
		dbg_delay_ms(5000);`,
`	if (mark == MARK_RUNNING) {
		rescue_log();
		/* DRAM is behind the cache: clean the zone before Android's own ramoops init resets it. */
		plog_flush();
		dbg_delay_ms(5000);`);

fs.writeFileSync(p, s);
console.log("patched", n, "sites");
