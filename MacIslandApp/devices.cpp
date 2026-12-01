#include "devices.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <mmdeviceapi.h>
#include <hidsdi.h>
#include <hidusage.h>
#include <cfgmgr32.h>
#include <wrl/client.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "hid.lib")
#pragma comment(lib, "cfgmgr32.lib")
#pragma comment(lib, "ole32.lib")

using winrt::Windows::Devices::Bluetooth::BluetoothDevice;
using winrt::Windows::Devices::Bluetooth::BluetoothLEDevice;
using winrt::Windows::Devices::Enumeration::DeviceInformation;
using winrt::Windows::Devices::Enumeration::DeviceInformationCollection;
using winrt::Windows::Foundation::PropertyType;

namespace mi {
namespace {

// 控制中心点「刷新」后置位，下一轮轮询强制做慢刷新。
std::atomic<bool> g_refreshRequested = false;

// 属性键（与 functiondiscoverykeys_devpkey.h / devpkey.h 一致）。
// 这里手写常量，避免为了一个键把 INITGUID 引入整个编译单元。
constexpr PROPERTYKEY kPkeyDeviceEnumeratorName{
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 24 };
constexpr PROPERTYKEY kPkeyDeviceFriendlyName{
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
constexpr DEVPROPKEY kDevpkeyContainerId{
    { 0x8c7ed206, 0x3f8a, 0x4827, { 0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c } }, 2 };
constexpr DEVPROPKEY kDevpkeyInstanceId{
    { 0x78c34fc8, 0x104a, 0x4aca, { 0x9e, 0xa4, 0x52, 0x4d, 0x52, 0x99, 0x6e, 0x57 } }, 256 };
constexpr DEVPROPKEY kDevpkeyFriendlyName{
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
constexpr DEVPROPKEY kDevpkeyDeviceDesc{
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 2 };
// USB 设备上报的产品名（iProduct），如「NK mouse NANO dongle」「Ace 60 Pro」。
constexpr DEVPROPKEY kDevpkeyBusReportedDesc{
    { 0x540b947e, 0x8b40, 0x45bc, { 0xa8, 0xa2, 0x6a, 0x0b, 0x89, 0x4c, 0xbd, 0xa2 } }, 4 };
// 兼容 ID（REG_MULTI_SZ），含 USB\Class_03&SubClass_01&Prot_xx。
constexpr DEVPROPKEY kDevpkeyCompatibleIds{
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 4 };

// ---------------------------------------------------------------- 字符串工具

std::wstring ToLower(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return text;
}

bool ContainsNoCase(const std::wstring& haystack, const std::wstring& needle) {
    if (needle.empty()) return false;
    return ToLower(haystack).find(ToLower(needle)) != std::wstring::npos;
}

bool EqualsNoCase(const std::wstring& a, const std::wstring& b) {
    return ToLower(a) == ToLower(b);
}

// 从设备接口路径里取 VID/PID（Raw Input 返回的路径大小写不一定和符号链接一致，
// 直接 CreateFile 可能失败，所以从路径文本解析最稳）。
unsigned short PathHexValue(const std::wstring& path, const wchar_t* key) {
    const std::wstring lower = ToLower(path);
    size_t pos = lower.find(key);
    if (pos == std::wstring::npos) return 0;
    pos += std::wcslen(key);
    if (pos + 4 > lower.size()) return 0;
    unsigned value = 0;
    for (size_t i = pos; i < pos + 4; ++i) {
        const wchar_t c = lower[i];
        unsigned digit = 0;
        if (c >= L'0' && c <= L'9') {
            digit = static_cast<unsigned>(c - L'0');
        } else if (c >= L'a' && c <= L'f') {
            digit = static_cast<unsigned>(c - L'a') + 10;
        } else {
            return 0;
        }
        value = value * 16 + digit;
    }
    return static_cast<unsigned short>(value);
}

// 「HID-compliant mouse」这类泛化名对用户没有意义，遇到就继续往父设备找。
bool IsGenericDeviceName(const std::wstring& name) {
    if (name.empty()) return true;
    static const wchar_t* kGeneric[] = {
        L"hid-compliant", L"hid 兼容",  L"hid keyboard",  L"hid 键盘",   L"hid mouse",
        L"hid 鼠标",      L"usb input device", L"usb 输入设备", L"hid i2c", L"converteddevice",
        L"input device",   L"输入设备",  L"usb composite", L"usb 复合",
    };
    const std::wstring lower = ToLower(name);
    for (const wchar_t* generic : kGeneric) {
        if (lower.find(generic) != std::wstring::npos) return true;
    }
    return false;
}

std::wstring InterfaceInstanceId(const std::wstring& path) {
    wchar_t buffer[MAX_DEVICE_ID_LEN]{};
    ULONG size = sizeof(buffer);
    DEVPROPTYPE type = 0;
    if (CM_Get_Device_Interface_PropertyW(path.c_str(), &kDevpkeyInstanceId, &type,
                                          reinterpret_cast<PBYTE>(buffer), &size,
                                          0) != CR_SUCCESS) {
        return L"";
    }
    return buffer;
}

std::wstring DevNodePropertyString(DEVINST devInst, const DEVPROPKEY& key) {
    DEVPROPTYPE type = 0;
    wchar_t buffer[512]{};
    ULONG size = sizeof(buffer);
    if (CM_Get_DevNode_PropertyW(devInst, &key, &type, reinterpret_cast<PBYTE>(buffer), &size,
                                 0) == CR_SUCCESS &&
        type == DEVPROP_TYPE_STRING && buffer[0]) {
        return buffer;
    }
    return L"";
}

struct DeviceIdentity {
    std::wstring name;
    bool bluetooth = false;
    bool usb = false;
};

// 沿设备树往上走：HID 接口自己的名字多半是「HID-compliant …」，
// 真正的产品名在 USB 复合设备 / 蓝牙设备节点上（如「Ace 60 Pro」「NK mouse NANO dongle」）。
DeviceIdentity IdentifyDevice(const std::wstring& interfacePath) {
    DeviceIdentity identity;
    const std::wstring instanceId = InterfaceInstanceId(interfacePath);
    auto classify = [&identity](const std::wstring& id) {
        const std::wstring lower = ToLower(id);
        if (lower.find(L"bth") != std::wstring::npos) identity.bluetooth = true;
        if (lower.find(L"usb") != std::wstring::npos) identity.usb = true;
    };
    classify(instanceId);
    DEVINST devInst = 0;
    if (instanceId.empty() ||
        CM_Locate_DevNodeW(&devInst, const_cast<DEVINSTID_W>(instanceId.c_str()),
                           CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
        return identity;
    }
    std::wstring firstFound;
    for (int level = 0; level < 5; ++level) {
        // 优先 USB 上报的产品名，其次 FriendlyName，最后 DeviceDesc
        for (const DEVPROPKEY* key :
             { &kDevpkeyBusReportedDesc, &kDevpkeyFriendlyName, &kDevpkeyDeviceDesc }) {
            const std::wstring name = DevNodePropertyString(devInst, *key);
            if (name.empty()) continue;
            if (!IsGenericDeviceName(name)) {
                if (identity.name.empty()) identity.name = name;
                break;
            }
            if (firstFound.empty()) firstFound = name;
        }
        if (!identity.name.empty()) break;
        DEVINST parent = 0;
        if (CM_Get_Parent(&parent, devInst, 0) != CR_SUCCESS) break;
        devInst = parent;
        classify(DevNodePropertyString(devInst, kDevpkeyInstanceId));
    }
    if (identity.name.empty()) identity.name = firstFound;
    return identity;
}

// USB 接口的 HID 协议号：2 = 鼠标（boot mouse），1 = 键盘（boot keyboard），0 = 其它。
// 有些键盘（本机 Ace 60 Pro）的接口是 Prot_01，却附带一个鼠标集合；用协议号
// 就能把这种「键盘附带的鼠标集合」和真正的鼠标接口分开。
int DeviceUsbProtocol(const std::wstring& interfacePath) {
    const std::wstring instanceId = InterfaceInstanceId(interfacePath);
    DEVINST devInst = 0;
    if (instanceId.empty() ||
        CM_Locate_DevNodeW(&devInst, const_cast<DEVINSTID_W>(instanceId.c_str()),
                           CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
        return 0;
    }
    for (int level = 0; level < 5; ++level) {
        const std::wstring id = ToLower(DevNodePropertyString(devInst, kDevpkeyInstanceId));
        if (id.rfind(L"usb\\", 0) == 0) {
            wchar_t buffer[1024]{};
            DEVPROPTYPE type = 0;
            ULONG size = sizeof(buffer);
            if (CM_Get_DevNode_PropertyW(devInst, &kDevpkeyCompatibleIds, &type,
                                         reinterpret_cast<PBYTE>(buffer), &size,
                                         0) == CR_SUCCESS) {
                const wchar_t* end = buffer + size / sizeof(wchar_t);
                for (const wchar_t* item = buffer; item < end && *item;
                     item += std::wcslen(item) + 1) {
                    const std::wstring compatible = ToLower(item);
                    if (compatible.find(L"&prot_02") != std::wstring::npos) return 2;
                    if (compatible.find(L"&prot_01") != std::wstring::npos) return 1;
                }
            }
            return 0;
        }
        DEVINST parent = 0;
        if (CM_Get_Parent(&parent, devInst, 0) != CR_SUCCESS) break;
        devInst = parent;
    }
    return 0;
}

// WinRT 异步操作带超时地等待结果。GATT / 设备枚举卡住时不能拖死整个轮询线程。
template <typename T>
bool Await(const winrt::Windows::Foundation::IAsyncOperation<T>& operation, T& out,
           DWORD timeoutMs) {
    struct State {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        bool ok = false;
        T value{ nullptr };
    };
    auto state = std::make_shared<State>();
    try {
        operation.Completed([state](const winrt::Windows::Foundation::IAsyncOperation<T>& sender,
                                    winrt::Windows::Foundation::AsyncStatus) {
            bool ok = false;
            T value{ nullptr };
            try {
                value = sender.GetResults();
                ok = true;
            } catch (...) {
            }
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->value = std::move(value);
                state->ok = ok;
                state->done = true;
            }
            state->cv.notify_all();
        });
    } catch (...) {
        return false;
    }
    std::unique_lock<std::mutex> lock(state->mutex);
    if (!state->cv.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                            [&state] { return state->done; })) {
        return false;
    }
    if (!state->ok) return false;
    out = std::move(state->value);
    return true;
}

// ---------------------------------------------------------------- 蓝牙 AEP 属性

winrt::Windows::Foundation::IInspectable LookupProperty(const DeviceInformation& info,
                                                        const wchar_t* key) {
    try {
        auto properties = info.Properties();
        if (!properties) return nullptr;
        const winrt::hstring name{ key };
        if (!properties.HasKey(name)) return nullptr;
        return properties.Lookup(name);
    } catch (...) {
        return nullptr;
    }
}

bool TryGetString(const DeviceInformation& info, const wchar_t* key, std::wstring& out) {
    auto value = LookupProperty(info, key);
    if (!value) return false;
    try {
        auto property = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        if (!property || property.Type() != PropertyType::String) return false;
        out = property.GetString().c_str();
        return !out.empty();
    } catch (...) {
        return false;
    }
}

bool TryGetInt(const DeviceInformation& info, const wchar_t* key, int& out) {
    auto value = LookupProperty(info, key);
    if (!value) return false;
    try {
        auto property = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        if (!property) return false;
        switch (property.Type()) {
        case PropertyType::UInt8: out = property.GetUInt8(); return true;
        case PropertyType::Int16: out = property.GetInt16(); return true;
        case PropertyType::UInt16: out = property.GetUInt16(); return true;
        case PropertyType::Int32: out = property.GetInt32(); return true;
        case PropertyType::UInt32: out = static_cast<int>(property.GetUInt32()); return true;
        default: return false;
        }
    } catch (...) {
        return false;
    }
}

bool TryGetBool(const DeviceInformation& info, const wchar_t* key, bool& out) {
    auto value = LookupProperty(info, key);
    if (!value) return false;
    try {
        auto property = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        if (!property || property.Type() != PropertyType::Boolean) return false;
        out = property.GetBoolean();
        return true;
    } catch (...) {
        return false;
    }
}

bool TryGetGuid(const DeviceInformation& info, const wchar_t* key, GUID& out) {
    auto value = LookupProperty(info, key);
    if (!value) return false;
    try {
        auto property = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        if (!property || property.Type() != PropertyType::Guid) return false;
        out = property.GetGuid();
        return true;
    } catch (...) {
        return false;
    }
}

struct BluetoothAep {
    std::wstring name;
    std::wstring address;
    GUID container{};
    bool hasContainer = false;
    bool connected = false;
    bool audio = false;
    bool ble = false;
    bool hasBattery = false;
    int battery = -1;
};

std::vector<BluetoothAep> EnumerateBluetooth() {
    std::vector<BluetoothAep> result;
    auto requested = winrt::single_threaded_vector<winrt::hstring>();
    requested.Append(L"System.Devices.BatteryLife");
    requested.Append(L"System.Devices.Aep.ContainerId");
    requested.Append(L"System.Devices.Aep.DeviceAddress");
    requested.Append(L"System.Devices.Aep.IsConnected");
    requested.Append(L"System.Devices.Aep.Bluetooth.Cod.Major");
    for (int pass = 0; pass < 2; ++pass) {
        try {
            const winrt::hstring selector =
                pass == 0 ? BluetoothDevice::GetDeviceSelectorFromPairingState(true)
                          : BluetoothLEDevice::GetDeviceSelectorFromPairingState(true);
            DeviceInformationCollection infos{ nullptr };
            if (!Await(DeviceInformation::FindAllAsync(selector, requested), infos, 8000) ||
                !infos) {
                continue;
            }
            for (const auto& info : infos) {
                BluetoothAep item;
                item.ble = pass == 1;
                TryGetString(info, L"System.ItemNameDisplay", item.name);
                if (item.name.empty()) {
                    try {
                        item.name = info.Name().c_str();
                    } catch (...) {
                    }
                }
                TryGetString(info, L"System.Devices.Aep.DeviceAddress", item.address);
                TryGetBool(info, L"System.Devices.Aep.IsConnected", item.connected);
                item.hasContainer = TryGetGuid(info, L"System.Devices.Aep.ContainerId",
                                               item.container);
                int code = 0;
                if (TryGetInt(info, L"System.Devices.Aep.Bluetooth.Cod.Major", code)) {
                    item.audio = code == 4;  // 音频 / 视频类
                }
                int battery = 0;
                if (TryGetInt(info, L"System.Devices.BatteryLife", battery) && battery >= 0 &&
                    battery <= 100) {
                    item.battery = battery;
                    item.hasBattery = true;
                }
                if (!item.name.empty()) result.push_back(std::move(item));
            }
        } catch (...) {
        }
    }
    return result;
}

// 把 "db:5d:10:c6:c0:cc" 这样的地址串转成 BluetoothLEDevice 需要的 48 位整数。
uint64_t ParseBluetoothAddress(const std::wstring& text) {
    uint64_t value = 0;
    int digits = 0;
    for (wchar_t c : text) {
        if (std::iswxdigit(c)) {
            const int digit = std::iswdigit(c) ? (c - L'0') : (std::towlower(c) - L'a' + 10);
            value = (value << 4) | static_cast<uint64_t>(digit);
            ++digits;
        } else if (c == L':' || c == L'-') {
            continue;
        } else {
            break;
        }
    }
    return digits >= 12 ? value : 0;
}

// 读取 BLE 设备的标准 Battery Service（0x180F / 0x2A19）。
// 这是「从设备驱动拿电量」最通用的路径：本机的 ATK BLE 鼠标就是走这条。
bool ReadBleBattery(uint64_t address, int& percent) {
    using namespace winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
    BluetoothLEDevice device{ nullptr };
    if (!Await(BluetoothLEDevice::FromBluetoothAddressAsync(address), device, 4000) || !device) {
        return false;
    }
    bool found = false;
    try {
        GattDeviceServicesResult services{ nullptr };
        if (Await(device.GetGattServicesForUuidAsync(GattServiceUuids::Battery()), services,
                  5000) &&
            services && services.Status() == GattCommunicationStatus::Success) {
            for (const auto& service : services.Services()) {
                GattCharacteristicsResult characteristics{ nullptr };
                if (!Await(service.GetCharacteristicsForUuidAsync(
                               GattCharacteristicUuids::BatteryLevel()),
                           characteristics, 5000) ||
                    !characteristics ||
                    characteristics.Status() != GattCommunicationStatus::Success) {
                    continue;
                }
                for (const auto& characteristic : characteristics.Characteristics()) {
                    GattReadResult readResult{ nullptr };
                    if (!Await(characteristic.ReadValueAsync(), readResult, 5000) ||
                        !readResult || readResult.Status() != GattCommunicationStatus::Success) {
                        continue;
                    }
                    auto buffer = readResult.Value();
                    if (!buffer) continue;
                    auto reader = winrt::Windows::Storage::Streams::DataReader::FromBuffer(buffer);
                    const uint8_t level = reader.ReadByte();
                    if (level <= 100) {
                        percent = level;
                        found = true;
                        break;
                    }
                }
                if (found) break;
            }
        }
    } catch (...) {
    }
    try {
        device.Close();
    } catch (...) {
    }
    return found;
}

// ---------------------------------------------------------------- HID 设备

struct HidDevice {
    std::wstring path;
    std::wstring name;
    std::wstring transport;
    bool bluetooth = false;
    unsigned short vendorId = 0;
    unsigned short productId = 0;
    int usbProtocol = 0;  // 2 = USB 鼠标接口，1 = USB 键盘接口
    GUID container{};
    bool hasContainer = false;
};

// HID 标准「Battery Strength」（Generic Device Controls 0x06 / 0x20）。
// 部分 2.4G 鼠标 / 键盘会把电量放在这个标准用途里，由驱动直接上报。
int ReadHidBatteryStrength(const std::wstring& path) {
    HANDLE device = CreateFileW(path.c_str(), GENERIC_READ,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                                nullptr);
    if (device == INVALID_HANDLE_VALUE) return -1;
    int result = -1;
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (HidD_GetPreparsedData(device, &preparsed) && preparsed) {
        HIDP_CAPS caps{};
        if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
            for (HIDP_REPORT_TYPE reportType : { HidP_Feature, HidP_Input }) {
                if (reportType == HidP_Feature && caps.FeatureReportByteLength == 0) continue;
                if (reportType == HidP_Input && caps.InputReportByteLength == 0) continue;
                USHORT valueCount = 0;
                HidP_GetValueCaps(reportType, nullptr, &valueCount, preparsed);
                if (valueCount == 0) continue;
                std::vector<HIDP_VALUE_CAPS> valueCaps(valueCount);
                if (HidP_GetValueCaps(reportType, valueCaps.data(), &valueCount, preparsed) !=
                    HIDP_STATUS_SUCCESS) {
                    continue;
                }
                for (USHORT i = 0; i < valueCount && result < 0; ++i) {
                    const HIDP_VALUE_CAPS& value = valueCaps[i];
                    if (value.UsagePage != 0x06 || value.NotRange.Usage != 0x20) continue;
                    if (reportType != HidP_Feature) continue;  // 输入报表需要打开设备读流，代价高
                    std::vector<BYTE> report(caps.FeatureReportByteLength, 0);
                    if (report.empty()) break;
                    report[0] = value.ReportID;
                    if (!HidD_GetFeature(device, report.data(),
                                         static_cast<ULONG>(report.size()))) {
                        continue;
                    }
                    ULONG level = 0;
                    if (HidP_GetUsageValue(reportType, value.UsagePage, value.LinkCollection,
                                           value.NotRange.Usage, &level, preparsed,
                                           reinterpret_cast<PCHAR>(report.data()),
                                           static_cast<ULONG>(report.size())) ==
                        HIDP_STATUS_SUCCESS) {
                        result = static_cast<int>(std::min<ULONG>(level, 100));
                    }
                }
            }
        }
        HidD_FreePreparsedData(preparsed);
    }
    CloseHandle(device);
    return result;
}

std::vector<HidDevice> EnumerateHid(bool mouse) {
    std::vector<HidDevice> result;
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || count == 0) {
        return result;
    }
    std::vector<RAWINPUTDEVICELIST> list(count);
    if (GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST)) ==
        static_cast<UINT>(-1)) {
        return result;
    }
    for (UINT i = 0; i < count; ++i) {
        if (list[i].dwType != static_cast<DWORD>(mouse ? RIM_TYPEMOUSE : RIM_TYPEKEYBOARD)) {
            continue;
        }
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) ==
            static_cast<UINT>(-1)) {
            continue;
        }
        // RID_DEVICE_INFO 只给出设备类型（鼠标 / 键盘），没有 Usage Page；
        // 上面的 dwType 过滤已经足够把两类设备分开。
        UINT nameSize = 0;
        GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, nullptr, &nameSize);
        if (nameSize == 0) continue;
        std::wstring path(nameSize, L'\0');
        const UINT copied =
            GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, path.data(), &nameSize);
        if (copied == static_cast<UINT>(-1)) continue;
        path.resize(std::wcslen(path.c_str()));
        if (path.empty()) continue;

        HidDevice device;
        device.path = path;
        device.vendorId = PathHexValue(path, L"vid_");
        device.productId = PathHexValue(path, L"pid_");

        HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                                    nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            wchar_t product[256]{};
            if (HidD_GetProductString(handle, product, sizeof(product))) {
                device.name = product;
            }
            HIDD_ATTRIBUTES attributes{};
            attributes.Size = sizeof(attributes);
            if (HidD_GetAttributes(handle, &attributes)) {
                device.vendorId = attributes.VendorID;
                device.productId = attributes.ProductID;
            }
            CloseHandle(handle);
        }

        device.usbProtocol = DeviceUsbProtocol(path);
        const DeviceIdentity identity = IdentifyDevice(path);
        device.bluetooth = identity.bluetooth;
        device.transport = identity.bluetooth ? L"蓝牙" : (identity.usb ? L"USB" : L"内置");
        if (IsGenericDeviceName(device.name) && !identity.name.empty()) {
            device.name = identity.name;
        }
        if (device.name.empty()) {
            device.name = mouse ? L"鼠标" : L"键盘";
        }

        ULONG propertySize = sizeof(device.container);
        DEVPROPTYPE propertyType = 0;
        if (CM_Get_Device_Interface_PropertyW(
                path.c_str(), &kDevpkeyContainerId, &propertyType,
                reinterpret_cast<PBYTE>(&device.container), &propertySize, 0) == CR_SUCCESS &&
            propertyType == DEVPROP_TYPE_GUID) {
            device.hasContainer = true;
        }
        result.push_back(std::move(device));
    }
    return result;
}

int HidScore(const HidDevice& device) {
    int score = device.bluetooth ? 30 : (device.transport == L"USB" ? 20 : 5);
    const std::wstring lower = ToLower(device.name);
    if (lower.find(L"hid-compliant") == std::wstring::npos &&
        lower.find(L"hid 兼容") == std::wstring::npos) {
        score += 15;
    }
    // USB 接口本身就是鼠标 / 键盘协议的优先于「附带的集合」
    if (device.usbProtocol == 2) score += 20;
    else if (device.usbProtocol == 1) score += 10;
    return score;
}

// ---------------------------------------------------------------- Compx 私有协议

// 一部分 2.4G 鼠标的接收器（Compx / ATK 一代，例如本机 "NK mouse NANO dongle"，
// VID 0x373B）除了标准的鼠标集合外，还暴露一个私有 HID 集合：
// Usage Page 0xFF02 / Usage 2，17 字节输入 + 17 字节输出报表。
// 往这个集合发 0x04 指令即可查询电量，响应第 6 字节是百分比，第 8–9 字节是电压（mV，大端）。
// 协议是社区逆向结果（Techxey/atk-mouse-battery），未必适用于其它厂商，
// 所以只对 VID 0x373B 的接收器尝试；失败就当作读不到。
GUID kHidDeviceInterface = { 0x4d1e55b2,
                             0xf16f,
                             0x11cf,
                             { 0x88, 0xcb, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30 } };
constexpr int kCompxReportSize = 17;

BYTE CompxChecksum(const BYTE* frame) {
    unsigned sum = 0;
    for (int i = 1; i <= kCompxReportSize - 2; ++i) sum += frame[i];
    return static_cast<BYTE>(0x4D - (sum & 0xFF));
}

std::vector<std::wstring> ListHidInterfacePaths() {
    std::vector<std::wstring> paths;
    ULONG length = 0;
    if (CM_Get_Device_Interface_List_SizeW(&length, &kHidDeviceInterface, nullptr,
                                           CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS ||
        length == 0) {
        return paths;
    }
    std::vector<wchar_t> buffer(length);
    if (CM_Get_Device_Interface_ListW(&kHidDeviceInterface, nullptr, buffer.data(), length,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) {
        return paths;
    }
    for (const wchar_t* path = buffer.data(); *path; path += std::wcslen(path) + 1) {
        paths.emplace_back(path);
    }
    return paths;
}

// 该接口是否是 Compx 的电量指令集合（17 字节、Usage Page 0xFF02 / Usage 2）。
bool IsCompxVendorCollection(const std::wstring& path) {
    HANDLE device = CreateFileW(path.c_str(), GENERIC_READ,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                                nullptr);
    if (device == INVALID_HANDLE_VALUE) return false;
    bool match = false;
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    HIDP_CAPS caps{};
    if (HidD_GetPreparsedData(device, &preparsed) && preparsed &&
        HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
        match = caps.UsagePage == 0xFF02 && caps.Usage == 0x0002 &&
                caps.InputReportByteLength == kCompxReportSize &&
                caps.OutputReportByteLength == kCompxReportSize;
    }
    if (preparsed) HidD_FreePreparsedData(preparsed);
    CloseHandle(device);
    return match;
}

// 发 0x04 电量指令并等响应；读不到返回 -1。
int QueryCompxBattery(const std::wstring& path) {
    HANDLE device = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                FILE_FLAG_OVERLAPPED, nullptr);
    if (device == INVALID_HANDLE_VALUE) return -1;
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    int result = -1;
    if (event) {
        // 先排空上一次遗留的输入报文，免得把旧数据当成这次的响应
        for (int i = 0; i < 8; ++i) {
            OVERLAPPED overlapped{};
            overlapped.hEvent = event;
            BYTE frame[kCompxReportSize]{};
            DWORD read = 0;
            ResetEvent(event);
            const BOOL started = ReadFile(device, frame, kCompxReportSize, &read, &overlapped);
            if (!started && GetLastError() != ERROR_IO_PENDING) break;
            if (WaitForSingleObject(event, 0) != WAIT_OBJECT_0) {
                CancelIoEx(device, &overlapped);
                break;
            }
        }
        for (int attempt = 0; attempt < 2 && result < 0; ++attempt) {
            if (attempt) Sleep(120);
            BYTE request[kCompxReportSize]{};
            request[0] = 0x08;
            request[1] = 0x04;
            request[kCompxReportSize - 1] = CompxChecksum(request);
            if (!HidD_SetOutputReport(device, request, kCompxReportSize)) break;
            const ULONGLONG deadline = GetTickCount64() + 1500;
            for (;;) {
                const ULONGLONG now = GetTickCount64();
                if (now >= deadline) break;
                OVERLAPPED overlapped{};
                overlapped.hEvent = event;
                BYTE frame[kCompxReportSize]{};
                DWORD read = 0;
                ResetEvent(event);
                const BOOL started = ReadFile(device, frame, kCompxReportSize, &read,
                                              &overlapped);
                if (!started && GetLastError() != ERROR_IO_PENDING) break;
                if (WaitForSingleObject(event, static_cast<DWORD>(deadline - now)) !=
                    WAIT_OBJECT_0) {
                    CancelIoEx(device, &overlapped);
                    break;
                }
                DWORD got = 0;
                if (!GetOverlappedResult(device, &overlapped, &got, FALSE) ||
                    got < kCompxReportSize) {
                    continue;
                }
                if (frame[0] != 0x08 || frame[1] != 0x04) continue;
                if (frame[kCompxReportSize - 1] != CompxChecksum(frame)) continue;
                const int percent = frame[6];
                if (percent <= 100) result = percent;
                break;
            }
        }
        CloseHandle(event);
    }
    CloseHandle(device);
    return result;
}

int ReadCompxBattery(const HidDevice& device) {
    if (device.vendorId != 0x373B || device.bluetooth) return -1;
    wchar_t tag[32]{};
    swprintf_s(tag, L"vid_%04x&pid_%04x", device.vendorId, device.productId);
    for (const std::wstring& path : ListHidInterfacePaths()) {
        if (!ContainsNoCase(path, tag)) continue;
        if (!IsCompxVendorCollection(path)) continue;
        const int level = QueryCompxBattery(path);
        if (level >= 0) return level;
    }
    return -1;
}

// ---------------------------------------------------------------- 音频端点

// 活动的渲染端点。蓝牙耳机不一定以 BTH 枚举器出现（本机的 Intel 蓝牙音频卸载
// 就把端点挂在 INTELAUDIO 下），所以不按枚举器过滤，改为用设备名和 AEP 结果匹配。
struct ActiveRender {
    std::wstring name;       // 「耳机 (JA-02 II)」→「JA-02 II」
    std::wstring friendly;   // 完整友好名
    bool bluetooth = false;  // 枚举器以 BTH 开头
    bool isDefault = false;
};

std::vector<ActiveRender> EnumerateActiveRenders() {
    std::vector<ActiveRender> result;
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator)))) {
        return result;
    }
    std::wstring defaultId;
    {
        Microsoft::WRL::ComPtr<IMMDevice> defaultDevice;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole,
                                                         &defaultDevice)) &&
            defaultDevice) {
            LPWSTR id = nullptr;
            if (SUCCEEDED(defaultDevice->GetId(&id)) && id) {
                defaultId = id;
                CoTaskMemFree(id);
            }
        }
    }
    Microsoft::WRL::ComPtr<IMMDeviceCollection> collection;
    if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) ||
        !collection) {
        return result;
    }
    UINT count = 0;
    collection->GetCount(&count);
    for (UINT i = 0; i < count; ++i) {
        Microsoft::WRL::ComPtr<IMMDevice> device;
        if (FAILED(collection->Item(i, &device)) || !device) continue;
        LPWSTR id = nullptr;
        const bool isDefault =
            SUCCEEDED(device->GetId(&id)) && id && defaultId == id;
        if (id) CoTaskMemFree(id);
        Microsoft::WRL::ComPtr<IPropertyStore> store;
        if (FAILED(device->OpenPropertyStore(STGM_READ, &store)) || !store) continue;
        ActiveRender endpoint;
        PROPVARIANT value;
        PropVariantInit(&value);
        std::wstring enumeratorName;
        if (SUCCEEDED(store->GetValue(kPkeyDeviceEnumeratorName, &value)) &&
            value.vt == VT_LPWSTR && value.pwszVal) {
            enumeratorName = value.pwszVal;
        }
        PropVariantClear(&value);
        if (enumeratorName.size() >= 3) {
            const std::wstring prefix = ToLower(enumeratorName.substr(0, 3));
            if (prefix == L"bth") endpoint.bluetooth = true;
        }

        PropVariantInit(&value);
        std::wstring friendly;
        if (SUCCEEDED(store->GetValue(kPkeyDeviceFriendlyName, &value)) &&
            value.vt == VT_LPWSTR && value.pwszVal) {
            friendly = value.pwszVal;
        }
        PropVariantClear(&value);
        if (friendly.empty()) continue;

        // "耳机 (Philips TAT1285)" → "Philips TAT1285"
        const size_t open = friendly.find(L'(');
        const size_t close = friendly.rfind(L')');
        if (open != std::wstring::npos && close != std::wstring::npos && close > open + 1) {
            endpoint.name = friendly.substr(open + 1, close - open - 1);
        } else {
            endpoint.name = friendly;
        }
        if (endpoint.name.empty()) endpoint.name = friendly;
        endpoint.friendly = std::move(friendly);
        endpoint.isDefault = isDefault;
        result.push_back(std::move(endpoint));
    }
    std::stable_sort(result.begin(), result.end(),
                     [](const ActiveRender& a, const ActiveRender& b) {
                         return a.isDefault && !b.isDefault;
                     });
    return result;
}

// AEP 里的设备名一般和端点友好名括号里的名字一致（如 JA-02 II）。
bool EndpointMatches(const std::wstring& deviceName, const std::vector<ActiveRender>& renders) {
    if (deviceName.empty()) return false;
    for (const auto& render : renders) {
        if (EqualsNoCase(render.name, deviceName) || ContainsNoCase(render.friendly, deviceName)) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- BatteryHub

// BatteryHub（third_party/batteryhub，GPL-3.0）自带 150 多款外设的电量协议，
// 补上 WinIsland 自己读不到的品牌鼠标 / 键盘 / 耳机。它以 Rust cdylib 的形式
// 放在 exe 旁边，运行时动态加载；DLL 不存在或 ABI 不符时自动退回原有读取方式。
struct BatteryHubReading {
    std::wstring name;
    std::wstring kind;  // mouse / keyboard / headset / gamepad / phone / other
    int percent = -1;
    bool charging = false;
    bool connected = false;
    bool asleep = false;
    bool full = false;
    unsigned short vendorId = 0;   // 设备自身 VID
    unsigned short hardwareVid = 0;  // 读取经过的接收器 / 线缆 / 蓝牙 HID 链路 VID
    unsigned short hardwarePid = 0;
};

class BatteryHubBridge {
public:
    // 读一次全部设备。DLL 缺失、ABI 不符或 JSON 解析失败时返回空列表。
    std::vector<BatteryHubReading> Poll() {
        std::vector<BatteryHubReading> result;
        if (!loaded_) Load();
        if (!loaded_) return result;
        char* json = poll_();
        if (!json) return result;
        result = Parse(json);
        free_(json);
        return result;
    }

private:
    using AbiVersionFn = unsigned (*)();
    using PollJsonFn = char* (*)();
    using FreeStringFn = void (*)(char*);

    static std::wstring ExecutableDirectory() {
        wchar_t path[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring result(path, length);
        const size_t slash = result.find_last_of(L"\\/");
        if (slash != std::wstring::npos) result.resize(slash + 1);
        return result;
    }

    void Load() {
        const std::wstring path = ExecutableDirectory() + L"batteryhub_ffi.dll";
        HMODULE module = LoadLibraryW(path.c_str());
        if (!module) return;
        auto version = reinterpret_cast<AbiVersionFn>(
            GetProcAddress(module, "batteryhub_abi_version"));
        auto poll = reinterpret_cast<PollJsonFn>(
            GetProcAddress(module, "batteryhub_poll_json"));
        auto freeString = reinterpret_cast<FreeStringFn>(
            GetProcAddress(module, "batteryhub_free_string"));
        if (!version || !poll || !freeString || version() != 1) {
            FreeLibrary(module);
            return;
        }
        module_ = module;
        poll_ = poll;
        free_ = freeString;
        loaded_ = true;
    }

    static std::wstring Utf8ToWide(const char* text) {
        if (!text) return {};
        const int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
        if (length <= 1) return {};
        std::wstring result(static_cast<size_t>(length), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text, -1, result.data(), length);
        result.resize(static_cast<size_t>(length - 1));
        return result;
    }

    static std::wstring JsonString(const winrt::Windows::Data::Json::JsonObject& object,
                                   const wchar_t* key) {
        try {
            const winrt::hstring value = object.GetNamedString(key);
            return std::wstring(value.c_str(), value.size());
        } catch (...) {
            return {};
        }
    }

    static int JsonNumber(const winrt::Windows::Data::Json::JsonObject& object,
                          const wchar_t* key) {
        try {
            return static_cast<int>(object.GetNamedNumber(key));
        } catch (...) {
            return -1;
        }
    }

    static unsigned short JsonU16(const winrt::Windows::Data::Json::JsonObject& object,
                                  const wchar_t* key) {
        const int value = JsonNumber(object, key);
        return value > 0 && value <= 0xFFFF ? static_cast<unsigned short>(value) : 0;
    }

    static bool JsonBool(const winrt::Windows::Data::Json::JsonObject& object,
                         const wchar_t* key) {
        try {
            return object.GetNamedBoolean(key);
        } catch (...) {
            return false;
        }
    }

    static std::vector<BatteryHubReading> Parse(const char* json) {
        std::vector<BatteryHubReading> result;
        try {
            const std::wstring text = Utf8ToWide(json);
            if (text.empty()) return result;
            const auto array = winrt::Windows::Data::Json::JsonArray::Parse(
                winrt::hstring(text));
            for (uint32_t i = 0; i < array.Size(); ++i) {
                const auto item = array.GetObjectAt(i);
                BatteryHubReading reading;
                reading.name = JsonString(item, L"name");
                reading.kind = JsonString(item, L"kind");
                reading.percent = JsonNumber(item, L"percent");
                reading.charging = JsonBool(item, L"charging");
                reading.connected = JsonBool(item, L"connected");
                reading.asleep = JsonBool(item, L"asleep");
                reading.full = JsonBool(item, L"full");
                reading.vendorId = JsonU16(item, L"vid");
                reading.hardwareVid = JsonU16(item, L"hwVid");
                reading.hardwarePid = JsonU16(item, L"hwPid");
                if (reading.percent >= 0 && reading.connected && !reading.asleep &&
                    !reading.name.empty()) {
                    result.push_back(std::move(reading));
                }
            }
        } catch (...) {
            result.clear();
        }
        return result;
    }

    HMODULE module_ = nullptr;
    PollJsonFn poll_ = nullptr;
    FreeStringFn free_ = nullptr;
    bool loaded_ = false;
};

// BatteryHub 一次全量扫描（逐个探测上百种私有协议）要几秒，放到独立线程里跑，
// 采集线程只读取最近一次的结果，避免把鼠标 / 键盘 / 耳机的状态刷新拖住。
std::mutex g_batteryHubMutex;
std::vector<BatteryHubReading> g_batteryHubReadings;

std::vector<BatteryHubReading> BatteryHubSnapshot() {
    std::lock_guard<std::mutex> lock(g_batteryHubMutex);
    return g_batteryHubReadings;
}

void StartBatteryHubWatcher(const std::atomic<bool>& shuttingDown) {
    std::thread([&shuttingDown]() {
        BatteryHubBridge bridge;
        while (!shuttingDown) {
            std::vector<BatteryHubReading> readings = bridge.Poll();
            {
                std::lock_guard<std::mutex> lock(g_batteryHubMutex);
                g_batteryHubReadings = std::move(readings);
            }
            // 新结果可能补上采集线程刚才读不到的电量，让它下一轮做慢刷新。
            g_refreshRequested.store(true);
            for (int i = 0; i < 1200 && !shuttingDown; ++i) Sleep(100);
        }
    }).detach();
}

// ---------------------------------------------------------------- 采集器

bool SameEntry(const DeviceEntry& a, const DeviceEntry& b) {
    return a.present == b.present && a.connected == b.connected && a.paired == b.paired &&
           a.bluetooth == b.bluetooth && a.name == b.name && a.transport == b.transport &&
           a.battery == b.battery && a.charging == b.charging;
}

class Collector {
public:
    DeviceSnapshot Collect(bool refreshBluetooth) {
        DeviceSnapshot snapshot;
        const auto mice = EnumerateHid(true);
        const auto keyboards = EnumerateHid(false);

        // 「鼠标接收器」：容器里有 USB 鼠标协议接口。这类设备顺带报出来的键盘集合
        // 不是真正的键盘，选键盘时避开。
        std::vector<GUID> mouseReceiverContainers;
        for (const auto& item : mice) {
            if (item.hasContainer && item.usbProtocol == 2) {
                mouseReceiverContainers.push_back(item.container);
            }
        }

        HidDevice mouse;
        HidDevice keyboard;
        const bool haveMouse = Pick(mice, mouse);
        const bool haveKeyboard = Pick(keyboards, keyboard, &mouseReceiverContainers);

        const auto renders = EnumerateActiveRenders();
        // 端点集合变化（插拔、蓝牙连断）就立刻重读蓝牙属性，别等 30 秒的慢轮询
        if (!refreshBluetooth && RenderSetChanged(renders)) refreshBluetooth = true;

        // 蓝牙设备枚举较慢（无适配器时也可能等超时），只在慢轮询里做
        if (refreshBluetooth) {
            bluetooth_ = EnumerateBluetooth();
            batteryhub_ = BatteryHubSnapshot();
        }

        if (haveMouse) {
            FillInput(snapshot.mouse, mouse, L"mouse", mouseBattery_, mouseCharging_,
                      mouseBatteryPath_, refreshBluetooth);
        }
        if (haveKeyboard) {
            FillInput(snapshot.keyboard, keyboard, L"keyboard", keyboardBattery_,
                      keyboardCharging_, keyboardBatteryPath_, refreshBluetooth);
        }

        // 已连接的蓝牙音频设备：优先取正在作为渲染端点使用的那个
        const BluetoothAep* headset = FindConnectedHeadset(renders);
        const ActiveRender* activeBle = nullptr;
        for (const auto& render : renders) {
            if (render.bluetooth) {
                activeBle = &render;
                break;
            }
        }
        if (headset) {
            FillHeadset(snapshot.headset, headset->name, refreshBluetooth);
        } else if (activeBle) {
            // AEP 没有给出已连接设备（枚举失败等），退回活动蓝牙端点
            FillHeadset(snapshot.headset, activeBle->name, refreshBluetooth);
        } else {
            // 没有连接中的耳机：看看系统里是否还留着已配对的蓝牙音频设备。
            // 未连接时不给电量，避免把上一次的数值当成当前状态。
            for (const auto& device : bluetooth_) {
                if (!device.audio) continue;
                snapshot.headset.paired = true;
                snapshot.headset.name = device.name;
                snapshot.headset.bluetooth = true;
                snapshot.headset.transport = L"蓝牙";
                break;
            }
            headsetBattery_ = -1;
            headsetBatteryPath_.clear();
        }
        return snapshot;
    }

private:
    // 同样有多套设备时，分数相近就按 avoidContainers 排除掉「不应算作该类设备」
    // 的候选（例如鼠标接收器附带的键盘集合），全被排除时退回分数最高的那个。
    static bool Pick(const std::vector<HidDevice>& devices, HidDevice& out,
                     const std::vector<GUID>* avoidContainers = nullptr) {
        int best = -1;
        int avoidedBest = -1;
        HidDevice avoided;
        for (const auto& device : devices) {
            const int score = HidScore(device);
            bool avoidedDevice = false;
            if (avoidContainers && device.hasContainer) {
                for (const GUID& guid : *avoidContainers) {
                    if (IsEqualGUID(device.container, guid)) {
                        avoidedDevice = true;
                        break;
                    }
                }
            }
            if (avoidedDevice) {
                if (score > avoidedBest) {
                    avoidedBest = score;
                    avoided = device;
                }
            } else if (score > best) {
                best = score;
                out = device;
            }
        }
        if (best >= 0) return true;
        if (avoidedBest >= 0) {
            out = avoided;
            return true;
        }
        return false;
    }

    // 活动端点集合变化时返回 true，并记下新的集合（用来提前触发蓝牙属性刷新）
    bool RenderSetChanged(const std::vector<ActiveRender>& renders) {
        std::vector<std::wstring> signature;
        signature.reserve(renders.size());
        for (const auto& render : renders) signature.push_back(render.friendly);
        if (signature == renderSignature_) return false;
        renderSignature_ = std::move(signature);
        return true;
    }

    // 在 AEP 结果里找当前已连接的蓝牙音频设备；多个时优先正在出声的那个
    const BluetoothAep* FindConnectedHeadset(const std::vector<ActiveRender>& renders) const {
        const BluetoothAep* fallback = nullptr;
        for (const auto& item : bluetooth_) {
            if (!item.audio || !item.connected) continue;
            if (EndpointMatches(item.name, renders)) return &item;
            if (!fallback) fallback = &item;
        }
        return fallback;
    }

    void FillHeadset(DeviceEntry& entry, const std::wstring& name, bool refresh) {
        entry.present = true;
        entry.connected = true;
        entry.bluetooth = true;
        entry.transport = L"蓝牙";
        entry.name = name;
        if (refresh || headsetBatteryPath_ != name) {
            headsetBatteryPath_ = name;
            headsetBattery_ = -1;
            headsetCharging_ = false;
            ResolveHeadsetBattery(entry, refresh);
            if (headsetBattery_ < 0) {
                if (const BatteryHubReading* hub = FindBatteryHub(L"headset", name)) {
                    headsetBattery_ = hub->percent;
                    headsetCharging_ = hub->charging;
                }
            }
        }
        entry.battery = headsetBattery_;
        entry.charging = headsetCharging_;
    }

    // BatteryHub 报的设备名和 WinIsland 从 HID / 音频端点拿到的名字不完全一样
    // （「Ace 60 Pro」对「MCHOSE Ace 60 Pro」），所以先按读取经过的接收器 / HID 链路
    // 的 VID/PID 匹配，再退回双向包含的名字匹配。
    const BatteryHubReading* FindBatteryHub(const wchar_t* kind, const std::wstring& name,
                                            unsigned short vendorId = 0,
                                            unsigned short productId = 0) const {
        if (vendorId) {
            for (const auto& reading : batteryhub_) {
                if (reading.kind != kind) continue;
                if ((reading.hardwareVid == vendorId && reading.hardwarePid == productId) ||
                    (reading.hardwareVid == 0 && reading.vendorId == vendorId)) {
                    return &reading;
                }
            }
        }
        if (name.size() < 2) return nullptr;
        for (const auto& reading : batteryhub_) {
            if (reading.kind != kind || reading.name.size() < 2) continue;
            if (EqualsNoCase(reading.name, name) || ContainsNoCase(name, reading.name) ||
                ContainsNoCase(reading.name, name)) {
                return &reading;
            }
        }
        return nullptr;
    }

    const BluetoothAep* MatchBluetooth(const HidDevice& device) const {
        if (device.hasContainer) {
            for (const auto& item : bluetooth_) {
                if (item.hasContainer && IsEqualGUID(item.container, device.container)) {
                    return &item;
                }
            }
        }
        if (!device.name.empty()) {
            for (const auto& item : bluetooth_) {
                if (item.name.empty()) continue;
                if (EqualsNoCase(item.name, device.name) ||
                    ContainsNoCase(item.name, device.name) ||
                    ContainsNoCase(device.name, item.name)) {
                    return &item;
                }
            }
        }
        return nullptr;
    }

    void FillInput(DeviceEntry& entry, const HidDevice& device, const wchar_t* kind,
                   int& cachedBattery, bool& cachedCharging, std::wstring& cachedPath,
                   bool refresh) {
        entry.present = true;
        entry.connected = true;
        entry.bluetooth = device.bluetooth;
        entry.transport = device.transport;
        entry.name = device.name;

        if (cachedPath != device.path) {
            cachedPath = device.path;
            cachedBattery = -1;
            cachedCharging = false;
            refresh = true;
        }
        if (refresh) {
            cachedBattery = ResolveInputBattery(device);
            cachedCharging = false;
            if (cachedBattery < 0) {
                if (const BatteryHubReading* hub = FindBatteryHub(
                        kind, device.name, device.vendorId, device.productId)) {
                    cachedBattery = hub->percent;
                    cachedCharging = hub->charging;
                }
            }
        }
        entry.battery = cachedBattery;
        entry.charging = cachedCharging;
    }

    int ResolveInputBattery(const HidDevice& device) {
        // 1. HID 标准 Battery Strength（驱动直接上报）
        const int hidLevel = ReadHidBatteryStrength(device.path);
        if (hidLevel >= 0) return hidLevel;
        // 2. Compx / ATK 2.4G 接收器私有协议（鼠标电量）
        const int compxLevel = ReadCompxBattery(device);
        if (compxLevel >= 0) return compxLevel;
        // 3. Windows 蓝牙 AEP 上报的电量
        const BluetoothAep* match = MatchBluetooth(device);
        if (!match) return -1;
        if (match->hasBattery) return match->battery;
        // 4. BLE GATT Battery Service
        if (match->ble) {
            const uint64_t address = ParseBluetoothAddress(match->address);
            int level = -1;
            if (address && ReadBleBattery(address, level)) return level;
        }
        return -1;
    }

    void ResolveHeadsetBattery(const DeviceEntry& entry, bool allowRead) {
        if (!allowRead) return;
        for (const auto& item : bluetooth_) {
            if (item.name.empty()) continue;
            if (!EqualsNoCase(item.name, entry.name) &&
                !ContainsNoCase(entry.name, item.name) &&
                !ContainsNoCase(item.name, entry.name)) {
                continue;
            }
            if (item.hasBattery) {
                headsetBattery_ = item.battery;
                return;
            }
            if (item.ble) {
                const uint64_t address = ParseBluetoothAddress(item.address);
                int level = -1;
                if (address && ReadBleBattery(address, level)) {
                    headsetBattery_ = level;
                    return;
                }
            }
        }
    }

    std::vector<BluetoothAep> bluetooth_;
    std::vector<BatteryHubReading> batteryhub_;
    std::vector<std::wstring> renderSignature_;
    int mouseBattery_ = -1;
    int keyboardBattery_ = -1;
    int headsetBattery_ = -1;
    bool mouseCharging_ = false;
    bool keyboardCharging_ = false;
    bool headsetCharging_ = false;
    std::wstring mouseBatteryPath_;
    std::wstring keyboardBatteryPath_;
    std::wstring headsetBatteryPath_;
};

}  // namespace

std::wstring DescribeDevice(const DeviceEntry& device) {
    if (device.present) {
        if (device.bluetooth) return L"蓝牙已连接";
        if (!device.transport.empty()) return L"已连接 · " + device.transport;
        return L"已连接";
    }
    return device.paired ? L"未连接" : L"未检测到";
}

void RequestDeviceRefresh() {
    g_refreshRequested.store(true);
}

void StartDeviceWatcher(HWND owner, UINT message, std::atomic<bool>& busy,
                        const std::atomic<bool>& shuttingDown) {
    StartBatteryHubWatcher(shuttingDown);
    std::thread([owner, message, &busy, &shuttingDown]() {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
        } catch (...) {
        }
        Collector collector;
        DeviceSnapshot previous;
        bool havePrevious = false;
        ULONGLONG lastSlow = 0;
        while (!shuttingDown) {
            const ULONGLONG now = GetTickCount64();
            const bool slow = !havePrevious || now - lastSlow >= 30000 ||
                              g_refreshRequested.exchange(false);
            DeviceSnapshot snapshot;
            try {
                snapshot = collector.Collect(slow);
            } catch (...) {
                snapshot = previous;
            }
            if (slow) lastSlow = GetTickCount64();
            const bool changed =
                !havePrevious || !SameEntry(previous.mouse, snapshot.mouse) ||
                !SameEntry(previous.keyboard, snapshot.keyboard) ||
                !SameEntry(previous.headset, snapshot.headset);
            if (changed && IsWindow(owner)) {
                auto* copy = new DeviceSnapshot(snapshot);
                if (!PostMessageW(owner, message, 0, reinterpret_cast<LPARAM>(copy))) {
                    delete copy;
                }
            }
            previous = std::move(snapshot);
            havePrevious = true;
            for (int i = 0; i < 20 && !shuttingDown; ++i) Sleep(100);
        }
        busy = false;
    }).detach();
}

}  // namespace mi
