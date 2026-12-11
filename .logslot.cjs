const fs=require("fs");
let c=fs.readFileSync("device/zircon/mtkloader/mtkloader.c","utf8").replace(/\r\n/g,"\n");
let n=0;
const rep=(a,b)=>{if(!c.includes(a)){console.error("MISS",JSON.stringify(a.slice(0,60)));process.exit(1);}c=c.replace(a,b);n++;};

// A log slot at the very end of xnusys: outside the APFS image, owned by nobody else.
rep(`#define PROBE_PA            PLAT_PROBE_PA`+""+`\n`,"");  // no-op guard if absent
c=c.replace(`/* Run state. The flags live in the ramoops pmsg zone`,`/* The XNU log slot: the last 64 KiB of an xnusys partition that carries a system image of known size.
 * Android never writes there (it is past the image), so a kernel log kept here survives a reboot in a
 * way neither ramoops zone does: the console zone is reset by Android's own ramoops init, and pmsg is
 * shared with Android's traffic and wraps. The loader learns the slot from UFS: partition end minus the
 * image size it is told, or 0 when unknown -- then nothing is written. */
static uint64_t log_slot_lba;      /* absolute LUN 2 block of the slot, 0: no slot */
#define LOG_SLOT_BLOCKS 16u        /* 64 KiB at 4 KiB blocks */

/* Run state. The flags live in the ramoops pmsg zone`);

fs.writeFileSync("device/zircon/mtkloader/mtkloader.c",c);
console.log("patched",n);
