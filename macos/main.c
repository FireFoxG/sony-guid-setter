#include "guid_protocol.h"
#include <libusb.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SONY_VENDOR 0x054c
#define USB_TIMEOUT_MS 5000

struct usb_target {
    int configuration, interface_number, alternate;
    uint8_t endpoint_in, endpoint_out;
};

struct usb_session {
    libusb_device_handle *handle;
    struct usb_target target;
};

struct candidate {
    libusb_device *device;
    struct libusb_device_descriptor descriptor;
    struct usb_target target;
};

static volatile sig_atomic_t interrupted;

static void on_interrupt(int signal_number) {
    (void)signal_number;
    interrupted = 1;
}

static void usage(const char *program) {
    printf("RawShare GUID Setter 0.1.0\n\n"
           "Usage: %s [--device BUS:ADDRESS] [--check | --yes]\n"
           "       %s --list | --help | --version\n\n"
           "  --list       List Sony USB devices; does not open or claim them.\n"
           "  --check      Check interface access without sending the GUID command.\n"
           "  --device     Select one device when multiple cameras are connected.\n"
           "  --yes        Write without the interactive confirmation.\n\n"
           "Connect your Sony camera in Mass Storage USB mode.\n"
           "Run with sudo if macOS requires permission to release its USB driver.\n"
           "This experimental tool updates the registered computer destination.\n",
           program, program);
}

static int parse_device(const char *text, int *bus, int *address) {
    char *end;
    errno = 0;
    unsigned long first = strtoul(text, &end, 10);
    if (errno || end == text || *end != ':' || first > 255) return 0;
    const char *second_text = end + 1;
    unsigned long second = strtoul(second_text, &end, 10);
    if (errno || end == second_text || *end || second < 1 || second > 255) return 0;
    *bus = (int)first;
    *address = (int)second;
    return 1;
}

static int find_target(libusb_device *device, struct usb_target *target) {
    struct libusb_config_descriptor *configuration = NULL;
    int result = libusb_get_active_config_descriptor(device, &configuration);
    if (result == LIBUSB_ERROR_NOT_FOUND) result = libusb_get_config_descriptor(device, 0, &configuration);
    if (result != 0) return 0;
    int matches = 0;
    for (uint8_t i = 0; i < configuration->bNumInterfaces; ++i) {
        const struct libusb_interface *interface = &configuration->interface[i];
        for (int j = 0; j < interface->num_altsetting; ++j) {
            const struct libusb_interface_descriptor *alternate = &interface->altsetting[j];
            if (!guid_supports_interface(alternate->bInterfaceClass, alternate->bInterfaceSubClass,
                                         alternate->bInterfaceProtocol)) continue;
            int in_count = 0, out_count = 0;
            uint8_t endpoint_in = 0, endpoint_out = 0;
            for (uint8_t k = 0; k < alternate->bNumEndpoints; ++k) {
                const struct libusb_endpoint_descriptor *endpoint = &alternate->endpoint[k];
                if ((endpoint->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) != LIBUSB_TRANSFER_TYPE_BULK) continue;
                if (endpoint->bEndpointAddress & LIBUSB_ENDPOINT_IN) {
                    endpoint_in = endpoint->bEndpointAddress;
                    ++in_count;
                } else {
                    endpoint_out = endpoint->bEndpointAddress;
                    ++out_count;
                }
            }
            if (in_count != 1 || out_count != 1) continue;
            ++matches;
            *target = (struct usb_target){configuration->bConfigurationValue, alternate->bInterfaceNumber,
                                         alternate->bAlternateSetting, endpoint_in, endpoint_out};
        }
    }
    libusb_free_config_descriptor(configuration);
    return matches;
}

static int usb_write(void *context, const uint8_t *bytes, size_t length, size_t *transferred) {
    struct usb_session *session = context;
    if (interrupted) return LIBUSB_ERROR_INTERRUPTED;
    int actual = 0;
    int result = libusb_bulk_transfer(session->handle, session->target.endpoint_out,
                                     (unsigned char *)bytes, (int)length, &actual, USB_TIMEOUT_MS);
    *transferred = actual > 0 ? (size_t)actual : 0;
    return result;
}

static int usb_read(void *context, uint8_t *bytes, size_t length, size_t *transferred) {
    struct usb_session *session = context;
    if (interrupted) return LIBUSB_ERROR_INTERRUPTED;
    int actual = 0;
    int result = libusb_bulk_transfer(session->handle, session->target.endpoint_in,
                                     bytes, (int)length, &actual, USB_TIMEOUT_MS);
    *transferred = actual > 0 ? (size_t)actual : 0;
    return result;
}

static void usb_error(const char *stage, int error) {
    fprintf(stderr, "%s: %s.\n", stage, libusb_error_name(error));
    if (error == LIBUSB_ERROR_ACCESS || error == LIBUSB_ERROR_BUSY) {
        fprintf(stderr, "Rerun this executable with sudo if access is denied.\n");
    }
}

static int run_camera(const struct candidate *camera, int check_only, int yes) {
    struct usb_session session = {.target = camera->target};
    int claimed = 0, success = 0;
    int result = libusb_open(camera->device, &session.handle);
    if (result != 0) { usb_error("Could not open camera", result); return 1; }
    printf("Selected Sony USB camera %03u:%03u (%04x:%04x), interface %d.\n",
           libusb_get_bus_number(camera->device), libusb_get_device_address(camera->device),
           camera->descriptor.idVendor, camera->descriptor.idProduct, session.target.interface_number);

    if (!check_only && !yes) {
        if (!isatty(STDIN_FILENO)) {
            fprintf(stderr, "Interactive confirmation requires a terminal. Use --yes for a scripted write.\n");
            goto cleanup;
        }
        char answer[32];
        printf("This updates the camera's registered computer destination.\n"
               "Type yes to set the RawShare GUID: ");
        fflush(stdout);
        if (!fgets(answer, sizeof answer, stdin) || strcmp(answer, "yes\n") != 0 || interrupted) {
            fprintf(stderr, "Cancelled. No GUID command was sent.\n");
            goto cleanup;
        }
    }

    if (interrupted) goto cleanup;
    int configuration = 0;
    result = libusb_get_configuration(session.handle, &configuration);
    if (result != 0) { usb_error("Could not read USB configuration", result); goto cleanup; }
    if (configuration == 0) {
        result = libusb_set_configuration(session.handle, session.target.configuration);
        if (result != 0) { usb_error("Could not configure camera", result); goto cleanup; }
    } else if (configuration != session.target.configuration) {
        fprintf(stderr, "The camera's USB configuration changed. Reconnect it and try again.\n");
        goto cleanup;
    }

    result = libusb_set_auto_detach_kernel_driver(session.handle, 1);
    if (result != 0 && result != LIBUSB_ERROR_NOT_SUPPORTED) {
        usb_error("Could not enable native USB access", result);
        goto cleanup;
    }
    result = libusb_claim_interface(session.handle, session.target.interface_number);
    if (result != 0) { usb_error("Could not claim camera interface", result); goto cleanup; }
    claimed = 1;
    result = libusb_set_interface_alt_setting(session.handle, session.target.interface_number, session.target.alternate);
    if (result != 0) { usb_error("Could not select camera interface setting", result); goto cleanup; }
    if (interrupted) goto cleanup;
    if (check_only) {
        puts("USB access check passed. No GUID command was sent.");
        success = 1;
    } else {
        char error[256];
        const struct guid_transport transport = {&session, usb_write, usb_read};
        puts("Writing RawShare GUID and waiting for camera confirmation...");
        success = guid_execute(&transport, error, sizeof error);
        if (!success) fprintf(stderr, "%s\nGUID write was not confirmed. Reconnect the camera before retrying.\n", error);
    }

cleanup:
    if (claimed) {
        result = libusb_release_interface(session.handle, session.target.interface_number);
        if (result != 0) usb_error("Could not release USB interface", result);
    }
    libusb_close(session.handle);
    if (success && !check_only) {
        puts("Camera confirmed the complete GUID write.\n"
             "Disconnect USB, join the same Wi-Fi network as your phone, and start\n"
             "Send to Computer on the camera. Then open RawShare.");
    }
    return success ? 0 : 1;
}

int main(int argc, char **argv) {
    int list_only = 0, check_only = 0, yes = 0, bus = -1, address = -1;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) { usage(argv[0]); return 0; }
        else if (strcmp(argv[i], "--version") == 0) {
#if defined(__aarch64__)
            const char *architecture = "arm64";
#else
            const char *architecture = "x86_64";
#endif
            const struct libusb_version *version = libusb_get_version();
            printf("RawShare GUID Setter 0.1.0 (macOS %s; libusb %u.%u.%u)\n",
                   architecture, version->major, version->minor, version->micro);
            return 0;
        } else if (strcmp(argv[i], "--list") == 0) list_only = 1;
        else if (strcmp(argv[i], "--check") == 0) check_only = 1;
        else if (strcmp(argv[i], "--yes") == 0) yes = 1;
        else if (strcmp(argv[i], "--device") == 0 && i + 1 < argc) {
            if (!parse_device(argv[++i], &bus, &address)) { fprintf(stderr, "Use --device BUS:ADDRESS, for example 1:3.\n"); return 2; }
        } else { fprintf(stderr, "Unknown or incomplete option: %s. Use --help.\n", argv[i]); return 2; }
    }
    if ((check_only && yes) || (list_only && (check_only || yes || bus >= 0))) {
        fprintf(stderr, "Use --list, --check, or --yes separately.\n");
        return 2;
    }

    signal(SIGINT, on_interrupt);
    signal(SIGTERM, on_interrupt);
    libusb_context *context = NULL;
    int result = libusb_init(&context);
    if (result != 0) { usb_error("Could not initialize USB", result); return 1; }
    libusb_device **devices = NULL;
    ssize_t count = libusb_get_device_list(context, &devices);
    if (count < 0) { usb_error("Could not enumerate USB devices", (int)count); libusb_exit(context); return 1; }
    struct candidate selected = {0};
    int compatible = 0, sony_count = 0;
    for (ssize_t i = 0; i < count; ++i) {
        struct libusb_device_descriptor descriptor;
        if (libusb_get_device_descriptor(devices[i], &descriptor) != 0 || descriptor.idVendor != SONY_VENDOR) continue;
        ++sony_count;
        struct usb_target target = {0};
        int targets = find_target(devices[i], &target);
        int device_bus = libusb_get_bus_number(devices[i]), device_address = libusb_get_device_address(devices[i]);
        if (list_only) {
            printf("%03d:%03d  %04x:%04x  %s\n", device_bus, device_address, descriptor.idVendor, descriptor.idProduct,
                   targets == 1 ? "GUID USB interface found" : targets > 1 ? "multiple possible interfaces; unsupported" : "no supported interface; use Mass Storage mode");
        }
        if (bus >= 0 && (device_bus != bus || device_address != address)) continue;
        if (targets != 1) continue;
        ++compatible;
        selected = (struct candidate){devices[i], descriptor, target};
    }
    int exit_code = 0;
    if (list_only) {
        if (!sony_count) puts("No Sony USB devices found.");
    } else if (compatible != 1) {
        fprintf(stderr, compatible > 1
            ? "Multiple compatible Sony devices found. Use --list, then --device BUS:ADDRESS.\n"
            : "No matching Sony camera with one supported USB interface found.\nConnect it in Mass Storage mode, then use --list to check its address.\n");
        exit_code = 1;
    } else {
        exit_code = run_camera(&selected, check_only, yes);
    }
    libusb_free_device_list(devices, 1);
    libusb_exit(context);
    return exit_code;
}
