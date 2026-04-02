#pragma once
#include <windows.h>
#include "dhnetsdk.h"
#include <vector>
#include <string>

struct Device
{
    std::string ip;
    std::string mac;
    std::string userName;
    std::string searchLocalIp;
    std::string subnetMask;
    std::string gateway;
    std::string serialNumber;
    std::string model;
    std::string status;
    unsigned char initStatus;
    unsigned char pwdResetWay;
    unsigned char pwdFindVersion;
    unsigned char abroadInfo;
    bool hasSearchInfo;
    DEVICE_NET_INFO_EX2 searchInfo;
};

struct DeviceScanResult
{
    std::vector<Device> devices;
    std::vector<std::string> localAdapterIps;
    std::vector<std::string> searchLocalIps;
};

enum class DeviceSearchMode
{
    Fast,
    Full,
};

const std::vector<std::string>& GetLocalAdapterIPs();
const std::vector<std::string>& GetSearchLocalIPs();
DeviceScanResult PerformScanDevices(const std::string& localIp, const std::string& targetSpec, DeviceSearchMode searchMode = DeviceSearchMode::Full);
void CommitScanDevices(const DeviceScanResult& result);
void ScanDevices(const std::string& localIp, const std::string& targetSpec, DeviceSearchMode searchMode = DeviceSearchMode::Full);
void ScanDevices(DeviceSearchMode searchMode = DeviceSearchMode::Full);
void StartScan(HWND hwnd);
std::vector<Device>& GetDevices();
