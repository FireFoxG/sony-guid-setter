#include "guid_protocol.h"
#include <stdio.h>
#include <string.h>

static uint32_t read_le32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

void guid_create_command(uint8_t command[GUID_COMMAND_SIZE]) {
    memset(command, 0, GUID_COMMAND_SIZE);
    memcpy(command, "USBC", 4);
    command[4] = 1;    /* Little-endian command tag. */
    command[9] = 0x20; /* Little-endian payload length: 8192. */
    command[13] = 0;   /* LUN 0, rather than maximum supported LUN. */
    command[14] = 9;
    command[15] = 0x7a;
    command[16] = 0x04;
}

void guid_create_payload(uint8_t payload[GUID_PAYLOAD_SIZE]) {
    static const char name[] = "RawShare";
    static const uint8_t magic[] = {0x25, 0x01, 0, 0, 0x08};
    static const uint8_t guid[] = {
        0xff, 0xff, 0x52, 0x54, 0, 0xb6, 0xfd, 0xa9,
        0xff, 0xff, 0x52, 0x3c, 0x28, 0x07, 0xa9, 0x3a
    };
    memset(payload, 0, GUID_PAYLOAD_SIZE);
    memcpy(payload, magic, sizeof magic);
    for (size_t i = 0; i < sizeof name - 1; ++i) payload[17 + 2 * i] = (uint8_t)name[i];
    payload[177] = 0x10;
    memcpy(payload + 181, guid, sizeof guid);
}

int guid_supports_interface(uint8_t usb_class, uint8_t subclass, uint8_t protocol) {
    /* USB Mass Storage Bulk-Only Transport (SCSI/RBC), or Sony vendor interface.
       An ordinary Still Image / PTP interface does not accept this protocol. */
    return usb_class == 0xff ||
           (usb_class == 0x08 && (subclass == 0x06 || subclass == 0x01) && protocol == 0x50);
}

int guid_validate_status(const uint8_t *status, size_t length, char *error, size_t error_size) {
    const char *reason = NULL;
    if (length != GUID_STATUS_SIZE) reason = "Camera returned an incomplete command status.";
    else if (read_le32(status) != 0x53425355) reason = "Invalid camera status signature.";
    else if (read_le32(status + 4) != 1) reason = "Camera status belongs to another command.";
    else if (status[12] == 1) reason = "Camera rejected the GUID command.";
    else if (status[12] == 2) reason = "Camera reported a USB phase error.";
    else if (status[12] != 0) reason = "Camera returned an invalid command status.";
    else if (read_le32(status + 8) != 0) reason = "Camera did not process the complete GUID payload.";
    if (!reason) return 1;
    snprintf(error, error_size, "%s", reason);
    return 0;
}

int guid_execute(const struct guid_transport *transport, char *error, size_t error_size) {
    uint8_t command[GUID_COMMAND_SIZE], payload[GUID_PAYLOAD_SIZE], status[GUID_STATUS_SIZE];
    const uint8_t *writes[] = {command, payload};
    const size_t lengths[] = {sizeof command, sizeof payload};
    guid_create_command(command);
    guid_create_payload(payload);
    for (size_t i = 0; i < 2; ++i) {
        size_t transferred = 0;
        int result = transport->write(transport->context, writes[i], lengths[i], &transferred);
        if (result != 0 || transferred != lengths[i]) {
            snprintf(error, error_size, "USB %s write failed (error %d; %zu/%zu bytes).",
                     i == 0 ? "command" : "payload", result, transferred, lengths[i]);
            return 0;
        }
    }
    size_t transferred = 0;
    int result = transport->read(transport->context, status, sizeof status, &transferred);
    if (result != 0) {
        snprintf(error, error_size, "Reading camera status failed (USB error %d).", result);
        return 0;
    }
    return guid_validate_status(status, transferred, error, error_size);
}
