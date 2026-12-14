#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "control.h"

static void setup(uint8_t bytes[8], uint8_t type, uint8_t request,
                  uint16_t value, uint16_t index, uint16_t length)
{
    bytes[0] = type;
    bytes[1] = request;
    bytes[2] = (uint8_t)value;
    bytes[3] = (uint8_t)(value >> 8);
    bytes[4] = (uint8_t)index;
    bytes[5] = (uint8_t)(index >> 8);
    bytes[6] = (uint8_t)length;
    bytes[7] = (uint8_t)(length >> 8);
}

static void test_windows_descriptors(void)
{
    usb_console_state_t state;
    uint8_t output[USB_LOG_PACKET_SIZE];
    uint8_t request[8];
    usb_console_state_init(&state, NULL, USB_LOG_STAGE_XNU);

    setup(request, 0x80, 0x06, 0x0100, 0, sizeof(output));
    int length = usb_console_control_request(&state, request, output, sizeof(output));
    assert(length == 18);
    assert(output[8] == 0xff && output[9] == 0xff);
    assert(output[10] == 0x86 && output[11] == 0x68);

    setup(request, 0x80, 0x06, 0x0f00, 0, sizeof(output));
    length = usb_console_control_request(&state, request, output, sizeof(output));
    assert(length == 33);
    assert(memcmp(output + 9, "\xdf\x60\xdd\xd8\x89\x45\xc7\x4c\x9c\xd2\x65\x9d\x9e\x64\x8a\x9f", 16) == 0);
    assert(output[29] == 30 && output[30] == 0);

    setup(request, 0xc0, 0x20, 0, 7, sizeof(output));
    length = usb_console_control_request(&state, request, output, sizeof(output));
    assert(length == 30);
    assert(output[8] == 30 && output[9] == 0);
    assert(memcmp(output + 14, "WINUSB", 6) == 0);
}

static void test_standard_configuration_requests(void)
{
    usb_console_state_t state;
    uint8_t output[USB_LOG_PACKET_SIZE];
    uint8_t request[8];
    usb_console_state_init(&state, NULL, USB_LOG_STAGE_LOADER);

    setup(request, 0x00, 0x05, 7, 0, 0);
    assert(usb_console_control_request(&state, request, output, sizeof(output)) == 0);
    assert(state.address == 7);

    setup(request, 0x00, 0x09, 1, 0, 0);
    assert(usb_console_control_request(&state, request, output, sizeof(output)) == 0);

    setup(request, 0x80, 0x08, 0, 0, 1);
    assert(usb_console_control_request(&state, request, output, sizeof(output)) == 1);
    assert(output[0] == 1);
    setup(request, 0x82, USB_REQ_GET_STATUS, 0, 0, 2);
    assert(usb_console_control_request(&state, request, output, sizeof(output)) == 2);
    assert(output[0] == 0 && output[1] == 0);
}

static void test_get_log_returns_versioned_ring_bytes(void)
{
    usb_console_state_t state;
    usb_log_ring_t ring;
    uint8_t storage[8];
    uint8_t output[USB_LOG_PACKET_SIZE];
    uint8_t request[8];
    usb_log_ring_init(&ring, storage, sizeof(storage));
    usb_log_ring_append(&ring, 'o');
    usb_log_ring_append(&ring, 'k');
    usb_console_state_init(&state, &ring, USB_LOG_STAGE_XNU);

    setup(request, 0xc0, USB_LOG_GET_LOG_REQUEST, 0, 0, sizeof(output));
    int length = usb_console_control_request(&state, request, output, sizeof(output));
    assert(length == USB_LOG_HEADER_SIZE + 2);
    assert(output[4] == 2 && output[6] == USB_LOG_STAGE_XNU);
    assert(output[7] == USB_LOG_PROTOCOL_VERSION);
    assert(memcmp(output + USB_LOG_HEADER_SIZE, "ok", 2) == 0);
}

int main(void)
{
    test_windows_descriptors();
    test_standard_configuration_requests();
    test_get_log_returns_versioned_ring_bytes();
    return 0;
}
