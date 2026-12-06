#include <jni.h>
#include <string>

#include "libusb_utils.h"
#include <jni.h>
#include <assert.h>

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

int sendVolumeTransfers(libusb_device_handle *devh, unsigned char *data) {
    int r1 = libusb_control_transfer(devh, 0b00100001, 0x1, 0x0201, 0x0200, data, 2, 500);
    if (r1 < 0) {
        return r1;
    }
    int r2 = libusb_control_transfer(devh, 0b00100001, 0x1, 0x0202, 0x0200, data, 2, 500);
    return r2 < 0 ? r2 : 0;
}

int setVolume(int fileDescriptor, unsigned char *data) {
    ScopedUsbSession session;
    int r = session.open(fileDescriptor);
    if (r < 0) {
        return r;
    }

    // Try ep0 control transfer without detaching snd-usb-audio so ALSA PCM stays intact.
    r = sendVolumeTransfers(session.devh, data);
    if (r >= 0) {
        log("Direct UAC2 volume transfer succeeded without detaching kernel driver\n");
        return 0;
    }
    log("Direct UAC2 volume transfer failed (%d), falling back to interface 0 claim\n", r);

    libusb_set_auto_detach_kernel_driver(session.devh, 1);

    r = libusb_claim_interface(session.devh, 0);
    if (r < 0) {
        return r;
    }

    int transferResult = sendVolumeTransfers(session.devh, data);
    libusb_release_interface(session.devh, 0);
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
