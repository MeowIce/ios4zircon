const fs=require("fs");
let c=fs.readFileSync("device/zircon/mtkloader/mtkloader.c","utf8").replace(/\r\n/g,"\n");
let n=0;
const rep=(a,b)=>{if(!c.includes(a)){console.error("MISS",JSON.stringify(a.slice(0,60)));process.exit(1);}c=c.replace(a,b);n++;};

// 1. Fill the page once the partition is known: one entry, the whole unit, named after the partition.
rep(`		if (ufs_find_part(XNU_UFS_PART, bsize)) {`,
`		if (ufs_find_part(XNU_UFS_PART, bsize)) {
			/* Publish the page XNU reads the partition through (bsd/dev/redwood_ufs.c). */
			for (uint32_t i = 0; i < sizeof(lb); i++) {
				((uint8_t *)&lb)[i] = 0;
			}
			lb.magic = LB_MAGIC;
			lb.version = LB_VERSION;
			lb.size = (uint32_t)sizeof(lb);
			lb.parts = 1;
			lb.buffer_size = UFS_BUF_SIZE;
			lb.buffer_pa = (uint64_t)(uintptr_t)ufs_buf;
			lb.part[0].block_size = bsize;
			lb.part[0].blocks = ufs_xnu_blocks;
			lb.part[0].start_lba = ufs_xnu_lba;
			lb.part[0].unit = 0;
			lb.part[0].lun = 2;
			lb.part[0].flags = LB_PART_UNIT;
			{
				uint32_t k = 0;
				const char *s = XNU_UFS_PART;
				while (*s && k < 35) {
					lb.part[0].name[k++] = *s++;
				}
				lb.part[0].name[k] = 0;
			}
			dcache_clean_range((uint64_t)(uintptr_t)&lb, sizeof(lb));
			ufs_page_pa = (uint64_t)(uintptr_t)&lb;`);

// 2. a place to remember it
rep(`static uint64_t ufs_xnu_lba, ufs_xnu_blocks;`,
`static uint64_t ufs_xnu_lba, ufs_xnu_blocks;
static uint64_t ufs_page_pa;          /* where the loader page lives, for ufs_shared_pa= */`);

// 3. pass it to the kernel
rep(`			at = boot_arg_add(ba->commandLine, at, " ufs_blocks=", ufs_xnu_blocks);`,
`			at = boot_arg_add(ba->commandLine, at, " ufs_blocks=", ufs_xnu_blocks);
			at = boot_arg_add(ba->commandLine, at, " ufs_shared_pa=", ufs_page_pa);`);

fs.writeFileSync("device/zircon/mtkloader/mtkloader.c",c);
console.log("wired",n);
