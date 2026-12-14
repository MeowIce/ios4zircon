#ifndef ZIRCON_USB_CONSOLE_CONTROL_H
#define ZIRCON_USB_CONSOLE_CONTROL_H

#include "protocol.h"

#define USB_LOG_DEVICE_VENDOR_ID 0xffffu
#define USB_LOG_DEVICE_PRODUCT_ID 0x6886u
#define USB_LOG_CONTROL_STALL (-1)

#define USB_REQ_GET_STATUS 0x00u
#define USB_REQ_GET_INTERFACE 0x0au
#define USB_REQ_SET_INTERFACE 0x0bu
#define USB_REQ_SET_ADDRESS 0x05u
#define USB_REQ_GET_DESCRIPTOR 0x06u
#define USB_REQ_GET_CONFIGURATION 0x08u
#define USB_REQ_SET_CONFIGURATION 0x09u

#define USB_DESC_DEVICE 0x01u
#define USB_DESC_CONFIGURATION 0x02u
#define USB_DESC_STRING 0x03u
#define USB_DESC_BOS 0x0fu

static const uint8_t usb_log_device_descriptor[] = {
    18, USB_DESC_DEVICE, 0x10, 0x02, 0x00, 0x00, 0x00, 64,
    (uint8_t)USB_LOG_DEVICE_VENDOR_ID, (uint8_t)(USB_LOG_DEVICE_VENDOR_ID >> 8),
    (uint8_t)USB_LOG_DEVICE_PRODUCT_ID, (uint8_t)(USB_LOG_DEVICE_PRODUCT_ID >> 8),
    0x00, 0x01, 1, 2, 3, 1
};

static const uint8_t usb_log_configuration_descriptor[] = {
    9, USB_DESC_CONFIGURATION, 18, 0, 1, 1, 0, 0x80, 50,
    9, 0x04, 0, 0, 0, 0xff, 0, 0, 4
};

static const uint8_t usb_log_bos_descriptor[] = {
    5, USB_DESC_BOS, 33, 0, 1,
    28, 0x10, 0x05, 0x00,
    0xd8, 0xdd, 0x60, 0xdf, 0x45, 0x89, 0x4c, 0x4c,
    0x9c, 0xd2, 0x65, 0x9d, 0x9e, 0x64, 0x8a, 0x9f,
    0x00, 0x00, 0x03, 0x06, 46, 0,
    USB_LOG_MS_OS_20_VENDOR_REQUEST, 0
};

static const uint8_t usb_log_ms_os_20_descriptor[] = {
    10, 0, 0, 0, 0x00, 0x00, 0x03, 0x06, 46, 0,
    8, 0, 1, 0, 1, 0, 36, 0,
    8, 0, 2, 0, 0, 0, 28, 0,
    20, 0, 3, 0, 'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0
};

static const uint8_t usb_log_string_0[] = {4, USB_DESC_STRING, 0x09, 0x04};
static const uint8_t usb_log_string_1[] = {
    14, USB_DESC_STRING, 'H', 0, 'a', 0, 'k', 0, 'i', 0, 'O', 0, 'S', 0
};
static const uint8_t usb_log_string_2[] = {
    30, USB_DESC_STRING, 'Z', 0, 'i', 0, 'r', 0, 'c', 0, 'o', 0, 'n', 0,
    ' ', 0, 'C', 0, 'o', 0, 'n', 0, 's', 0, 'o', 0, 'l', 0, 'e', 0
};
static const uint8_t usb_log_string_3[] = {
    10, USB_DESC_STRING, '0', 0, '0', 0, '0', 0, '1', 0
};
static const uint8_t usb_log_string_4[] = {
    20, USB_DESC_STRING, 'B', 0, 'o', 0, 'o', 0, 't', 0, ' ', 0,
    'l', 0, 'o', 0, 'g', 0, 's', 0
};

typedef struct {
    usb_log_ring_t *ring;
    uint8_t stage;
    uint8_t address;
    uint8_t configuration;
} usb_console_state_t;

static inline uint16_t usb_console_le16(const uint8_t *bytes)
{
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static inline void usb_console_state_init(usb_console_state_t *state,
                                          usb_log_ring_t *ring, uint8_t stage)
{
    state->ring = ring;
    state->stage = stage;
    state->address = 0;
    state->configuration = 0;
}

static inline int usb_console_copy_descriptor(uint8_t *output, size_t capacity,
                                               uint16_t requested,
                                               const uint8_t *descriptor, size_t length)
{
    if (output == NULL) {
        return USB_LOG_CONTROL_STALL;
    }
    size_t count = length < requested ? length : requested;
    if (count > capacity) {
        count = capacity;
    }
    for (size_t i = 0; i < count; ++i) {
        output[i] = descriptor[i];
    }
    return (int)count;
}

static inline int usb_console_get_descriptor(uint16_t value, uint16_t index,
                                              uint16_t requested, uint8_t *output,
                                              size_t capacity)
{
    const uint8_t type = (uint8_t)(value >> 8);
    const uint8_t descriptor_index = (uint8_t)value;
    const uint8_t *descriptor = NULL;
    size_t length = 0;

    if (type == USB_DESC_DEVICE && descriptor_index == 0 && index == 0) {
        descriptor = usb_log_device_descriptor;
        length = sizeof(usb_log_device_descriptor);
    } else if (type == USB_DESC_CONFIGURATION && descriptor_index == 0 && index == 0) {
        descriptor = usb_log_configuration_descriptor;
        length = sizeof(usb_log_configuration_descriptor);
    } else if (type == USB_DESC_BOS && descriptor_index == 0 && index == 0) {
        descriptor = usb_log_bos_descriptor;
        length = sizeof(usb_log_bos_descriptor);
    } else if (type == USB_DESC_STRING) {
        if (descriptor_index == 0 && (index == 0 || index == 0x0409)) {
            descriptor = usb_log_string_0;
            length = sizeof(usb_log_string_0);
        } else if (index == 0x0409) {
            switch (descriptor_index) {
            case 1: descriptor = usb_log_string_1; length = sizeof(usb_log_string_1); break;
            case 2: descriptor = usb_log_string_2; length = sizeof(usb_log_string_2); break;
            case 3: descriptor = usb_log_string_3; length = sizeof(usb_log_string_3); break;
            case 4: descriptor = usb_log_string_4; length = sizeof(usb_log_string_4); break;
            default: break;
            }
        }
    }

    if (descriptor == NULL) {
        return USB_LOG_CONTROL_STALL;
    }
    return usb_console_copy_descriptor(output, capacity, requested, descriptor, length);
}

static inline int usb_console_control_request(usb_console_state_t *state,
                                               const uint8_t setup[8],
                                               uint8_t *output, size_t capacity)
{
    if (state == NULL || setup == NULL) {
        return USB_LOG_CONTROL_STALL;
    }

    const uint8_t type = setup[0];
    const uint8_t request = setup[1];
    const uint16_t value = usb_console_le16(setup + 2);
    const uint16_t index = usb_console_le16(setup + 4);
    const uint16_t length = usb_console_le16(setup + 6);

    if (type == 0x80 && request == USB_REQ_GET_DESCRIPTOR) {
        return usb_console_get_descriptor(value, index, length, output, capacity);
    }
    if (type == 0xc0 && request == USB_LOG_MS_OS_20_VENDOR_REQUEST &&
        value == 0 && index == USB_LOG_MS_OS_20_DESCRIPTOR_INDEX) {
        return usb_console_copy_descriptor(output, capacity, length,
                                           usb_log_ms_os_20_descriptor,
                                           sizeof(usb_log_ms_os_20_descriptor));
    }
    if (type == 0xc0 && request == USB_LOG_GET_LOG_REQUEST) {
        if (state->ring == NULL || length < USB_LOG_HEADER_SIZE ||
            output == NULL || capacity < USB_LOG_HEADER_SIZE ||
            (state->stage != USB_LOG_STAGE_LOADER && state->stage != USB_LOG_STAGE_XNU)) {
            return USB_LOG_CONTROL_STALL;
        }
        size_t response_capacity = capacity < length ? capacity : length;
        uint8_t payload[USB_LOG_MAX_PAYLOAD];
        uint32_t sequence;
        uint8_t flags;
        uint32_t cursor = ((uint32_t)index << 16) | value;
        size_t payload_capacity = response_capacity - USB_LOG_HEADER_SIZE;
        size_t payload_length = usb_log_ring_read(state->ring, cursor, payload,
                                                  payload_capacity, &sequence, &flags);
        size_t response_length = usb_log_packet_build(output, response_capacity, sequence,
                                                      flags, state->stage, payload,
                                                      payload_length);
        return response_length == 0 ? USB_LOG_CONTROL_STALL : (int)response_length;
    }

    if (type == 0x00 && request == USB_REQ_SET_ADDRESS && index == 0 &&
        length == 0 && value <= 127) {
        state->address = (uint8_t)value;
        return 0;
    }
    if (type == 0x00 && request == USB_REQ_SET_CONFIGURATION && index == 0 &&
        length == 0 && value <= 1) {
        state->configuration = (uint8_t)value;
        return 0;
    }
    if (type == 0x80 && request == USB_REQ_GET_CONFIGURATION && value == 0 &&
        index == 0 && length >= 1 && output != NULL && capacity >= 1) {
        output[0] = state->configuration;
        return 1;
    }
    if ((type == 0x80 || type == 0x81 || type == 0x82) && request == USB_REQ_GET_STATUS &&
        value == 0 && index == 0 && length >= 2 && output != NULL && capacity >= 2) {
        output[0] = 0;
        output[1] = 0;
        return 2;
    }
    if (type == 0x01 && request == USB_REQ_SET_INTERFACE && value == 0 &&
        index == 0 && length == 0) {
        return 0;
    }
    if (type == 0x81 && request == USB_REQ_GET_INTERFACE && value == 0 &&
        index == 0 && length >= 1 && output != NULL && capacity >= 1) {
        output[0] = 0;
        return 1;
    }
    return USB_LOG_CONTROL_STALL;
}

#endif
