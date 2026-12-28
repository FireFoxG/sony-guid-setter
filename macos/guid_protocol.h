#ifndef RAWSHARE_GUID_PROTOCOL_H
#define RAWSHARE_GUID_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define GUID_COMMAND_SIZE 31
#define GUID_PAYLOAD_SIZE 8192
#define GUID_STATUS_SIZE 13

struct guid_transport {
    void *context;
    int (*write)(void *, const uint8_t *, size_t, size_t *);
    int (*read)(void *, uint8_t *, size_t, size_t *);
};

void guid_create_command(uint8_t command[GUID_COMMAND_SIZE]);
void guid_create_payload(uint8_t payload[GUID_PAYLOAD_SIZE]);
int guid_supports_interface(uint8_t usb_class, uint8_t subclass, uint8_t protocol);
int guid_validate_status(const uint8_t *status, size_t length, char *error, size_t error_size);
int guid_execute(const struct guid_transport *transport, char *error, size_t error_size);

#endif
