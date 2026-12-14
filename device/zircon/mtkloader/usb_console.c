#include <stdint.h>

#include "mtkdbg.h"
#include "../usb_console/mtu3_ep0.h"

#define USB_LOG_RING_CAPACITY 4096u

static uint8_t log_storage[USB_LOG_RING_CAPACITY];
static usb_log_ring_t log_ring = {
    .storage = log_storage,
    .capacity = sizeof(log_storage),
};
static mtu3_ep0_t ep0 = {
    .control = { .ring = &log_ring, .stage = USB_LOG_STAGE_LOADER },
    .ring = &log_ring,
    .stage = USB_LOG_STAGE_LOADER,
};
static volatile uint32_t log_lock;

static int log_try_lock(void)
{
    uint32_t expected = 0;
    return __atomic_compare_exchange_n(&log_lock, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

static void log_unlock(void)
{
    __atomic_store_n(&log_lock, 0, __ATOMIC_RELEASE);
}

static uint32_t mtu3_read_reg(void *context, uint32_t offset)
{
    (void)context;
    return rd32(MTU3_MAC_PHYS_BASE + offset);
}

static uint32_t mtu3_read_ippc(void *context, uint32_t offset)
{
    (void)context;
    return rd32(MTU3_IPPC_PHYS_BASE + offset);
}

static void mtu3_write_reg(void *context, uint32_t offset, uint32_t value)
{
    (void)context;
    wr32(MTU3_MAC_PHYS_BASE + offset, value);
}

static size_t mtu3_read_fifo(void *context, uint8_t *output, size_t length)
{
    size_t at = 0;
    (void)context;
    while (at < length) {
        uint32_t word = rd32(MTU3_MAC_PHYS_BASE + MTU3_FIFO0);
        for (unsigned byte = 0; byte < 4 && at < length; ++byte, ++at) {
            output[at] = (uint8_t)(word >> (byte * 8));
        }
    }
    return length;
}

static void mtu3_write_fifo(void *context, const uint8_t *input, size_t length)
{
    size_t at = 0;
    volatile uintptr_t fifo = (uintptr_t)(MTU3_MAC_PHYS_BASE + MTU3_FIFO0);
    (void)context;
    while (length - at >= sizeof(uint32_t)) {
        uint32_t word = (uint32_t)input[at] | ((uint32_t)input[at + 1] << 8) |
                        ((uint32_t)input[at + 2] << 16) | ((uint32_t)input[at + 3] << 24);
        *(volatile uint32_t *)fifo = word;
        at += sizeof(uint32_t);
    }
    if (length - at >= sizeof(uint16_t)) {
        *(volatile uint16_t *)fifo = (uint16_t)(input[at] | ((uint16_t)input[at + 1] << 8));
        at += sizeof(uint16_t);
    }
    if (at < length) {
        *(volatile uint8_t *)fifo = input[at];
    }
}

static const mtu3_ep0_io_t mtu3_io = {
    .read_reg = mtu3_read_reg,
    .read_ippc = mtu3_read_ippc,
    .write_reg = mtu3_write_reg,
    .read_fifo = mtu3_read_fifo,
    .write_fifo = mtu3_write_fifo,
};

void usb_console_log_putc(char c)
{
    if (!log_try_lock()) {
        return;
    }
    usb_log_ring_append(&log_ring, (uint8_t)c);
    log_unlock();
}

void usb_console_poll(void)
{
    if (!log_try_lock()) {
        return;
    }
    if (mtu3_ep0_connect(&mtu3_io, NULL)) {
        (void)mtu3_ep0_service(&ep0, &mtu3_io, NULL);
    }
    log_unlock();
}
