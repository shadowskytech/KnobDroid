#include <cstdint>
#include <jni.h>
#include <string>
#include <vector>

#include "libusb_utils.h"

namespace {
struct ScopedUsbSession {
    libusb_context *ctx = nullptr;
    libusb_device_handle *devh = nullptr;

    ~ScopedUsbSession() {
        if (devh != nullptr) {
            libusb_close(devh);
        }
        if (ctx != nullptr) {
            libusb_exit(ctx);
        }
    }

    int open(int fileDescriptor) {
        libusb_init_option option{};
        option.option = LIBUSB_OPTION_NO_DEVICE_DISCOVERY;
        int r = libusb_init_context(&ctx, &option, 1);
        if (r < 0) {
            return r;
        }
        r = libusb_wrap_sys_device(ctx, static_cast<intptr_t>(fileDescriptor), &devh);
        if (r < 0 || devh == nullptr) {
            return r < 0 ? r : LIBUSB_ERROR_OTHER;
        }
        return LIBUSB_SUCCESS;
    }
};
}  // namespace

std::string connect_device(int fileDescriptor) {
    ScopedUsbSession session;
    if (session.open(fileDescriptor) < 0) {
        return "";
    }

    auto device = libusb_get_device(session.devh);
    if (device == nullptr) {
        return "";
    }
    print_device(device, session.devh);

    return get_device_name(device, session.devh);
}

std::vector<uint8_t> getAudioInterfaces(libusb_device *dev, uint8_t &controlIface) {
    std::vector<uint8_t> control, streaming;
    controlIface = 0;
    if (dev == nullptr) {
        return {0};
    }

    libusb_config_descriptor *config = nullptr;
    if (libusb_get_active_config_descriptor(dev, &config) != 0 &&
        libusb_get_config_descriptor(dev, 0, &config) != 0) {
        return {0};
    }

    for (int i = 0; i < config->bNumInterfaces; ++i) {
        const libusb_interface &intf = config->interface[i];
        if (intf.num_altsetting < 1) {
            continue;
        }
        const libusb_interface_descriptor &alt = intf.altsetting[0];
        if (alt.bInterfaceClass != LIBUSB_CLASS_AUDIO) {
            continue;
        }
        if (alt.bInterfaceSubClass == 1) {
            if (control.empty()) {
                controlIface = alt.bInterfaceNumber;
            }
            control.push_back(alt.bInterfaceNumber);
        } else {
            streaming.push_back(alt.bInterfaceNumber);
        }
    }
    libusb_free_config_descriptor(config);

    if (control.empty() && streaming.empty()) {
        return {0};
    }
    control.insert(control.end(), streaming.begin(), streaming.end());
    return control;
}

int sendVolumeTransfers(libusb_device_handle *devh, uint8_t requestType, uint8_t controlIface, unsigned char *data) {
    uint16_t wIndex = static_cast<uint16_t>(0x0200 | controlIface);
    int r1 = libusb_control_transfer(devh, requestType, 0x01, 0x0201, wIndex, data, 2, 500);
    if (r1 < 0) {
        return r1;
    }
    int r2 = libusb_control_transfer(devh, requestType, 0x01, 0x0202, wIndex, data, 2, 500);
    return r2 < 0 ? r2 : 0;
}

bool tryDirectDeviceRecipient(libusb_device_handle *devh, uint8_t controlIface, unsigned char *data) {
    uint16_t wIndex = static_cast<uint16_t>(0x0200 | controlIface);
    unsigned char cur[2]{};
    int before = libusb_control_transfer(devh, 0xA0, 0x01, 0x0201, wIndex, cur, 2, 500);
    if (before < 2) {
        log("Direct device-recipient GET_CUR failed (%d)\n", before);
        return false;
    }

    int wr = sendVolumeTransfers(devh, 0x20, controlIface, data);
    if (wr < 0) {
        log("Direct device-recipient SET_CUR failed (%d)\n", wr);
        return false;
    }

    int after = libusb_control_transfer(devh, 0xA0, 0x01, 0x0201, wIndex, cur, 2, 500);
    if (after < 2) {
        log("Direct device-recipient verify GET_CUR failed (%d)\n", after);
        return false;
    }

    int16_t targetVal = static_cast<int16_t>(data[0] | (data[1] << 8));
    int16_t readVal = static_cast<int16_t>(cur[0] | (cur[1] << 8));
    if (targetVal >= 0 && readVal < 0) {
        log("Direct device-recipient did not raise gain (read=%d)\n", readVal);
        return false;
    }

    log("Direct device-recipient UAC volume succeeded (read=%d)\n", readVal);
    return true;
}

int setVolume(int fileDescriptor, unsigned char *data) {
    ScopedUsbSession session;
    int r = session.open(fileDescriptor);
    if (r < 0) {
        return r;
    }

    uint8_t controlIface = 0;
    std::vector<uint8_t> audioIfaces = getAudioInterfaces(libusb_get_device(session.devh), controlIface);

    // Stage 1: try device-recipient (0x20/0xA0) without detaching snd-usb-audio.
    if (tryDirectDeviceRecipient(session.devh, controlIface, data)) {
        return 0;
    }

    // Stage 2: detach all audio interfaces, apply via interface-recipient (0x21), then reattach control interface.
    for (uint8_t iface : audioIfaces) {
        int dr = libusb_detach_kernel_driver(session.devh, iface);
        log("detach interface %u: %d\n", iface, dr);
    }

    r = libusb_claim_interface(session.devh, controlIface);
    int transferResult = r;
    if (r >= 0) {
        transferResult = sendVolumeTransfers(session.devh, 0x21, controlIface, data);
        libusb_release_interface(session.devh, controlIface);
    }

    int ar = libusb_attach_kernel_driver(session.devh, controlIface);
    log("reattach interface %u: %d\n", controlIface, ar);
    if (ar != 0 && ar != LIBUSB_ERROR_NOT_FOUND) {
        libusb_reset_device(session.devh);
        log("fallback libusb_reset_device after attach failed (%d)\n", ar);
    }
    return transferResult;
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_halim_knobdroid_usb_NativeUsbLib_initializeNativeDevice(
        JNIEnv *env,
        jobject /* this */,
        jint fileDescriptor) {

    std::string deviceName = connect_device(fileDescriptor);

    return env->NewStringUTF(deviceName.c_str());
}


extern "C" JNIEXPORT jint JNICALL
Java_dev_halim_knobdroid_usb_NativeUsbLib_setDeviceVolume(
        JNIEnv *env,
        jobject /* this */,
        jint fileDescriptor,
        jbyteArray volume) {

    if (volume == nullptr || env->GetArrayLength(volume) < 2) {
        return LIBUSB_ERROR_INVALID_PARAM;
    }

    unsigned char data[2]{};
    env->GetByteArrayRegion(volume, 0, 2, reinterpret_cast<jbyte*>(data));
    return setVolume(fileDescriptor, data);
}
