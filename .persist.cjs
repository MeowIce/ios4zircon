const fs=require("fs");
let c=fs.readFileSync("device/zircon/mtkloader/mtkloader.c","utf8").replace(/\r\n/g,"\n");
let n=0;
const rep=(a,b)=>{if(!c.includes(a)){console.error("MISS",JSON.stringify(a.slice(0,60)));process.exit(1);}c=c.replace(a,b);n++;};

// Persist what save_log kept to the partition's spare tail. Header: "ZLOG", generation, length, crc-ish sum.
rep(`	plog_putc('\\n');
	fbc.base = fb;`,
`	plog_putc('\\n');
	fbc.base = fb;

	/*
	 * Keep the log on the partition as well. The ramoops console zone is reset by Android's own
	 * ramoops init on every boot, and pmsg is shared with Android's traffic and wraps, so a 26 KB
	 * kernel log has no home in RAM. xnusys is 8 GiB for a 5.75 GiB image: the spare tail past the
	 * image is written by nobody else, and the loader already drives the controller.
	 */
	if (ufs_xnu_ok && ufs_xnu_blocks > (LOG_TAIL_BLOCKS + 4)) {
		uint64_t at = ufs_xnu_lba + ufs_xnu_blocks - LOG_TAIL_BLOCKS - 1;
		uint32_t room2 = LOG_SLOT_BYTES, wr = 0;
		uint8_t *b = (uint8_t *)(uintptr_t)ufs_buf;

		/* header block: magic, length, and the flushes of this run */
		for (uint32_t i = 0; i < 4096; i++) {
			b[i] = 0;
		}
		b[0] = 'Z'; b[1] = 'L'; b[2] = 'O'; b[3] = 'G';
		uint32_t len32 = PLOG_HDR->size < room2 ? PLOG_HDR->size : room2;
		b[4] = (uint8_t)len32; b[5] = (uint8_t)(len32 >> 8);
		b[6] = (uint8_t)(len32 >> 16); b[7] = (uint8_t)(len32 >> 24);
		uint32_t start32 = PLOG_HDR->start;
		b[8] = (uint8_t)start32; b[9] = (uint8_t)(start32 >> 8);
		b[10] = (uint8_t)(start32 >> 16); b[11] = (uint8_t)(start32 >> 24);
		b[12] = (uint8_t)(PLOG_CAP); b[13] = (uint8_t)(PLOG_CAP >> 8);
		b[14] = (uint8_t)(PLOG_CAP >> 16); b[15] = (uint8_t)(PLOG_CAP >> 24);
		dcache_clean_range((uint64_t)(uintptr_t)ufs_buf, UFS_BUF_SIZE);
		(void)ufs_write10(2, (uint32_t)at, 1, 4096);
		wr = 1;
		/* then the ring verbatim, one block at a time */
		uint64_t dumped = 0;
		while (dumped < len32) {
			uint32_t take = len32 - dumped < 4096 ? (uint32_t)(len32 - dumped) : 4096;
			for (uint32_t i = 0; i < take; i++) {
				uint32_t from = (start32 + PLOG_CAP - len32 + dumped + i) % PLOG_CAP;
				b[i] = (uint8_t)PLOG_DATA[from];
			}
			for (uint32_t i = take; i < 4096; i++) {
				b[i] = 0;
			}
			dcache_clean_range((uint64_t)(uintptr_t)ufs_buf, UFS_BUF_SIZE);
			if (ufs_write10(2, (uint32_t)(at + wr), 1, 4096)) {
				break;
			}
			wr++;
			dumped += take;
		}
		out("log kept on the partition: ");
		out_dec(wr);
		out(" blocks at ");
		out_dec(at);
		out("\\n");
	}`);

// the constants
rep(`static uint64_t ufs_page_pa;`,
`#define LOG_TAIL_BLOCKS  16u              /* 64 KiB kept past the image */
#define LOG_SLOT_BYTES   (LOG_TAIL_BLOCKS * 4096u)
static uint64_t ufs_page_pa;`);
fs.writeFileSync("device/zircon/mtkloader/mtkloader.c",c);
console.log("persist added",n);
