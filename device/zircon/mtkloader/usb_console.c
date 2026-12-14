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
static int usb_active;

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

/* MT6886 vendor MTU3/XSPHY register sequence. Leave VUSB and analog tuning to LK. */
static void usb_console_prepare(void)
{
    const uint64_t ippc = MTU3_IPPC_PHYS_BASE, phy = 0x11e40300;
    const uint64_t request = ippc + 0x40, ack = ippc + 0x44;
    const uint32_t resources = 0x1f;
    if (mtu3_ep0_can_connect(&mtu3_io, NULL)) {
        usb_active = 1;
        return;
    }
    /* Do not touch the PHY if LK left a USB parent or peripheral clock gated. */
    if ((rd32(0x10000080) & (1u << 31)) || (rd32(0x10000090) & (1u << 7)) ||
        (rd32(0x11036014) & ((1u << 2) | (1u << 3) | (1u << 5)))) {
        return;
    }

    const uint32_t spm = rd32(request);
    wr32(request, spm | resources);
    for (unsigned i = 0; i < 200 && (rd32(ack) & resources) != resources; ++i) {
        dbg_delay_us(100);
    }
    if ((rd32(ack) & resources) != resources) {
        wr32(request, spm);
        return;
    }

    const uint32_t acr0 = rd32(phy), acr6 = rd32(phy + 0x18), acr4 = rd32(phy + 0x20);
    const uint32_t dtm0 = rd32(phy + 0x68), dtm1 = rd32(phy + 0x6c);
    const uint32_t force_suspend = 1u << 18, suspend = 1u << 3;
    const uint32_t forced_signals = (1u << 26) | (1u << 23) | (7u << 19) |
        force_suspend | (1u << 17) | (15u << 10) | (15u << 4) | suspend | (1u << 2);
    wr32(phy + 0x18, acr6 & ~(1u << 23)); /* BC1.1 off */
    wr32(phy, acr0 | (1u << 5));
    wr32(phy + 0x68, (dtm0 | force_suspend) & ~suspend);
    wr32(phy + 0x68, dtm0 | force_suspend | suspend);
    dbg_delay_us(30);
    wr32(phy + 0x68, dtm0 & ~forced_signals);
    wr32(phy + 0x20, acr4 & ~(3u << 8));
    wr32(phy + 0x18, (acr6 & ~(1u << 23)) | (1u << 20));
    wr32(phy + 0x6c, (dtm1 & ~((1u << 16) | (1u << 4))) |
         (1u << 9) | (1u << 5) | (1u << 2) | (1u << 1)); /* Device role, session valid. */
    dbg_delay_us(800);

    const uint32_t global = rd32(ippc), dev_reset = rd32(ippc + 0x98);
    const uint32_t dev = rd32(ippc + MTU3_IPPC_IP_PW_CTRL2);
    const uint32_t port = rd32(ippc + MTU3_IPPC_U2_CTRL_0P);
    /* LK can leave the whole IP in reset. A device-only reset cannot release it. */
    wr32(ippc, global | 1u);
    dbg_delay_us(1);
    wr32(ippc, global & ~1u);
    wr32(request, rd32(request) | resources);
    wr32(ippc + 0x98, dev_reset | 1u);
    dbg_delay_us(1);
    wr32(ippc + 0x98, dev_reset & ~1u);
    wr32(ippc + MTU3_IPPC_IP_PW_CTRL2, dev & ~MTU3_IP_DEV_PDN);
    wr32(ippc + MTU3_IPPC_U2_CTRL_0P,
         port & ~(MTU3_U2_PORT_PDN | MTU3_U2_PORT_DIS | MTU3_U2_PORT_HOST_SEL));
    for (unsigned i = 0; i < 200; ++i) {
        if (mtu3_ep0_connect(&mtu3_io, NULL)) {
            usb_active = 1;
            return;
        }
        dbg_delay_us(100);
    }

    wr32(ippc + MTU3_IPPC_U2_CTRL_0P, port);
    wr32(ippc + MTU3_IPPC_IP_PW_CTRL2, dev);
    wr32(ippc + 0x98, dev_reset);
    wr32(ippc, global);
    wr32(phy + 0x6c, dtm1);
    wr32(phy + 0x68, dtm0);
    wr32(phy + 0x20, acr4);
    wr32(phy + 0x18, acr6);
    wr32(phy, acr0);
    wr32(request, spm);
}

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
    if (!usb_active || !log_try_lock()) {
        return;
    }
    if (mtu3_ep0_connect(&mtu3_io, NULL)) {
        (void)mtu3_ep0_service(&ep0, &mtu3_io, NULL);
    }
    log_unlock();
}

void usb_console_handoff(void)
{
    usb_console_prepare();
    if (!usb_active) {
        return;
    }
    /* Give the host time to enumerate before the loader stops polling EP0. */
    for (unsigned i = 0; i < 100000; ++i) {
        usb_console_poll();
        if (i == 6000 && !(mtu3_read_reg(NULL, MTU3_DEVICE_CONF) & 7u)) {
            break;
        }
        dbg_delay_us(50);
    }
}
