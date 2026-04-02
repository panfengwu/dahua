#include "device.h"
#include "device.h"
#include "log.h"
#include "dhnetsdk.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iphlpapi.h>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "Iphlpapi.lib")

namespace
{
    struct LocalAdapterInfo
    {
        std::string ip;
        std::string subnetMask;
    };

    struct ScanContext
    {
        std::mutex mutex;
        std::vector<Device> devices;
        std::vector<std::string> localAdapterIps;
        std::vector<std::string> searchLocalIps;
        std::string searchCallbackLocalIp;
        bool acceptingCallbacks = true;
    };

    std::vector<Device> g_list;
    std::vector<std::string> g_localAdapterIps;
    std::vector<std::string> g_searchLocalIps;
    std::shared_ptr<ScanContext> g_activeScanContext;
    std::mutex g_activeScanContextMutex;

    std::shared_ptr<ScanContext> GetActiveScanContext()
    {
        std::lock_guard<std::mutex> lock(g_activeScanContextMutex);
        return g_activeScanContext;
    }

    void SetActiveScanContext(const std::shared_ptr<ScanContext>& context)
    {
        std::lock_guard<std::mutex> lock(g_activeScanContextMutex);
        g_activeScanContext = context;
    }

    void ClearActiveScanContext(const std::shared_ptr<ScanContext>& context)
    {
        std::lock_guard<std::mutex> lock(g_activeScanContextMutex);
        if (g_activeScanContext == context)
        {
            g_activeScanContext.reset();
        }
    }

    std::vector<std::string> SplitTokens(const std::string& text)
    {
        std::vector<std::string> tokens;
        std::string current;

        for (char ch : text)
        {
            if (ch == ',' || ch == ';' || ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t')
            {
                if (!current.empty())
                {
                    tokens.push_back(current);
                    current.clear();
                }
            }
            else
            {
                current.push_back(ch);
            }
        }

        if (!current.empty())
        {
            tokens.push_back(current);
        }

        return tokens;
    }

    bool TryParseIPv4(const std::string& text, uint32_t& value)
    {
        unsigned int a = 0;
        unsigned int b = 0;
        unsigned int c = 0;
        unsigned int d = 0;
        if (sscanf_s(text.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
        {
            return false;
        }

        if (a > 255 || b > 255 || c > 255 || d > 255)
        {
            return false;
        }

        value = (a << 24) | (b << 16) | (c << 8) | d;
        return true;
    }

    std::string IPv4ToString(uint32_t value)
    {
        char buffer[32]{};
        sprintf_s(buffer,
            "%u.%u.%u.%u",
            (value >> 24) & 0xFF,
            (value >> 16) & 0xFF,
            (value >> 8) & 0xFF,
            value & 0xFF);
        return buffer;
    }

    void AppendIpIfMissing(std::vector<std::string>& ips, const std::string& ip)
    {
        if (std::find(ips.begin(), ips.end(), ip) == ips.end())
        {
            ips.push_back(ip);
        }
    }

    std::vector<std::string> BuildAutomaticTargets(const std::vector<LocalAdapterInfo>& adapters, const std::string* preferredLocalIp)
    {
        std::vector<std::string> result;

        for (const LocalAdapterInfo& adapter : adapters)
        {
            if (preferredLocalIp != nullptr && adapter.ip != *preferredLocalIp)
            {
                continue;
            }

            uint32_t localIpValue = 0;
            uint32_t subnetMaskValue = 0;
            if (!TryParseIPv4(adapter.ip, localIpValue) || !TryParseIPv4(adapter.subnetMask, subnetMaskValue))
            {
                continue;
            }

            const uint32_t network = localIpValue & subnetMaskValue;
            const uint32_t broadcast = network | ~subnetMaskValue;
            uint32_t start = network;
            uint32_t end = broadcast;
            const uint64_t addressCount = static_cast<uint64_t>(broadcast) - network + 1;
            if (addressCount > 2)
            {
                ++start;
                --end;
            }

            if (start > end)
            {
                AppendIpIfMissing(result, adapter.ip);
                continue;
            }

            const uint32_t maxCount = static_cast<uint32_t>(std::min<uint64_t>(static_cast<uint64_t>(end) - start + 1, 256ull));
            for (uint32_t i = 0; i < maxCount; ++i)
            {
                AppendIpIfMissing(result, IPv4ToString(start + i));
            }
        }

        return result;
    }

    std::vector<std::string> ExpandTargetIPs(const std::string& targetSpec)
    {
        std::vector<std::string> result;

        for (const std::string& token : SplitTokens(targetSpec))
        {
            const size_t slashPos = token.find('/');
            if (slashPos != std::string::npos)
            {
                uint32_t network = 0;
                uint32_t prefix = 0;
                if (!TryParseIPv4(token.substr(0, slashPos), network) || sscanf_s(token.substr(slashPos + 1).c_str(), "%u", &prefix) != 1 || prefix > 32)
                {
                    continue;
                }

                const uint32_t mask = prefix == 0 ? 0u : 0xFFFFFFFFu << (32 - prefix);
                const uint32_t start = network & mask;
                const uint32_t hostCount = prefix == 32 ? 1u : (prefix == 31 ? 2u : (1u << (32 - prefix)));
                const uint32_t maxCount = std::min<uint32_t>(hostCount, 256u);
                for (uint32_t i = 0; i < maxCount; ++i)
                {
                    AppendIpIfMissing(result, IPv4ToString(start + i));
                }
                continue;
            }

            const size_t dashPos = token.find('-');
            if (dashPos != std::string::npos)
            {
                uint32_t startIp = 0;
                uint32_t endIp = 0;
                if (!TryParseIPv4(token.substr(0, dashPos), startIp) || !TryParseIPv4(token.substr(dashPos + 1), endIp))
                {
                    continue;
                }

                if (startIp > endIp)
                {
                    std::swap(startIp, endIp);
                }

                const uint32_t maxCount = std::min<uint32_t>(endIp - startIp + 1, 256u);
                for (uint32_t i = 0; i < maxCount; ++i)
                {
                    AppendIpIfMissing(result, IPv4ToString(startIp + i));
                }
                continue;
            }

            uint32_t singleIp = 0;
            if (TryParseIPv4(token, singleIp))
            {
                AppendIpIfMissing(result, IPv4ToString(singleIp));
            }
        }

        return result;
    }

    void CALLBACK OnSearchDevice(DEVICE_NET_INFO_EX* pDevNetInfo, void*);
    void CALLBACK OnSearchDeviceEx(LLONG, DEVICE_NET_INFO_EX2* pDevNetInfo, void*);

    std::vector<LocalAdapterInfo> GetLocalIPv4AdapterInfos()
    {
        std::vector<LocalAdapterInfo> adapters;

        ULONG bufferSize = 0;
        DWORD result = GetAdaptersInfo(nullptr, &bufferSize);
        if (result != ERROR_BUFFER_OVERFLOW)
        {
            return adapters;
        }

        std::vector<BYTE> buffer(bufferSize);
        IP_ADAPTER_INFO* adapterInfo = reinterpret_cast<IP_ADAPTER_INFO*>(buffer.data());
        result = GetAdaptersInfo(adapterInfo, &bufferSize);

        if (result != NO_ERROR)
        {
            return adapters;
        }

        for (IP_ADAPTER_INFO* adapter = adapterInfo; adapter != nullptr; adapter = adapter->Next)
        {
            if (adapter->Type == MIB_IF_TYPE_LOOPBACK)
            {
                continue;
            }

            for (IP_ADDR_STRING* ipAddress = &adapter->IpAddressList; ipAddress != nullptr; ipAddress = ipAddress->Next)
            {
                const char* ip = ipAddress->IpAddress.String;
                if (ip == nullptr || ip[0] == '\0')
                {
                    continue;
                }

                if (std::string(ip) == "0.0.0.0" || std::string(ip) == "127.0.0.1")
                {
                    continue;
                }

                const char* subnetMask = ipAddress->IpMask.String;
                const auto duplicateIt = std::find_if(adapters.begin(), adapters.end(),
                    [ip](const LocalAdapterInfo& adapterInfo)
                    {
                        return adapterInfo.ip == ip;
                    });

                if (duplicateIt == adapters.end())
                {
                    adapters.push_back({ ip, subnetMask == nullptr ? std::string() : std::string(subnetMask) });
                }
            }
        }

        return adapters;
    }

    std::vector<std::string> GetLocalIPv4Addresses()
    {
        std::vector<std::string> addresses;

        for (const LocalAdapterInfo& adapter : GetLocalIPv4AdapterInfos())
        {
            AppendIpIfMissing(addresses, adapter.ip);
        }

        return addresses;
    }

    void RunDiscoverySearch(const char* localIp)
    {
        char localIpBuffer[64]{};
        NET_IN_STARTSERACH_DEVICE input{};
        input.dwSize = sizeof(input);
        input.cbSearchDevices = OnSearchDeviceEx;
        input.emSendType = EM_SEND_SEARCH_TYPE_MULTICAST_AND_BROADCAST;

        if (localIp != nullptr && localIp[0] != '\0')
        {
            strcpy_s(localIpBuffer, localIp);
            strcpy_s(input.szLocalIp, localIpBuffer);
        }

        NET_OUT_STARTSERACH_DEVICE output{};
        output.dwSize = sizeof(output);

        LLONG searchHandle = CLIENT_StartSearchDevicesEx(&input, &output);
        if (searchHandle == 0)
        {
            return;
        }

        Sleep(2000);
        CLIENT_StopSearchDevices(searchHandle);
    }

    void RunTargetSearch(const std::vector<std::string>& targets, const char* localIp)
    {
        char localIpBuffer[64]{};
        char* sdkLocalIp = nullptr;
        if (localIp != nullptr && localIp[0] != '\0')
        {
            strcpy_s(localIpBuffer, localIp);
            sdkLocalIp = localIpBuffer;
        }

        if (g_activeScanContext != nullptr)
        {
            g_activeScanContext->searchCallbackLocalIp = sdkLocalIp == nullptr ? std::string() : std::string(sdkLocalIp);
        }

        for (size_t offset = 0; offset < targets.size(); offset += DH_MAX_SAERCH_IP_NUM)
        {
            DEVICE_IP_SEARCH_INFO searchInfo{};
            searchInfo.dwSize = sizeof(searchInfo);

            const size_t batchCount = std::min<size_t>(DH_MAX_SAERCH_IP_NUM, targets.size() - offset);
            searchInfo.nIpNum = static_cast<int>(batchCount);
            for (size_t i = 0; i < batchCount; ++i)
            {
                strcpy_s(searchInfo.szIP[i], targets[offset + i].c_str());
            }

            CLIENT_SearchDevicesByIPs(&searchInfo, OnSearchDevice, 0, sdkLocalIp, 3000);
        }

        if (g_activeScanContext != nullptr)
        {
            g_activeScanContext->searchCallbackLocalIp.clear();
        }
    }

    std::string GetDeviceStatus(const DEVICE_NET_INFO_EX* info)
    {
        if (info == nullptr)
        {
            return "Unknown";
        }

        const BYTE initStatus = info->byInitStatus & 0x03;
        if (initStatus == 1)
        {
            return "Uninitialized";
        }
        if (initStatus == 2)
        {
            return "Initialized";
        }

        return "Online";
    }

    std::string GetDeviceModel(const DEVICE_NET_INFO_EX* info)
    {
        if (info == nullptr)
        {
            return std::string();
        }

        if (info->szNewDetailType[0] != '\0')
        {
            return info->szNewDetailType;
        }

        if (info->szDetailType[0] != '\0')
        {
            return info->szDetailType;
        }

        if (info->szDeviceType[0] != '\0')
        {
            return info->szDeviceType;
        }

        if (info->szDevName[0] != '\0')
        {
            return info->szDevName;
        }

        return std::string();
    }

    void LogInvalidSearchDevice(const DEVICE_NET_INFO_EX* info)
    {
        if (info == nullptr)
        {
            Log("OnSearchDevice: null device info");
            return;
        }

        char buffer[1024]{};
        sprintf_s(buffer,
            "OnSearchDevice dropped invalid IPv4: IP='%s', Serial='%s', NewDetailType='%s', DetailType='%s', DeviceType='%s', DevName='%s', Submask='%s', Gateway='%s'",
            info->szIP,
            info->szSerialNo,
            info->szNewDetailType,
            info->szDetailType,
            info->szDeviceType,
            info->szDevName,
            info->szSubmask,
            info->szGateway);
        Log(buffer);
    }

    void LogInvalidSearchDeviceEx(const DEVICE_NET_INFO_EX2* info)
    {
        if (info == nullptr)
        {
            Log("OnSearchDeviceEx: null device info");
            return;
        }

        char buffer[1200]{};
        sprintf_s(buffer,
            "OnSearchDeviceEx dropped invalid IPv4: IP='%s', LocalIP='%s', Serial='%s', NewDetailType='%s', DetailType='%s', DeviceType='%s', DevName='%s', Submask='%s', Gateway='%s'",
            info->stuDevInfo.szIP,
            info->szLocalIP,
            info->stuDevInfo.szSerialNo,
            info->stuDevInfo.szNewDetailType,
            info->stuDevInfo.szDetailType,
            info->stuDevInfo.szDeviceType,
            info->stuDevInfo.szDevName,
            info->stuDevInfo.szSubmask,
            info->stuDevInfo.szGateway);
        Log(buffer);
    }

    void UpsertDevice(ScanContext& context,
        const DEVICE_NET_INFO_EX* info,
        const std::string& searchLocalIp,
        const DEVICE_NET_INFO_EX2* searchInfo)
    {
        if (info == nullptr || info->szIP[0] == '\0')
        {
            return;
        }

        uint32_t ipValue = 0;
        if (!TryParseIPv4(info->szIP, ipValue))
        {
            LogInvalidSearchDevice(info);
            return;
        }

        auto it = std::find_if(context.devices.begin(), context.devices.end(),
            [info](const Device& device)
            {
                return device.ip == info->szIP;
            });

        if (it == context.devices.end())
        {
            DEVICE_NET_INFO_EX2 emptySearchInfo{};
            context.devices.push_back({
                info->szIP,
                info->szMac,
                info->szUserName,
                searchLocalIp,
                info->szSubmask,
                info->szGateway,
                info->szSerialNo,
                GetDeviceModel(info),
                GetDeviceStatus(info),
                info->byInitStatus,
                info->byPwdResetWay,
                info->byPwdFindVersion,
                info->byAbroadInfo,
                searchInfo != nullptr,
                searchInfo == nullptr ? emptySearchInfo : *searchInfo
            });
            return;
        }

        if (!searchLocalIp.empty())
        {
            it->searchLocalIp = searchLocalIp;
        }

        it->mac = info->szMac;
        it->userName = info->szUserName;
        it->subnetMask = info->szSubmask;
        it->gateway = info->szGateway;
        it->serialNumber = info->szSerialNo;
        it->model = GetDeviceModel(info);
        it->status = GetDeviceStatus(info);
        it->initStatus = info->byInitStatus;
        it->pwdResetWay = info->byPwdResetWay;
        it->pwdFindVersion = info->byPwdFindVersion;
        it->abroadInfo = info->byAbroadInfo;

        if (searchInfo != nullptr)
        {
            it->hasSearchInfo = true;
            it->searchInfo = *searchInfo;
        }
    }

    void CALLBACK OnSearchDevice(DEVICE_NET_INFO_EX* pDevNetInfo, void*)
    {
        const auto context = GetActiveScanContext();
        if (!context)
        {
            return;
        }

        std::lock_guard<std::mutex> lock(context->mutex);
        if (!context->acceptingCallbacks)
        {
            return;
        }

        UpsertDevice(*context, pDevNetInfo, context->searchCallbackLocalIp, nullptr);
    }

    void CALLBACK OnSearchDeviceEx(LLONG, DEVICE_NET_INFO_EX2* pDevNetInfo, void*)
    {
        if (pDevNetInfo == nullptr)
        {
            return;
        }

        uint32_t ipValue = 0;
        if (!TryParseIPv4(pDevNetInfo->stuDevInfo.szIP, ipValue))
        {
            LogInvalidSearchDeviceEx(pDevNetInfo);
            return;
        }

        const auto context = GetActiveScanContext();
        if (!context)
        {
            return;
        }

        std::lock_guard<std::mutex> lock(context->mutex);
        if (!context->acceptingCallbacks)
        {
            return;
        }

        UpsertDevice(*context, &pDevNetInfo->stuDevInfo, pDevNetInfo->szLocalIP, pDevNetInfo);
    }

    DeviceScanResult DoScanDevices(const std::string& localIp, const std::string& targetSpec, DeviceSearchMode searchMode)
    {
        const auto context = std::make_shared<ScanContext>();
        SetActiveScanContext(context);

        const std::vector<LocalAdapterInfo> localAdapters = GetLocalIPv4AdapterInfos();
        for (const LocalAdapterInfo& adapter : localAdapters)
        {
            AppendIpIfMissing(context->localAdapterIps, adapter.ip);
        }

        NET_DEVICE_SEARCH_PARAM searchParam{};
        searchParam.dwSize = sizeof(searchParam);
        searchParam.bUseDefault = TRUE;
        CLIENT_SetDeviceSearchParam(&searchParam);

        const std::vector<std::string> targetIps = ExpandTargetIPs(targetSpec);
        const bool enableIpFallback = searchMode == DeviceSearchMode::Full;

        if (!localIp.empty() && localIp != "Auto")
        {
            context->searchLocalIps.push_back(localIp);
            if (targetIps.empty())
            {
                RunDiscoverySearch(localIp.c_str());

                bool shouldFallback = false;
                {
                    std::lock_guard<std::mutex> lock(context->mutex);
                    shouldFallback = enableIpFallback && context->devices.empty();
                }

                if (shouldFallback)
                {
                    const std::vector<std::string> automaticTargets = BuildAutomaticTargets(localAdapters, &localIp);
                    if (!automaticTargets.empty())
                    {
                        RunTargetSearch(automaticTargets, localIp.c_str());
                    }
                }
            }
            else
            {
                RunTargetSearch(targetIps, localIp.c_str());
            }
        }
        else if (context->localAdapterIps.empty())
        {
            context->searchLocalIps.push_back("Auto");
            if (targetIps.empty())
            {
                RunDiscoverySearch(nullptr);

                bool shouldFallback = false;
                {
                    std::lock_guard<std::mutex> lock(context->mutex);
                    shouldFallback = enableIpFallback && context->devices.empty();
                }

                if (shouldFallback)
                {
                    const std::vector<std::string> automaticTargets = BuildAutomaticTargets(localAdapters, nullptr);
                    if (!automaticTargets.empty())
                    {
                        RunTargetSearch(automaticTargets, nullptr);
                    }
                }
            }
            else
            {
                RunTargetSearch(targetIps, nullptr);
            }
        }
        else
        {
            for (const std::string& adapterIp : context->localAdapterIps)
            {
                context->searchLocalIps.push_back(adapterIp);
                if (targetIps.empty())
                {
                    RunDiscoverySearch(adapterIp.c_str());

                    bool shouldFallback = false;
                    {
                        std::lock_guard<std::mutex> lock(context->mutex);
                        shouldFallback = enableIpFallback && context->devices.empty();
                    }

                    if (shouldFallback)
                    {
                        const std::vector<std::string> automaticTargets = BuildAutomaticTargets(localAdapters, &adapterIp);
                        if (!automaticTargets.empty())
                        {
                            RunTargetSearch(automaticTargets, adapterIp.c_str());
                        }
                    }
                }
                else
                {
                    RunTargetSearch(targetIps, adapterIp.c_str());
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(context->mutex);
            context->acceptingCallbacks = false;
            context->searchCallbackLocalIp.clear();
        }

        ClearActiveScanContext(context);

        std::lock_guard<std::mutex> lock(context->mutex);
        return { std::move(context->devices), std::move(context->localAdapterIps), std::move(context->searchLocalIps) };
    }

    void ScanThread(HWND hwnd)
    {
        CommitScanDevices(DoScanDevices(std::string(), std::string(), DeviceSearchMode::Full));

        PostMessage(hwnd, WM_USER + 1, 0, 0);
    }
}

const std::vector<std::string>& GetLocalAdapterIPs()
{
    g_localAdapterIps = GetLocalIPv4Addresses();
    return g_localAdapterIps;
}

const std::vector<std::string>& GetSearchLocalIPs()
{
    return g_searchLocalIps;
}

DeviceScanResult PerformScanDevices(const std::string& localIp, const std::string& targetSpec, DeviceSearchMode searchMode)
{
    return DoScanDevices(localIp, targetSpec, searchMode);
}

void CommitScanDevices(const DeviceScanResult& result)
{
    g_list = result.devices;
    g_localAdapterIps = result.localAdapterIps;
    g_searchLocalIps = result.searchLocalIps;
}

void ScanDevices(const std::string& localIp, const std::string& targetSpec, DeviceSearchMode searchMode)
{
    CommitScanDevices(PerformScanDevices(localIp, targetSpec, searchMode));
}

void ScanDevices(DeviceSearchMode searchMode)
{
    CommitScanDevices(PerformScanDevices(std::string(), std::string(), searchMode));
}

void StartScan(HWND hwnd)
{
    std::thread(ScanThread, hwnd).detach();
}

std::vector<Device>& GetDevices()
{
    return g_list;
}