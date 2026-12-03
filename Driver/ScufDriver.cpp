#include <os/log.h>

#include <DriverKit/IOLib.h>
#include <DriverKit/IOBufferMemoryDescriptor.h>
#include <DriverKit/OSCollections.h>
#include <HIDDriverKit/IOHIDDeviceKeys.h>
#include <USBDriverKit/AppleUSBDescriptorParsing.h>
#include <USBDriverKit/USBDriverKitDefs.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>

#include "ScufDriver.h"
#include "GamepadReport.h"

#define Log(fmt, ...) os_log(OS_LOG_DEFAULT, "ScufDriver: " fmt, ##__VA_ARGS__)

constexpr uint32_t kReadBufferSize = 64;

struct ScufDriver_IVars {
    IOUSBHostInterface *interface;
    IOUSBHostPipe *inPipe;
    IOBufferMemoryDescriptor *readBuffer;
    IOBufferMemoryDescriptor *reportBuffer;
    OSAction *readAction;
    bool stopping;
};

bool ScufDriver::init()
{
    if (!super::init()) {
        return false;
    }
    ivars = IONewZero(ScufDriver_IVars, 1);
    return ivars != nullptr;
}

void ScufDriver::free()
{
    if (ivars) {
        OSSafeReleaseNULL(ivars->readAction);
        OSSafeReleaseNULL(ivars->reportBuffer);
        OSSafeReleaseNULL(ivars->readBuffer);
        OSSafeReleaseNULL(ivars->inPipe);
        OSSafeReleaseNULL(ivars->interface);
    }
    IOSafeDeleteNULL(ivars, ScufDriver_IVars, 1);
    super::free();
}

// Called from IOUserHIDDevice::Start before the HID device is registered
bool ScufDriver::handleStart(IOService *provider)
{
    if (!super::handleStart(provider)) {
        return false;
    }

    ivars->interface = OSDynamicCast(IOUSBHostInterface, provider);
    if (!ivars->interface) {
        Log("provider is not an IOUSBHostInterface");
        return false;
    }
    ivars->interface->retain();

    kern_return_t ret = ivars->interface->Open(this, 0, nullptr);
    if (ret != kIOReturnSuccess) {
        Log("interface Open failed: 0x%x", ret);
        return false;
    }

    // Find the interrupt IN endpoint
    const IOUSBConfigurationDescriptor *config = ivars->interface->CopyConfigurationDescriptor();
    if (!config) {
        Log("CopyConfigurationDescriptor failed");
        return false;
    }
    const IOUSBInterfaceDescriptor *ifaceDesc = ivars->interface->GetInterfaceDescriptor(config);
    uint8_t inAddress = 0;
    const IOUSBEndpointDescriptor *endpoint = nullptr;
    while (ifaceDesc &&
           (endpoint = IOUSBGetNextEndpointDescriptor(config, ifaceDesc,
                                                      reinterpret_cast<const IOUSBDescriptorHeader *>(endpoint)))) {
        uint8_t address = IOUSBGetEndpointAddress(endpoint);
        if ((address & 0x80) && IOUSBGetEndpointType(endpoint) == kIOUSBEndpointTypeInterrupt) {
            inAddress = address;
            break;
        }
    }
    IOUSBHostFreeDescriptor(config);

    if (!inAddress) {
        Log("no interrupt IN endpoint");
        return false;
    }

    ret = ivars->interface->CopyPipe(inAddress, &ivars->inPipe);
    if (ret != kIOReturnSuccess) {
        Log("CopyPipe(0x%x) failed: 0x%x", inAddress, ret);
        return false;
    }

    ret = ivars->interface->CreateIOBuffer(kIOMemoryDirectionIn, kReadBufferSize, &ivars->readBuffer);
    if (ret != kIOReturnSuccess) {
        Log("CreateIOBuffer failed: 0x%x", ret);
        return false;
    }

    ret = IOBufferMemoryDescriptor::Create(kIOMemoryDirectionInOut, scuf::kGamepadReportSize, 0,
                                           &ivars->reportBuffer);
    if (ret != kIOReturnSuccess) {
        Log("report buffer Create failed: 0x%x", ret);
        return false;
    }
    ivars->reportBuffer->SetLength(scuf::kGamepadReportSize);

    ret = CreateActionReadComplete(0, &ivars->readAction);
    if (ret != kIOReturnSuccess) {
        Log("CreateActionReadComplete failed: 0x%x", ret);
        return false;
    }

    return true;
}

kern_return_t IMPL(ScufDriver, Start)
{
    kern_return_t ret = Start(provider, SUPERDISPATCH);
    if (ret != kIOReturnSuccess) {
        Log("Start failed: 0x%x", ret);
        Stop(provider, SUPERDISPATCH);
        return ret;
    }

    // The HID device is registered now; start the read loop
    ret = ivars->inPipe->AsyncIO(ivars->readBuffer, kReadBufferSize, ivars->readAction, 0);
    if (ret != kIOReturnSuccess) {
        Log("initial AsyncIO failed: 0x%x", ret);
        Stop(provider, SUPERDISPATCH);
        return ret;
    }

    // DriverKit services aren't published until they register themselves;
    // without this the HID device never appears and nothing matches on it
    RegisterService();

    Log("started");
    return kIOReturnSuccess;
}

kern_return_t IMPL(ScufDriver, Stop)
{
    ivars->stopping = true;
    if (ivars->inPipe) {
        ivars->inPipe->Abort(0, kIOReturnAborted, this);
    }
    if (ivars->interface) {
        ivars->interface->Close(this, 0);
    }
    Log("stopped");
    return Stop(provider, SUPERDISPATCH);
}

OSDictionary *ScufDriver::newDeviceDescription()
{
    OSDictionary *dict = OSDictionary::withCapacity(5);
    if (!dict) {
        return nullptr;
    }

    auto setNumber = [dict](const char *key, uint64_t value) {
        OSNumber *n = OSNumber::withNumber(value, 32);
        if (n) {
            dict->setObject(key, n);
            n->release();
        }
    };
    auto setString = [dict](const char *key, const char *value) {
        OSString *s = OSString::withCString(value);
        if (s) {
            dict->setObject(key, s);
            s->release();
        }
    };

    // Present as an Xbox Series X|S controller over Bluetooth LE: SDL (used by
    // Obelisk and many games) recognizes this ID natively, and chooses its
    // Bluetooth report parser from the transport. See GamepadReport.h.
    setNumber(kIOHIDVendorIDKey, scuf::kXboxVendorID);
    setNumber(kIOHIDProductIDKey, scuf::kXboxSeriesXBLEProductID);
    setString(kIOHIDTransportKey, "Bluetooth Low Energy");
    setString(kIOHIDManufacturerKey, "SCUF");
    setString(kIOHIDProductKey, "SCUF Nemesis Pro 8K");

    return dict;
}

OSData *ScufDriver::newReportDescriptor()
{
    return OSData::withBytes(scuf::kReportDescriptor, sizeof(scuf::kReportDescriptor));
}

void IMPL(ScufDriver, ReadComplete)
{
    if (ivars->stopping || status == kIOReturnAborted || status == kIOReturnNotOpen) {
        return;
    }

    if (status == kIOReturnSuccess) {
        IOAddressSegment in = {}, out = {};
        if (ivars->readBuffer->GetAddressRange(&in) == kIOReturnSuccess &&
            ivars->reportBuffer->GetAddressRange(&out) == kIOReturnSuccess) {
            auto *raw = reinterpret_cast<const uint8_t *>(in.address);
            auto *report = reinterpret_cast<uint8_t *>(out.address);
            if (scuf::translate(raw, actualByteCount, report)) {
                handleReport(completionTimestamp, ivars->reportBuffer, scuf::kGamepadReportSize,
                             kIOHIDReportTypeInput, 0);
            }
        }
    } else {
        // A failed transfer stalls the pipe; clear it or every later read fails too
        Log("read failed: 0x%x", status);
        ivars->inPipe->ClearStall(true);
    }

    kern_return_t ret = ivars->inPipe->AsyncIO(ivars->readBuffer, kReadBufferSize, ivars->readAction, 0);
    if (ret != kIOReturnSuccess) {
        Log("re-arm AsyncIO failed: 0x%x", ret);
    }
}
