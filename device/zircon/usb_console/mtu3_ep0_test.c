#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "mtu3_ep0.h"

typedef struct {
    uint32_t regs[0x3000 / sizeof(uint32_t)];
    uint32_t ippc[0x100 / sizeof(uint32_t)];
    uint8_t setup[8];
    size_t setup_offset;
    uint8_t tx[USB_LOG_PACKET_SIZE];
    size_t tx_length;
    size_t write_count;
} fake_mtu3_t;

static uint32_t fake_read_reg(void *context, uint32_t offset)
{
    fake_mtu3_t *fake = context;
    return fake->regs[offset / sizeof(uint32_t)];
}

static uint32_t fake_read_ippc(void *context, uint32_t offset)
{
    fake_mtu3_t *fake = context;
    return fake->ippc[offset / sizeof(uint32_t)];
}

static void fake_write_reg(void *context, uint32_t offset, uint32_t value)
{
    fake_mtu3_t *fake = context;
    fake->regs[offset / sizeof(uint32_t)] = value;
    fake->write_count++;
}

static size_t fake_read_fifo(void *context, uint8_t *output, size_t length)
{
    fake_mtu3_t *fake = context;
    size_t available = sizeof(fake->setup) - fake->setup_offset;
    if (length > available) {
        length = available;
    }
    memcpy(output, fake->setup + fake->setup_offset, length);
    fake->setup_offset += length;
    return length;
}

static void fake_write_fifo(void *context, const uint8_t *input, size_t length)
{
    fake_mtu3_t *fake = context;
    assert(length <= sizeof(fake->tx));
    memcpy(fake->tx, input, length);
    fake->tx_length = length;
}

static void setup(fake_mtu3_t *fake, uint8_t type, uint8_t request,
                  uint16_t value, uint16_t index, uint16_t length)
{
    fake->setup[0] = type;
    fake->setup[1] = request;
    fake->setup[2] = (uint8_t)value;
    fake->setup[3] = (uint8_t)(value >> 8);
    fake->setup[4] = (uint8_t)index;
    fake->setup[5] = (uint8_t)(index >> 8);
    fake->setup[6] = (uint8_t)length;
    fake->setup[7] = (uint8_t)(length >> 8);
    fake->setup_offset = 0;
    fake->tx_length = 0;
    fake->regs[MTU3_EPISR / 4] = MTU3_EP0ISR;
    fake->regs[MTU3_EPIER / 4] = MTU3_EP0ISR;
    fake->regs[MTU3_EP0CSR / 4] = MTU3_EP0_SETUPPKTRDY;
    fake->regs[MTU3_RXCOUNT0 / 4] = sizeof(fake->setup);
    fake->ippc[MTU3_IPPC_IP_PW_STS1 / 4] =
        MTU3_SYS125_RST_B_STS | MTU3_REF_RST_B_STS | MTU3_SYSPLL_STABLE;
    fake->ippc[MTU3_IPPC_IP_PW_STS2 / 4] = MTU3_U2_MAC_SYS_RST_B_STS;
    fake->regs[MTU3_DEVICE_CONF / 4] = 3;
}

static void test_standard_enumeration_and_address(void)
{
    fake_mtu3_t fake = {0};
    mtu3_ep0_io_t io = {fake_read_reg, fake_read_ippc, fake_write_reg, fake_read_fifo, fake_write_fifo};
    mtu3_ep0_t ep0;
    usb_log_ring_t ring;
    uint8_t storage[64];
    usb_log_ring_init(&ring, storage, sizeof(storage));
    mtu3_ep0_init(&ep0, &ring, USB_LOG_STAGE_LOADER);

    setup(&fake, 0x80, USB_REQ_GET_DESCRIPTOR, 0x0100, 0, 64);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.tx_length == 18);
    assert(fake.tx[0] == 18 && fake.tx[1] == USB_DESC_DEVICE);
    assert(fake.tx[8] == 0xff && fake.tx[10] == 0x86 && fake.tx[11] == 0x68);
    assert((fake.regs[MTU3_EP0CSR / 4] & (MTU3_EP0_TXPKTRDY | MTU3_EP0_DATAEND)) ==
           MTU3_EP0_TXPKTRDY);

    /* The controller releases the IN FIFO and interrupts after the host reads it. */
    fake.regs[MTU3_EP0CSR / 4] = MTU3_EP0_DPHTX;
    fake.regs[MTU3_EPISR / 4] = MTU3_EP0ISR;
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.regs[MTU3_EP0CSR / 4] & MTU3_EP0_DATAEND);

    setup(&fake, 0x00, USB_REQ_SET_ADDRESS, 7, 0, 0);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(ep0.control.address == 7);
    assert((fake.regs[MTU3_DEVICE_CONF / 4] & MTU3_DEV_ADDR_MASK) == (7u << 24));
}

static void test_get_log_returns_versioned_bytes(void)
{
    fake_mtu3_t fake = {0};
    mtu3_ep0_io_t io = {fake_read_reg, fake_read_ippc, fake_write_reg, fake_read_fifo, fake_write_fifo};
    mtu3_ep0_t ep0;
    usb_log_ring_t ring;
    uint8_t storage[64];
    usb_log_ring_init(&ring, storage, sizeof(storage));
    for (unsigned i = 0; i < 60; ++i) {
        usb_log_ring_append(&ring, (uint8_t)('a' + i % 26));
    }
    mtu3_ep0_init(&ep0, &ring, USB_LOG_STAGE_XNU);

    setup(&fake, 0xc0, USB_LOG_GET_LOG_REQUEST, 0, 0, USB_LOG_PACKET_SIZE);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.tx_length == USB_LOG_PACKET_SIZE);
    assert(fake.tx[4] == USB_LOG_MAX_PAYLOAD && fake.tx[6] == USB_LOG_STAGE_XNU);
    assert(fake.tx[7] == USB_LOG_PROTOCOL_VERSION);
    assert(fake.tx[USB_LOG_HEADER_SIZE] == 'a');
}
static void test_configuration_interface_and_winusb_descriptor(void)
{
    fake_mtu3_t fake = {0};
    mtu3_ep0_io_t io = {fake_read_reg, fake_read_ippc, fake_write_reg, fake_read_fifo, fake_write_fifo};
    mtu3_ep0_t ep0;
    usb_log_ring_t ring;
    uint8_t storage[8];
    usb_log_ring_init(&ring, storage, sizeof(storage));
    mtu3_ep0_init(&ep0, &ring, USB_LOG_STAGE_LOADER);

    setup(&fake, 0x80, USB_REQ_GET_DESCRIPTOR, 0x0200, 0, 64);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.tx_length == 18);
    assert(fake.tx[5] == 1 && fake.tx[9] == 9 && fake.tx[10] == 0x04);
    assert(fake.tx[11] == 0 && fake.tx[13] == 0);

    setup(&fake, 0x00, USB_REQ_SET_CONFIGURATION, 1, 0, 0);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    setup(&fake, 0x80, USB_REQ_GET_CONFIGURATION, 0, 0, 1);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.tx_length == 1 && fake.tx[0] == 1);
    setup(&fake, 0x80, USB_REQ_GET_CONFIGURATION, 0, 0, 1);
    fake.regs[MTU3_DEVICE_CONF / 4] = 0;
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.tx_length == 1 && fake.tx[0] == 0);

    setup(&fake, 0xc0, USB_LOG_MS_OS_20_VENDOR_REQUEST, 0,
          USB_LOG_MS_OS_20_DESCRIPTOR_INDEX, 64);
    assert(mtu3_ep0_service(&ep0, &io, &fake) == 1);
    assert(fake.tx_length == 30);
    assert(memcmp(fake.tx + 14, "WINUSB", 6) == 0);
}

static void test_unready_clocks_leave_ep0_untouched(void)
{
    fake_mtu3_t fake = {0};
    mtu3_ep0_io_t io = {fake_read_reg, fake_read_ippc, fake_write_reg, fake_read_fifo, fake_write_fifo};
    mtu3_ep0_t ep0;
    usb_log_ring_t ring;
    uint8_t storage[8];
    usb_log_ring_init(&ring, storage, sizeof(storage));
    mtu3_ep0_init(&ep0, &ring, USB_LOG_STAGE_LOADER);
    setup(&fake, 0x80, USB_REQ_GET_DESCRIPTOR, 0x0100, 0, USB_LOG_PACKET_SIZE);
    fake.ippc[MTU3_IPPC_IP_PW_STS1 / 4] = 0;
    fake.ippc[MTU3_IPPC_IP_PW_STS2 / 4] = 0;

    assert(mtu3_ep0_service(&ep0, &io, &fake) == 0);
    assert(fake.tx_length == 0);
    assert(fake.setup_offset == 0);
}

static void test_connect_requires_ready_peripheral(void)
{
    fake_mtu3_t fake = {0};
    mtu3_ep0_io_t io = {fake_read_reg, fake_read_ippc, fake_write_reg, fake_read_fifo, fake_write_fifo};
    const uint32_t ready1 = MTU3_SYS125_RST_B_STS | MTU3_REF_RST_B_STS | MTU3_SYSPLL_STABLE;

    assert(!mtu3_ep0_can_connect(&io, &fake));
    assert(!mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 0);

    fake.ippc[MTU3_IPPC_IP_PW_STS1 / 4] = ready1;
    fake.ippc[MTU3_IPPC_IP_PW_STS2 / 4] = MTU3_U2_MAC_SYS_RST_B_STS;
    fake.ippc[MTU3_IPPC_IP_PW_CTRL2 / 4] = MTU3_IP_DEV_PDN;
    assert(!mtu3_ep0_can_connect(&io, &fake));
    assert(!mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 0);

    fake.ippc[MTU3_IPPC_IP_PW_CTRL2 / 4] = 0;
    fake.ippc[MTU3_IPPC_U2_CTRL_0P / 4] = MTU3_U2_PORT_PDN;
    assert(!mtu3_ep0_can_connect(&io, &fake));
    assert(!mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 0);

    fake.ippc[MTU3_IPPC_U2_CTRL_0P / 4] = MTU3_U2_PORT_DIS;
    assert(!mtu3_ep0_can_connect(&io, &fake));
    assert(!mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 0);

    fake.ippc[MTU3_IPPC_U2_CTRL_0P / 4] = MTU3_U2_PORT_HOST_SEL;
    assert(!mtu3_ep0_can_connect(&io, &fake));
    assert(!mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 0);

    fake.ippc[MTU3_IPPC_U2_CTRL_0P / 4] = 0;
    fake.regs[MTU3_POWER_MANAGEMENT / 4] = 1u << 5;
    assert(mtu3_ep0_can_connect(&io, &fake));
    assert(fake.write_count == 0);
    assert(mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 1);
    assert(fake.regs[MTU3_POWER_MANAGEMENT / 4] ==
           ((1u << 5) | MTU3_SOFT_CONN | MTU3_SUSPENDM_ENABLE));
    assert(mtu3_ep0_connect(&io, &fake));
    assert(fake.write_count == 1);
}


int main(void)
{
    test_standard_enumeration_and_address();
    test_get_log_returns_versioned_bytes();
    test_unready_clocks_leave_ep0_untouched();
    test_configuration_interface_and_winusb_descriptor();
    test_connect_requires_ready_peripheral();
    return 0;
}
