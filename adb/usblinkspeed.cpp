// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "usblinkspeed.h"

#include <QStringList>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <cfgmgr32.h>
#include <initguid.h>
#include <usbiodef.h>
#include <usbioctl.h>

#include <cwchar>
#include <vector>
#endif

UsbLinkSpeed usbLinkSpeedFromAndroid(const QString& output)
{
    UsbLinkSpeed speed;
    for (const QString& line : output.toLower().split(QLatin1Char('\n'))) {
        const QString value = line.trimmed();
        UsbLinkSpeed current;
        if (value == QStringLiteral("low-speed")) {
            current = {1500000, false};
        } else if (value == QStringLiteral("full-speed")) {
            current = {12000000, false};
        } else if (value == QStringLiteral("high-speed")) {
            current = {480000000, false};
        } else if (value == QStringLiteral("super-speed")) {
            current = {5000000000.0, false};
        } else if (value == QStringLiteral("super-speed-plus")) {
            current = {10000000000.0, true};
        }
        if (current.bitsPerSecond > speed.bitsPerSecond) {
            speed = current;
        }
    }
    return speed;
}

UsbLinkSpeed queryHostUsbLinkSpeed(const QString& serial)
{
#ifdef Q_OS_WIN
    constexpr ULONG filter = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    ULONG length = 0;
    if (CM_Get_Device_ID_List_SizeW(&length, L"USB", filter) != CR_SUCCESS || length < 2) {
        return {};
    }
    std::vector<wchar_t> ids(length);
    if (CM_Get_Device_ID_ListW(L"USB", ids.data(), length, filter) != CR_SUCCESS) {
        return {};
    }
    wchar_t* match = nullptr;
    for (auto* id = ids.data(); *id; id += std::wcslen(id) + 1) {
        const auto parts = QString::fromWCharArray(id).split(QLatin1Char('\\'));
        if (parts.size() == 3 && parts.at(1).startsWith(QStringLiteral("VID_"), Qt::CaseInsensitive) &&
            !parts.at(1).contains(QStringLiteral("&MI_"), Qt::CaseInsensitive) &&
            parts.at(2).compare(serial, Qt::CaseInsensitive) == 0) {
            if (match) {
                return {};
            }
            match = id;
        }
    }
    DEVINST device = 0;
    DEVINST parent = 0;
    if (!match || CM_Locate_DevNodeW(&device, match, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS ||
        CM_Get_Parent(&parent, device, 0) != CR_SUCCESS) {
        return {};
    }
    ULONG address = 0;
    ULONG addressSize = sizeof(address);
    ULONG type = 0;
    wchar_t hubId[MAX_DEVICE_ID_LEN]{};
    if (CM_Get_DevNode_Registry_PropertyW(device, CM_DRP_ADDRESS, &type, &address, &addressSize, 0) !=
            CR_SUCCESS || type != REG_DWORD || addressSize != sizeof(address) || !address ||
        CM_Get_Device_IDW(parent, hubId, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) {
        return {};
    }
    ULONG pathSize = 0;
    auto hubGuid = GUID_DEVINTERFACE_USB_HUB;
    if (CM_Get_Device_Interface_List_SizeW(&pathSize, &hubGuid,
                                           hubId, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS ||
        pathSize < 2) {
        return {};
    }
    std::vector<wchar_t> hubPaths(pathSize);
    if (CM_Get_Device_Interface_ListW(&hubGuid, hubId, hubPaths.data(), pathSize,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) {
        return {};
    }
    HANDLE hub = CreateFileW(hubPaths.data(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, 0, nullptr);
    if (hub == INVALID_HANDLE_VALUE) {
        return {};
    }
    USB_NODE_CONNECTION_INFORMATION_EX_V2 infoV2{};
    infoV2.ConnectionIndex = address;
    infoV2.Length = sizeof(infoV2);
    infoV2.SupportedUsbProtocols.Usb300 = 1;
    DWORD returned = 0;
    const BOOL hasV2 = DeviceIoControl(hub, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX_V2,
                                       &infoV2, sizeof(infoV2), &infoV2, sizeof(infoV2),
                                       &returned, nullptr);
    struct {
        USB_NODE_CONNECTION_INFORMATION_EX info;
        USB_PIPE_INFO pipes[32];
    } connection{};
    auto& info = connection.info;
    info.ConnectionIndex = address;
    const BOOL hasConnection = DeviceIoControl(hub, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX,
                                               &connection, sizeof(connection), &connection,
                                               sizeof(connection),
                                               &returned, nullptr);
    CloseHandle(hub);
    if (hasV2 && infoV2.Flags.DeviceIsOperatingAtSuperSpeedPlusOrHigher) {
        return {10000000000.0, true};
    }
    if (hasV2 && infoV2.Flags.DeviceIsOperatingAtSuperSpeedOrHigher) {
        return {5000000000.0, false};
    }
    if (!hasConnection || info.ConnectionStatus != DeviceConnected) {
        return {};
    }
    switch (info.Speed) {
    case UsbLowSpeed: return {1500000, false};
    case UsbFullSpeed: return {12000000, false};
    case UsbHighSpeed: return {480000000, false};
    case UsbSuperSpeed: return {5000000000.0, false};
    default: return {};
    }
#else
    Q_UNUSED(serial);
    return {};
#endif
}
