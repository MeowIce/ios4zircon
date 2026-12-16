#!/bin/sh
# One USB capture. The console can echo each record twice.
set -eu
LC_ALL=C awk '
{ sub(/\r$/, "") }
/the compiler library Mali-G610 \(Panfrost\)$/ { renderer = 1 }
/command stream RAN ON THE GPU: .*extract 0x218, CS ack 0x1, fault 0, fatal 0$/ && renderer { gpu = 1 }
/^panthor: draw retired [1-9][0-9]* point [1-9][0-9]*$/ && gpu { retired = 1 }
/^drvtest: result / {
    if (!retired || $0 != "drvtest: result 4 928b847d aea7a099 cac3bcb5 e6dfd8d1") bad = 1
    result = 1
}
/drvtest: SIGNAL|drvtest: draw: DIFFERENT|panthor: submission .* failed/ { bad = 1 }
END {
    if (bad || !result) {
        print "Metal draw failed: need Mali-G610, clean GPU retirement, completed command buffer and exact pixel" > "/dev/stderr"
        exit 1
    }
    print "Mali-G610 offscreen Metal pixel matched"
}' "$1"
