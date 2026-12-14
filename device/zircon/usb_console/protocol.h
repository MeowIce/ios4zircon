#ifndef ZIRCON_USB_CONSOLE_PROTOCOL_H
#define ZIRCON_USB_CONSOLE_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define USB_LOG_PACKET_SIZE 64u
#define USB_LOG_HEADER_SIZE 8u
#define USB_LOG_MAX_PAYLOAD (USB_LOG_PACKET_SIZE - USB_LOG_HEADER_SIZE)
#define USB_LOG_PROTOCOL_VERSION 1u
#define USB_LOG_FLAG_DROPPED 1u
#define USB_LOG_STAGE_LOADER 1u
#define USB_LOG_STAGE_XNU 2u

#define USB_LOG_GET_LOG_REQUEST 0x42u
#define USB_LOG_MS_OS_20_VENDOR_REQUEST 0x20u
#define USB_LOG_MS_OS_20_DESCRIPTOR_INDEX 7u

typedef struct {
    uint8_t *storage;
    size_t capacity;
    size_t head;
    size_t length;
    uint32_t next_sequence;
} usb_log_ring_t;

/*
 * Callers serialize append and read; log output must never wait for USB.
 * shortcut: lock contention drops bytes; use per-CPU rings if measured.
 */
static inline void usb_log_ring_init(usb_log_ring_t *ring, uint8_t *storage, size_t capacity)
{
    ring->storage = storage;
    ring->capacity = capacity;
    ring->head = 0;
    ring->length = 0;
    ring->next_sequence = 0;
}

static inline void usb_log_ring_append(usb_log_ring_t *ring, uint8_t byte)
{
    if (ring == NULL || ring->storage == NULL || ring->capacity == 0) {
        return;
    }

    size_t at;
    if (ring->length < ring->capacity) {
        at = (ring->head + ring->length) % ring->capacity;
        ++ring->length;
    } else {
        at = ring->head;
        ring->head = (ring->head + 1) % ring->capacity;
    }
    ring->storage[at] = byte;
    ++ring->next_sequence;
}

static inline size_t usb_log_ring_read(const usb_log_ring_t *ring, uint32_t requested,
                                       uint8_t *output, size_t max_length,
                                       uint32_t *sequence, uint8_t *flags)
{
    if (sequence == NULL || flags == NULL) {
        return 0;
    }
    *flags = 0;
    if (ring == NULL || ring->storage == NULL || ring->capacity == 0) {
        *sequence = 0;
        return 0;
    }

    const uint32_t count = (uint32_t)ring->length;
    const uint32_t oldest = ring->next_sequence - count;
    uint32_t offset = requested - oldest;
    if (offset >= 0x80000000u) {
        offset = 0;
        *flags |= USB_LOG_FLAG_DROPPED;
    } else if (offset > count) {
        *sequence = ring->next_sequence;
        return 0;
    }

    *sequence = oldest + offset;
    if (offset == count || max_length == 0 || output == NULL) {
        return 0;
    }

    size_t available = ring->length - offset;
    size_t length = available < max_length ? available : max_length;
    size_t at = (ring->head + offset) % ring->capacity;
    for (size_t i = 0; i < length; ++i) {
        output[i] = ring->storage[(at + i) % ring->capacity];
    }
    return length;
}

static inline size_t usb_log_packet_build(uint8_t *output, size_t capacity,
                                          uint32_t sequence, uint8_t flags, uint8_t stage,
                                          const uint8_t *data, size_t data_length)
{
    if (output == NULL || capacity < USB_LOG_HEADER_SIZE || (data_length != 0 && data == NULL)) {
        return 0;
    }

    size_t length = capacity - USB_LOG_HEADER_SIZE;
    if (length > USB_LOG_MAX_PAYLOAD) {
        length = USB_LOG_MAX_PAYLOAD;
    }
    if (length > data_length) {
        length = data_length;
    }

    output[0] = (uint8_t)sequence;
    output[1] = (uint8_t)(sequence >> 8);
    output[2] = (uint8_t)(sequence >> 16);
    output[3] = (uint8_t)(sequence >> 24);
    output[4] = (uint8_t)length;
    output[5] = flags;
    output[6] = stage;
    output[7] = USB_LOG_PROTOCOL_VERSION;
    for (size_t i = 0; i < length; ++i) {
        output[USB_LOG_HEADER_SIZE + i] = data[i];
    }
    return USB_LOG_HEADER_SIZE + length;
}

#endif
