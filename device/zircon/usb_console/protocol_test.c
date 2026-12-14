#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "protocol.h"

static void test_packet_layout_and_truncation(void)
{
    uint8_t packet[USB_LOG_PACKET_SIZE];
    const uint8_t payload[] = {'x', 'y'};
    const uint8_t expected[] = {0x78, 0x56, 0x34, 0x12, 2, USB_LOG_FLAG_DROPPED,
                                USB_LOG_STAGE_XNU, USB_LOG_PROTOCOL_VERSION, 'x', 'y'};

    size_t size = usb_log_packet_build(packet, sizeof(packet), 0x12345678,
                                       USB_LOG_FLAG_DROPPED, USB_LOG_STAGE_XNU,
                                       payload, sizeof(payload));
    assert(size == sizeof(expected));
    assert(memcmp(packet, expected, sizeof(expected)) == 0);

    size = usb_log_packet_build(packet, USB_LOG_HEADER_SIZE + 1, 0,
                                0, USB_LOG_STAGE_LOADER, payload, sizeof(payload));
    assert(size == USB_LOG_HEADER_SIZE + 1);
    assert(packet[4] == 1);
}

static void test_ring_wrap_reports_stale_cursor(void)
{
    uint8_t storage[4];
    uint8_t output[3];
    uint32_t sequence;
    uint8_t flags;
    usb_log_ring_t ring;

    usb_log_ring_init(&ring, storage, sizeof(storage));
    for (uint8_t byte = 'a'; byte <= 'e'; ++byte) {
        usb_log_ring_append(&ring, byte);
    }

    size_t size = usb_log_ring_read(&ring, 0, output, sizeof(output), &sequence, &flags);
    assert(size == 3);
    assert(sequence == 1);
    assert(flags & USB_LOG_FLAG_DROPPED);
    assert(memcmp(output, "bcd", 3) == 0);

    size = usb_log_ring_read(&ring, 4, output, sizeof(output), &sequence, &flags);
    assert(size == 1);
    assert(sequence == 4);
    assert(!(flags & USB_LOG_FLAG_DROPPED));
    assert(output[0] == 'e');
}

static void test_ring_handles_sequence_wrap(void)
{
    uint8_t storage[4];
    uint8_t output[2];
    uint32_t sequence;
    uint8_t flags;
    usb_log_ring_t ring;

    usb_log_ring_init(&ring, storage, sizeof(storage));
    ring.next_sequence = UINT32_MAX - 1;
    usb_log_ring_append(&ring, 'a');
    usb_log_ring_append(&ring, 'b');

    size_t size = usb_log_ring_read(&ring, UINT32_MAX - 1, output, sizeof(output), &sequence, &flags);
    assert(size == 2);
    assert(sequence == UINT32_MAX - 1);
    assert(!(flags & USB_LOG_FLAG_DROPPED));
    assert(memcmp(output, "ab", 2) == 0);
}

int main(void)
{
    test_packet_layout_and_truncation();
    test_ring_wrap_reports_stale_cursor();
    test_ring_handles_sequence_wrap();
    return 0;
}
