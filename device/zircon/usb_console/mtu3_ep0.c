#include "mtu3_ep0.h"

#define USB_LOG_BUFFER_SIZE USB_LOG_PACKET_SIZE

static int mtu3_clock_ready(const mtu3_ep0_io_t *io, void *context)
{
    const uint32_t sys = io->read_ippc(context, MTU3_IPPC_IP_PW_STS1);
    const uint32_t mac = io->read_ippc(context, MTU3_IPPC_IP_PW_STS2);
    const uint32_t required = MTU3_SYS125_RST_B_STS | MTU3_REF_RST_B_STS | MTU3_SYSPLL_STABLE;

    return (sys & required) == required && (mac & MTU3_U2_MAC_SYS_RST_B_STS) != 0;
}

int mtu3_ep0_ready(const mtu3_ep0_io_t *io, void *context)
{
    return io != NULL && io->read_ippc != NULL && mtu3_clock_ready(io, context);
}

/* Attach bits checked against Linux drivers/usb/mtu3/mtu3_core.c; no PHY setup here. */
int mtu3_ep0_can_connect(const mtu3_ep0_io_t *io, void *context)
{
    const uint32_t inactive_port = MTU3_U2_PORT_PDN | MTU3_U2_PORT_DIS | MTU3_U2_PORT_HOST_SEL;
    uint32_t ip_power, port;

    if (io == NULL || io->read_ippc == NULL || !mtu3_ep0_ready(io, context)) {
        return 0;
    }

    ip_power = io->read_ippc(context, MTU3_IPPC_IP_PW_CTRL2);
    port = io->read_ippc(context, MTU3_IPPC_U2_CTRL_0P);
    return (ip_power & MTU3_IP_DEV_PDN) == 0 && (port & inactive_port) == 0;
}

int mtu3_ep0_connect(const mtu3_ep0_io_t *io, void *context)
{
    const uint32_t connect = MTU3_SOFT_CONN | MTU3_SUSPENDM_ENABLE;
    uint32_t power;

    if (io == NULL || io->read_reg == NULL || io->write_reg == NULL ||
        !mtu3_ep0_can_connect(io, context)) {
        return 0;
    }

    power = io->read_reg(context, MTU3_POWER_MANAGEMENT);
    if ((power & connect) != connect) {
        io->write_reg(context, MTU3_POWER_MANAGEMENT, power | connect);
    }
    return 1;
}

static void mtu3_ep0_stall(const mtu3_ep0_io_t *io, void *context, uint32_t csr, int no_data)
{
    uint32_t value = (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_SENDSTALL;

    if (no_data) {
        value |= MTU3_EP0_SETUPPKTRDY;
    }
    io->write_reg(context, MTU3_EP0CSR, value);
}

void mtu3_ep0_init(mtu3_ep0_t *ep0, usb_log_ring_t *ring, uint8_t stage)
{
    ep0->ring = ring;
    ep0->stage = stage;
    ep0->tx_pending = 0;
    usb_console_state_init(&ep0->control, ring, stage);
}

int mtu3_ep0_service(mtu3_ep0_t *ep0, const mtu3_ep0_io_t *io, void *context)
{
    uint8_t setup[8];
    uint8_t response[USB_LOG_BUFFER_SIZE];
    uint32_t status, csr, device_conf;
    size_t count;

    if (ep0 == NULL || io == NULL || io->read_reg == NULL || io->read_ippc == NULL ||
        io->write_reg == NULL || io->read_fifo == NULL || io->write_fifo == NULL ||
        !mtu3_ep0_ready(io, context)) {
        return 0;
    }

    status = io->read_reg(context, MTU3_EPISR) & (MTU3_EP0ISR | MTU3_SETUPENDISR);
    csr = io->read_reg(context, MTU3_EP0CSR);
    if (status != 0) {
        io->write_reg(context, MTU3_EPISR, status);
    } else if ((csr & (MTU3_EP0_SETUPPKTRDY | MTU3_EP0_RXPKTRDY | MTU3_EP0_SENTSTALL)) == 0) {
        return 0;
    }
    if (csr & MTU3_EP0_SENTSTALL) {
        io->write_reg(context, MTU3_EP0CSR, (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_SENTSTALL);
        csr = io->read_reg(context, MTU3_EP0CSR);
    }

    device_conf = io->read_reg(context, MTU3_DEVICE_CONF);
    if ((device_conf & 7u) == 0) {
        ep0->tx_pending = 0;
        usb_console_state_init(&ep0->control, ep0->ring, ep0->stage);
    }

    if (csr & MTU3_EP0_SETUPPKTRDY) {
        ep0->tx_pending = 0;
        if (io->read_reg(context, MTU3_RXCOUNT0) != sizeof(setup) ||
            io->read_fifo(context, setup, sizeof(setup)) != sizeof(setup)) {
            mtu3_ep0_stall(io, context, csr, 0);
            return 1;
        }

        int length = usb_console_control_request(&ep0->control, setup, response, sizeof(response));
        if (length < 0 || length > (int)sizeof(response)) {
            mtu3_ep0_stall(io, context, csr, usb_console_le16(setup + 6) == 0);
            return 1;
        }

        if (setup[0] == 0x00 && setup[1] == USB_REQ_SET_ADDRESS) {
            device_conf = (device_conf & ~MTU3_DEV_ADDR_MASK) |
                          ((uint32_t)ep0->control.address << 24);
            io->write_reg(context, MTU3_DEVICE_CONF, device_conf);
        }

        if (usb_console_le16(setup + 6) == 0) {
            io->write_reg(context, MTU3_EP0CSR,
                          (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_SETUPPKTRDY | MTU3_EP0_DATAEND);
            return 1;
        }
        if ((setup[0] & 0x80u) == 0 || length == 0) {
            mtu3_ep0_stall(io, context, csr, 0);
            return 1;
        }

        io->write_reg(context, MTU3_EP0CSR,
                      (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_SETUPPKTRDY | MTU3_EP0_DPHTX);
        io->write_fifo(context, response, (size_t)length);
        csr = io->read_reg(context, MTU3_EP0CSR);
        io->write_reg(context, MTU3_EP0CSR,
                      (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_TXPKTRDY);
        ep0->tx_pending = 1;
        return 1;
    }

    if (status & MTU3_SETUPENDISR) {
        ep0->tx_pending = 0;
    } else if (ep0->tx_pending && (status & MTU3_EP0ISR) && !(csr & MTU3_EP0_TXPKTRDY)) {
        ep0->tx_pending = 0;
        io->write_reg(context, MTU3_EP0CSR, (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_DATAEND);
        return 1;
    }

    count = io->read_reg(context, MTU3_RXCOUNT0);
    if ((csr & MTU3_EP0_RXPKTRDY) && count == 0) {
        io->write_reg(context, MTU3_EP0CSR,
                      (csr & MTU3_EP0_W1C_MASK) | MTU3_EP0_RXPKTRDY | MTU3_EP0_DATAEND);
        return 1;
    }
    return 0;
}
