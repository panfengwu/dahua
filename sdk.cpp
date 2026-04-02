#include "sdk.h"
#include "sdk.h"
#include "dhnetsdk.h"
#include "log.h"

#include <string>

namespace
{
    void EnsureSdkLogDirectory()
    {
        const std::string sdkLogDir = GetAppPath("sdk_log");
        const DWORD attributes = GetFileAttributesA(sdkLogDir.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            CreateDirectoryA(sdkLogDir.c_str(), NULL);
        }
    }

    void OpenSdkLog()
    {
        EnsureSdkLogDirectory();

        LOG_SET_PRINT_INFO logInfo{};
        logInfo.dwSize = sizeof(logInfo);
        logInfo.bSetFilePath = TRUE;
        const std::string sdkLogPath = GetAppPath("sdk_log\\netsdk.log");
        strcpy_s(logInfo.szLogFilePath, sdkLogPath.c_str());
        logInfo.bSetFileSize = TRUE;
        logInfo.nFileSize = 10240;
        logInfo.bSetFileNum = TRUE;
        logInfo.nFileNum = 10;
        logInfo.bSetPrintStrategy = TRUE;
        logInfo.nPrintStrategy = 0;

        if (CLIENT_LogOpen(&logInfo))
        {
            const std::string message = "NetSDK log opened: " + sdkLogPath;
            Log(message.c_str());
            return;
        }

        char buffer[256]{};
        sprintf_s(buffer, "CLIENT_LogOpen failed, error: 0x%08X", CLIENT_GetLastError());
        Log(buffer);
    }

    void CALLBACK OnDisconnect(LLONG, char* pchDVRIP, LONG, LDWORD)
    {
        if (pchDVRIP)
        {
            char buffer[256]{};
            sprintf_s(buffer, "device disconnected: %s", pchDVRIP);
            Log(buffer);
        }
        else
        {
            Log("device disconnected");
        }
    }

    void CALLBACK OnReconnect(LLONG, char* pchDVRIP, LONG, LDWORD)
    {
        if (pchDVRIP)
        {
            char buffer[256]{};
            sprintf_s(buffer, "device reconnected: %s", pchDVRIP);
            Log(buffer);
        }
        else
        {
            Log("device reconnected");
        }
    }
}

void InitSDK()
{
    if (!CLIENT_Init(OnDisconnect, 0))
    {
        MessageBoxA(NULL, "CLIENT_Init failed", "Dahua SDK", MB_ICONERROR);
        return;
    }

    OpenSdkLog();
    CLIENT_SetAutoReconnect(OnReconnect, 0);
}

void CleanupSDK()
{
    CLIENT_LogClose();
    CLIENT_Cleanup();
}