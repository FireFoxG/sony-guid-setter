#include "guid_protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAILED at line %d: %s\n", __LINE__, #condition); exit(1); \
} } while (0)

static const uint8_t good_status[13] = {'U', 'S', 'B', 'S', 1, 0, 0, 0, 0, 0, 0, 0, 0};

struct mock_usb {
    int calls, fail_call, result;
    size_t read_length;
    uint8_t status[13];
};

static struct mock_usb mock(void) {
    struct mock_usb usb = {.read_length = 13};
    memcpy(usb.status, good_status, 13);
    return usb;
}

static int mock_write(void *context, const uint8_t *bytes, size_t length, size_t *actual) {
    struct mock_usb *usb = context;
    ++usb->calls;
    REQUIRE(usb->calls == 1 || usb->calls == 2);
    REQUIRE(length == (usb->calls == 1 ? GUID_COMMAND_SIZE : GUID_PAYLOAD_SIZE));
    REQUIRE(bytes[0] == (usb->calls == 1 ? 'U' : 0x25));
    *actual = usb->fail_call == usb->calls ? length - 1 : length;
    return usb->fail_call == usb->calls ? usb->result : 0;
}

static int mock_read(void *context, uint8_t *bytes, size_t length, size_t *actual) {
    struct mock_usb *usb = context;
    ++usb->calls;
    REQUIRE(usb->calls == 3 && length == 13);
    memcpy(bytes, usb->status, 13);
    *actual = usb->read_length;
    return usb->fail_call == usb->calls ? usb->result : 0;
}

static int execute(struct mock_usb *usb) {
    char error[256] = {0};
    const struct guid_transport transport = {usb, mock_write, mock_read};
    int success = guid_execute(&transport, error, sizeof error);
    REQUIRE(success || strlen(error) > 0);
    return success;
}

static void test_layout(void) {
    uint8_t command[31], payload[8192], expected_command[31] = {0};
    memset(command, 0xab, sizeof command);
    memset(payload, 0xab, sizeof payload);
    guid_create_command(command);
    guid_create_payload(payload);
    memcpy(expected_command, "USBC", 4);
    expected_command[4] = 1;
    expected_command[9] = 0x20;
    expected_command[14] = 9;
    expected_command[15] = 0x7a;
    expected_command[16] = 4;
    REQUIRE(memcmp(command, expected_command, 31) == 0);
    const uint8_t name[] = {'R',0,'a',0,'w',0,'S',0,'h',0,'a',0,'r',0,'e',0};
    const uint8_t guid[] = {0xff,0xff,0x52,0x54,0,0xb6,0xfd,0xa9,0xff,0xff,0x52,0x3c,0x28,7,0xa9,0x3a};
    REQUIRE(memcmp(payload, (uint8_t[]){0x25,1,0,0,8}, 5) == 0);
    REQUIRE(memcmp(payload + 17, name, 16) == 0);
    REQUIRE(memcmp(payload + 181, guid, 16) == 0);
    REQUIRE(payload[177] == 0x10);
    for (size_t i = 5; i < 17; ++i) REQUIRE(payload[i] == 0);
    for (size_t i = 33; i < 177; ++i) REQUIRE(payload[i] == 0);
    for (size_t i = 178; i < 181; ++i) REQUIRE(payload[i] == 0);
    for (size_t i = 197; i < 8192; ++i) REQUIRE(payload[i] == 0);
}

static void test_interfaces(void) {
    REQUIRE(guid_supports_interface(0xff, 0, 0));
    REQUIRE(guid_supports_interface(0x08, 0x06, 0x50));
    REQUIRE(guid_supports_interface(0x08, 0x01, 0x50));
    REQUIRE(!guid_supports_interface(0x06, 0x01, 0x01)); /* PTP */
    REQUIRE(!guid_supports_interface(0x08, 0x06, 0x62)); /* UAS */
    REQUIRE(!guid_supports_interface(0x03, 0, 0));       /* HID */
}

static void test_transfers(void) {
    struct mock_usb usb = mock();
    REQUIRE(execute(&usb));
    REQUIRE(usb.calls == 3);
    for (int fail_call = 1; fail_call <= 2; ++fail_call) {
        for (int result = 0; result >= -7; --result) {
            usb = mock();
            usb.fail_call = fail_call;
            usb.result = result;
            REQUIRE(!execute(&usb));
            REQUIRE(usb.calls == fail_call); /* Never continue after a partial or failed write. */
        }
    }
    usb = mock();
    usb.fail_call = 3;
    usb.result = -7;
    REQUIRE(!execute(&usb));
    for (size_t length = 0; length < 13; ++length) {
        usb = mock();
        usb.read_length = length;
        REQUIRE(!execute(&usb));
    }
}

static void test_status(void) {
    struct mock_usb usb;
    for (int index = 0; index < 12; ++index) {
        usb = mock();
        usb.status[index] ^= 0x80; /* Corrupt signature, echoed tag, or any residue byte. */
        REQUIRE(!execute(&usb));
    }
    for (int result = 1; result <= 255; ++result) {
        usb = mock();
        usb.status[12] = (uint8_t)result;
        REQUIRE(!execute(&usb));
    }
}

static void write_fixture(const char *directory, const char *name, const uint8_t *bytes, size_t length) {
    char path[4096];
    REQUIRE(snprintf(path, sizeof path, "%s/%s", directory, name) < (int)sizeof path);
    FILE *file = fopen(path, "wb");
    REQUIRE(file != NULL);
    REQUIRE(fwrite(bytes, 1, length, file) == length);
    REQUIRE(fclose(file) == 0);
}

int main(int argc, char **argv) {
    test_layout();
    test_interfaces();
    test_transfers();
    test_status();
    if (argc == 2) {
        uint8_t command[31], payload[8192];
        guid_create_command(command);
        guid_create_payload(payload);
        write_fixture(argv[1], "command.bin", command, sizeof command);
        write_fixture(argv[1], "payload.bin", payload, sizeof payload);
    }
    puts("Protocol tests passed: wire layout, interface types, transfer failures, and status validation.");
    return 0;
}
