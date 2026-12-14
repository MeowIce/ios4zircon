# USB-C boot log console

## Intent

Stream boot logs from the MediaTek phone to a Windows host over its USB-C port. Host capture must not depend on Android, so it can observe early XNU failures.

## Approaches

- **WinUSB control transfers on MTU3 EP0 — chosen.** Uses one USB control endpoint, avoids bulk-endpoint plumbing, and binds on Windows through Microsoft OS 2.0 descriptors. Host polls a bounded log ring by sequence number.
- **CDC ACM.** Requires bulk endpoints and class-specific device support; unnecessary for small log chunks and more controller work.
- **ADB.** Already available on Android, but cannot capture a boot that fails before Android.

## Design

- Loader and XNU append log bytes to bounded, nonblocking rings. USB service never blocks log output.
- EP0 exposes standard enumeration requests, WinUSB-compatible descriptors, and a versioned vendor `GET_LOG` request. Responses carry stage, sequence, length, and loss status.
- Loader services requests by polling; XNU services them through the MTU3 interrupt. Host requests ordered chunks, reports gaps, and reconnects after device reset.
- USB initialization checks existing controller/clock state before touching registers. Do not write flash, Android partitions, userdata, or xnusys as part of capture.

## Constraints and risks

- MTU3, USB2 PHY, and the host connection must survive the LK-to-loader-to-XNU handoffs. Controller readiness and Windows enumeration require device verification.
- The first implementation uses only control transfers; it does not add bulk endpoints, Android services, or persistent log storage.
- If the active bootloader state cannot safely support EP0 reinitialization, stop and report evidence rather than toggling unverified PMIC or secure-monitor state.
