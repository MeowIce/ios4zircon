# Where XNU stops on zircon — 2026-12-11

## The decisive reading

From the loader's own return report on the phone (OCR of the panel, so hex digits are approximate):

```
=== XNU returned to mtkloader: reason 0 (end) code 0x0
tasks 1 processes 0 initproc 0x0
(no panic string)
=== XNU log (26668 bytes) ===
```

`tasks 1` is the kernel's own task and `processes 0` means **no BSD process was ever created**;
`initproc 0x0` follows. The kernel therefore ends before it execs anything, and the 26,668-byte log
is all that was printed before it stopped.

That matches the earlier, reliable run: `r=0 c=0` with `load_init_program: attempting to load
/sbin/launchd` and then an orderly `CPU halted`, with no `apfs: volume ...` line.

## What that rules out

- Not a UFS failure. The bring-up reaches HS-G4, 2+2 lanes, device present, `partition xnusys:
  2097152 blocks (8192 MB)`, controller left up for the kernel.
- Not a panic on the root device: the `IOFindBSDRoot: md0` panic is gone (that was the RAM-disk era).
- Not a missing launchd: an earlier boot found and exec'd `/sbin/launchd`.

## What it leaves

The kernel ends **before** user space, and the one line that would say why — the APFS mount result off
`ufs_root=1` — is exactly the line the log channel has not delivered. Two candidates remain, and the
next boot must distinguish them:

1. `ufs_root=1` never mounts `xnusys` because the kernel's UFS driver expects state the loader did not
   leave it (it is documented as "written, not yet seen on a phone" in the base project).
2. The volume mounts and the kernel still ends before exec, for another reason.

## Caution on the OCR log

That OCR also reported `XNU kernel 35507832 bytes` and `partition xnusys: block 88370120`. Neither
matches this port's payload (15,607,928 bytes) or this disk (62,480,384 sectors), so that capture is
**not** from the image flashed here and is not used as evidence for anything but the UFS bring-up
sequence, which is consistent across both.

## The blocker to fix next

The log channel. `console-ramoops-0` is reset by Android's ramoops init every boot, and the pmsg zone
is shared with Android's own traffic and wraps, so a 26,668-byte kernel log cannot survive in it.
What is needed is either:

- the USB command channel the reference loader has (`xl`), which requires porting a DWC3 gadget to this
  loader — controller `usb0@11201000`, PHY `usb-phy0@11e40000`, and **no USB code exists in the
  MT6768 loader to borrow**; or
- a log area claimed by the loader that Android's ramoops init does not reset.

Until one of those exists, every XNU run on this phone is a one-bit experiment (`r=` and the task
counters), and the APFS mount line stays unread.
