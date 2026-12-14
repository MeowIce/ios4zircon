#ifndef ZIRCON_USB_CONSOLE_MTU3_EP0_H
#define ZIRCON_USB_CONSOLE_MTU3_EP0_H

#include <stddef.h>
#include <stdint.h>
#include "control.h"

/* MT6886 DT: android_kernel_xiaomi_zircon b012af2, arch/arm64/boot/dts/mediatek/mt6886.dts. */
#define MTU3_MAC_PHYS_BASE 0x11201000ULL
#define MTU3_IPPC_PHYS_BASE 0x11203e00ULL
#define MTU3_GIC_SPI (32u + 160u) /* XNU takes absolute INTID, not the DT SPI index. */


enum {
    MTU3_IPPC_IP_PW_STS1 = 0x0010,
    MTU3_IPPC_IP_PW_STS2 = 0x0014,
    MTU3_SYS125_RST_B_STS = 1u << 10,
    MTU3_REF_RST_B_STS = 1u << 8,
    MTU3_SYSPLL_STABLE = 1u << 0,
    MTU3_U2_MAC_SYS_RST_B_STS = 1u << 0,
    /* Register map checked against Linux drivers/usb/mtu3/mtu3_hw_regs.h. */
    MTU3_IPPC_IP_PW_CTRL2 = 0x0008,
    MTU3_IP_DEV_PDN = 1u << 0,
    MTU3_IPPC_U2_CTRL_0P = 0x0050,
    MTU3_U2_PORT_PDN = 1u << 1,
    MTU3_U2_PORT_DIS = 1u << 0,
    MTU3_U2_PORT_HOST_SEL = (1u << 9) | (1u << 2),
    MTU3_POWER_MANAGEMENT = 0x2404,
    MTU3_SOFT_CONN = 1u << 6,
    MTU3_SUSPENDM_ENABLE = 1u << 0,
};

enum {
    MTU3_LV1IESR = 0x0008,
    MTU3_EPISR = 0x0080,
    MTU3_EPIER = 0x0084,
    MTU3_EPIESR = 0x0088,
    MTU3_EP0CSR = 0x0100,
    MTU3_RXCOUNT0 = 0x0108,
    MTU3_FIFO0 = 0x0300,
    MTU3_DEVICE_CONF = 0x0800,
    MTU3_BMU_INTR = 1u << 0, /* EP0; EP_CTRL_INTR is the link-change source. */
};

enum {
    MTU3_EP0ISR = 1u << 0,
    MTU3_SETUPENDISR = 1u << 16,
    MTU3_EP0_RXPKTRDY = 1u << 16,
    MTU3_EP0_SETUPPKTRDY = 1u << 17,
    MTU3_EP0_TXPKTRDY = 1u << 18,
    MTU3_EP0_DATAEND = 1u << 19,
    MTU3_EP0_DPHTX = 1u << 20,
    MTU3_EP0_SENTSTALL = 1u << 22,
    MTU3_EP0_SENDSTALL = 1u << 25,
    MTU3_DEV_ADDR_MASK = 0x7fu << 24,
};

#define MTU3_EP0_W1C_MASK (~(MTU3_EP0_RXPKTRDY | MTU3_EP0_SETUPPKTRDY | MTU3_EP0_SENTSTALL))

typedef struct {
    uint32_t (*read_reg)(void *context, uint32_t offset);
    uint32_t (*read_ippc)(void *context, uint32_t offset);
    void (*write_reg)(void *context, uint32_t offset, uint32_t value);
    size_t (*read_fifo)(void *context, uint8_t *output, size_t length);
    void (*write_fifo)(void *context, const uint8_t *input, size_t length);
} mtu3_ep0_io_t;

typedef struct {
    usb_console_state_t control;
    usb_log_ring_t *ring;
    uint8_t stage;
    uint8_t tx_pending;
} mtu3_ep0_t;

void mtu3_ep0_init(mtu3_ep0_t *ep0, usb_log_ring_t *ring, uint8_t stage);
int mtu3_ep0_ready(const mtu3_ep0_io_t *io, void *context);
int mtu3_ep0_can_connect(const mtu3_ep0_io_t *io, void *context);
int mtu3_ep0_connect(const mtu3_ep0_io_t *io, void *context);
int mtu3_ep0_service(mtu3_ep0_t *ep0, const mtu3_ep0_io_t *io, void *context);

#endif
