#include <stdbool.h>
#include <arm/machine_routines.h>
#include <kern/startup.h>
#include <mach/kern_return.h>
#include <os/atomic_private.h>

#include "../usb_console/mtu3_ep0.h"
extern kern_return_t gic_v3_spi_attach(uint32_t intid, bool edge,
                                      void (*handler)(void *context, uint32_t intid),
                                      void *context);
extern void gic_v3_spi_mask(uint32_t intid);


#define USB_LOG_RING_CAPACITY 4096u

static uint8_t log_storage[USB_LOG_RING_CAPACITY];
static usb_log_ring_t log_ring = {
    .storage = log_storage,
    .capacity = sizeof(log_storage),
};
static mtu3_ep0_t ep0 = {
    .control = { .ring = &log_ring, .stage = USB_LOG_STAGE_XNU },
    .ring = &log_ring,
    .stage = USB_LOG_STAGE_XNU,
};
static uint32_t log_lock;
static vm_offset_t mtu3_mac;
static vm_offset_t mtu3_ippc;

static int ring_lock_try(void)
{
    return os_atomic_cmpxchg(&log_lock, 0, 1, acquire);
}

static void ring_unlock(void)
{
    os_atomic_store(&log_lock, 0, release);
}

static uint32_t mtu3_read_reg(void *context, uint32_t offset)
{
    (void)context;
    return *(volatile uint32_t *)(mtu3_mac + offset);
}

static uint32_t mtu3_read_ippc(void *context, uint32_t offset)
{
    (void)context;
    return *(volatile uint32_t *)(mtu3_ippc + offset);
}

static void mtu3_write_reg(void *context, uint32_t offset, uint32_t value)
{
    (void)context;
    *(volatile uint32_t *)(mtu3_mac + offset) = value;
}

static size_t mtu3_read_fifo(void *context, uint8_t *output, size_t length)
{
    size_t at = 0;
    (void)context;
    while (length - at >= sizeof(uint32_t)) {
        uint32_t word = *(volatile uint32_t *)(mtu3_mac + MTU3_FIFO0);
        output[at++] = (uint8_t)word;
        output[at++] = (uint8_t)(word >> 8);
        output[at++] = (uint8_t)(word >> 16);
        output[at++] = (uint8_t)(word >> 24);
    }
    if (at < length) {
        uint32_t word = *(volatile uint32_t *)(mtu3_mac + MTU3_FIFO0);
        for (unsigned byte = 0; at < length; ++byte, ++at) {
            output[at] = (uint8_t)(word >> (byte * 8));
        }
    }
    return at;
}

static void mtu3_write_fifo(void *context, const uint8_t *input, size_t length)
{
    size_t at = 0;
    (void)context;
    while (length - at >= sizeof(uint32_t)) {
        uint32_t word = (uint32_t)input[at] | ((uint32_t)input[at + 1] << 8) |
                        ((uint32_t)input[at + 2] << 16) | ((uint32_t)input[at + 3] << 24);
        *(volatile uint32_t *)(mtu3_mac + MTU3_FIFO0) = word;
        at += sizeof(uint32_t);
    }
    if (length - at >= sizeof(uint16_t)) {
        *(volatile uint16_t *)(mtu3_mac + MTU3_FIFO0) =
            (uint16_t)(input[at] | ((uint16_t)input[at + 1] << 8));
        at += sizeof(uint16_t);
    }
    if (at < length) {
        *(volatile uint8_t *)(mtu3_mac + MTU3_FIFO0) = input[at];
    }
}

static const mtu3_ep0_io_t mtu3_io = {
    .read_reg = mtu3_read_reg,
    .read_ippc = mtu3_read_ippc,
    .write_reg = mtu3_write_reg,
    .read_fifo = mtu3_read_fifo,
    .write_fifo = mtu3_write_fifo,
};

void mtk_usb_console_log_putc(char c)
{
    if (!ring_lock_try()) {
        return;
    }
    usb_log_ring_append(&log_ring, (uint8_t)c);
    ring_unlock();
}

static void mtk_usb_console_irq(void *context, uint32_t intid)
{
    (void)context;
    if (!mtu3_ep0_can_connect(&mtu3_io, NULL)) {
        gic_v3_spi_mask(intid);
        return;
    }
    while (!ring_lock_try()) {
    }
    (void)mtu3_ep0_service(&ep0, &mtu3_io, NULL);
    ring_unlock();
}

__startup_func
static void mtk_usb_console_init(void)
{
    mtu3_ep0_init(&ep0, &log_ring, USB_LOG_STAGE_XNU);
    mtu3_mac = ml_io_map(MTU3_MAC_PHYS_BASE, 0x3000);
    mtu3_ippc = ml_io_map(MTU3_IPPC_PHYS_BASE, 0x100);
    if (mtu3_mac == 0 || mtu3_ippc == 0 || !mtu3_ep0_can_connect(&mtu3_io, NULL)) {
        return;
    }

    if (gic_v3_spi_attach(MTU3_GIC_SPI, false, mtk_usb_console_irq, NULL) != KERN_SUCCESS) {
        return;
    }
    mtu3_write_reg(NULL, MTU3_EPIESR, MTU3_EP0ISR | MTU3_SETUPENDISR);
    mtu3_write_reg(NULL, MTU3_LV1IESR, MTU3_EP_CTRL_INTR);
    if (!mtu3_ep0_connect(&mtu3_io, NULL)) {
        gic_v3_spi_mask(MTU3_GIC_SPI);
    }
}
STARTUP(EARLY_BOOT, STARTUP_RANK_LAST, mtk_usb_console_init);
