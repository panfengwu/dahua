#include "player.h"
#include "dhnetsdk.h"
#include "dhconfigsdk.h"
#include "log.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
    HWND g_hwnd = NULL;
    LLONG g_login = 0;
    LLONG g_play = 0;

    struct SdkErrorInfo
    {
        DWORD code;
        const char* symbol;
        const char* description;
    };

    static const SdkErrorInfo kSdkErrorInfos[] =
    {
#include "sdk_error_map.inc"
        { 0x90002002, "DEVICE_OR_CLOUD_PARAM_ERROR", "设备或云端返回参数异常" },
    };

    void StopCurrentPlay()
    {
        if (g_play != 0)
        {
            CLIENT_StopRealPlayEx(g_play);
            g_play = 0;
        }

        if (g_login != 0)
        {
            CLIENT_Logout(g_login);
            g_login = 0;
        }
    }

    const SdkErrorInfo* FindSdkErrorInfo(DWORD errorCode)
    {
        for (const SdkErrorInfo& info : kSdkErrorInfos)
        {
            if (info.code == errorCode)
            {
                return &info;
            }
        }

        return nullptr;
    }

    std::string FormatSdkErrorMessage(const char* action, DWORD errorCode)
    {
        char buffer[512]{};
        const SdkErrorInfo* info = FindSdkErrorInfo(errorCode);
        if (info != nullptr && info->description != nullptr && info->description[0] != '\0')
        {
            sprintf_s(
                buffer,
                "%s失败：%s [%s] (0x%08X)",
                action != nullptr ? action : "操作",
                info->description,
                info->symbol != nullptr ? info->symbol : "UNKNOWN",
                errorCode);
        }
        else
        {
            sprintf_s(
                buffer,
                "%s失败：未知错误 (0x%08X)",
                action != nullptr ? action : "操作",
                errorCode);
        }
        return buffer;
    }

    void LogResetPwdRequest(
        const char* stage,
        const char* mac,
        const char* user,
        const char* localIp,
        int initStatus,
        int pwdResetWay,
        const char* contact,
        const char* securityCode,
        const char* newPwd)
    {
        char buffer[1024]{};
        sprintf_s(
            buffer,
            "[%s] mac=%s, user=%s, localIp=%s, initStatus=%d, pwdResetWay=%d, contact=%s, securityLen=%zu, newPwdLen=%zu",
            stage != nullptr ? stage : "resetpwd",
            mac != nullptr ? mac : "",
            user != nullptr ? user : "",
            localIp != nullptr ? localIp : "",
            initStatus,
            pwdResetWay,
            contact != nullptr ? contact : "",
            securityCode != nullptr ? strlen(securityCode) : 0,
            newPwd != nullptr ? strlen(newPwd) : 0);
        Log(buffer);
    }

    void LogResetPwdDescriptionResultByIp(
        const char* stage,
        const NET_OUT_DESCRIPTION_FOR_RESET_PWD_BYIP& output)
    {
        char buffer[1024]{};
        sprintf_s(
            buffer,
            "[%s-result] cellPhone=%s, mail=%s, qrCodeLen=%u, qrCodeLenRet=%u",
            stage != nullptr ? stage : "GetDescriptionForResetPwdByIP",
            output.szCellPhone,
            output.szMailAddr,
            output.nQrCodeLen,
            output.nQrCodeLenRet);
        Log(buffer);
    }

    void LogResetPwdDeviceContext(
        const char* stage,
        const char* ip,
        const char* mac,
        const char* user,
        const char* localIp,
        int actualInitStatus,
        int requestInitStatus,
        int pwdResetWay,
        int pwdFindVersion,
        int abroadInfo)
    {
        char buffer[1024]{};
        sprintf_s(
            buffer,
            "[%s-context] ip=%s, mac=%s, user=%s, localIp=%s, actualInitStatus=%d, requestInitStatus=%d, pwdResetWay=%d, pwdFindVersion=%d, abroadInfo=%d",
            stage != nullptr ? stage : "GetDescriptionForResetPwd",
            ip != nullptr ? ip : "",
            mac != nullptr ? mac : "",
            user != nullptr ? user : "",
            localIp != nullptr ? localIp : "",
            actualInitStatus,
            requestInitStatus,
            pwdResetWay,
            pwdFindVersion,
            abroadInfo);
        Log(buffer);
    }

    void LogResetPwdDescriptionResult(
        const char* stage,
        const NET_OUT_DESCRIPTION_FOR_RESET_PWD& output)
    {
        char buffer[1024]{};
        sprintf_s(
            buffer,
            "[%s-result] cellPhone=%s, mail=%s, qrCodeLen=%u, qrCodeLenRet=%u",
            stage != nullptr ? stage : "GetDescriptionForResetPwd",
            output.szCellPhone,
            output.szMailAddr,
            output.nQrCodeLen,
            output.nQrCodeLenRet);
        Log(buffer);
    }

    LLONG LoginForDeviceOperation(const char* ip, unsigned short port, const char* user, const char* password, std::string& errorMessage)
    {
        errorMessage.clear();

        NET_DEVICEINFO_Ex deviceInfo{};
        int error = 0;
        LLONG loginId = CLIENT_LoginEx2(ip, port, user, password, EM_LOGIN_SPEC_CAP_TCP, NULL, &deviceInfo, &error);
        if (loginId == 0)
        {
            char buffer[256]{};
            sprintf_s(buffer, "login failed, error: 0x%08X", CLIENT_GetLastError());
            errorMessage = buffer;
            Log(errorMessage.c_str());
        }

        return loginId;
    }

    bool TryGetResetPasswordDescriptionByStandard(
        const char* localIp,
        const char* user,
        const char* mac,
        unsigned char initStatus,
        ResetPasswordDescription& description,
        std::string& errorMessage)
    {
        NET_IN_DESCRIPTION_FOR_RESET_PWD input{};
        input.dwSize = sizeof(input);
        input.byInitStatus = initStatus;
        strcpy_s(input.szUserName, user);
        if (mac != nullptr && mac[0] != '\0')
        {
            strcpy_s(input.szMac, mac);
        }

        std::vector<char> qrCodeBuffer(4096, 0);

        NET_OUT_DESCRIPTION_FOR_RESET_PWD output{};
        output.dwSize = sizeof(output);
        output.pQrCode = qrCodeBuffer.data();
        output.nQrCodeLen = static_cast<unsigned int>(qrCodeBuffer.size());

        LogResetPwdRequest("GetDescriptionForResetPwd", input.szMac, input.szUserName, localIp, input.byInitStatus, -1, nullptr, nullptr, nullptr);

        if (!CLIENT_GetDescriptionForResetPwd(&input, &output, 5000, const_cast<char*>(localIp)))
        {
            char buffer[256]{};
            sprintf_s(buffer, "get reset password description failed, error: 0x%08X", CLIENT_GetLastError());
            errorMessage = buffer;
            Log(errorMessage.c_str());
            return false;
        }

        description.cellPhone = output.szCellPhone;
        description.mailAddress = output.szMailAddr;
    LogResetPwdDescriptionResult("GetDescriptionForResetPwd", output);
        if (output.nQrCodeLenRet > 0)
        {
            const unsigned int qrLen = min(output.nQrCodeLenRet, output.nQrCodeLen);
            description.qrCode.assign(qrCodeBuffer.begin(), qrCodeBuffer.begin() + qrLen);
        }

        Log("get reset password description succeeded");
        return true;
    }

    bool TryGetResetPasswordDescriptionByIp(
        const char* ip,
        const char* localIp,
        const char* user,
        const char* mac,
        unsigned char initStatus,
        ResetPasswordDescription& description,
        std::string& errorMessage)
    {
        NET_IN_DESCRIPTION_FOR_RESET_PWD_BYIP input{};
        input.dwSize = sizeof(input);
        input.byInitStatus = initStatus;
        strcpy_s(input.szDeviceIP, ip);
        strcpy_s(input.szUserName, user);
        if (mac != nullptr && mac[0] != '\0')
        {
            strcpy_s(input.szMac, mac);
        }
        if (localIp != nullptr && localIp[0] != '\0')
        {
            strcpy_s(input.szLocalIP, localIp);
        }

        std::vector<char> qrCodeBuffer(4096, 0);

        NET_OUT_DESCRIPTION_FOR_RESET_PWD_BYIP output{};
        output.dwSize = sizeof(output);
        output.pQrCode = qrCodeBuffer.data();
        output.nQrCodeLen = static_cast<unsigned int>(qrCodeBuffer.size());

        LogResetPwdRequest("GetDescriptionForResetPwdByIP", input.szMac, input.szUserName, input.szLocalIP, input.byInitStatus, -1, nullptr, nullptr, nullptr);

        if (!CLIENT_GetDescriptionForResetPwdByIP(&input, &output, 5000))
        {
            char buffer[256]{};
            sprintf_s(buffer, "get reset password description by ip failed, error: 0x%08X", CLIENT_GetLastError());
            errorMessage = buffer;
            Log(errorMessage.c_str());
            return false;
        }

        description.cellPhone = output.szCellPhone;
        description.mailAddress = output.szMailAddr;
        if (output.nQrCodeLenRet > 0)
        {
            const unsigned int qrLen = min(output.nQrCodeLenRet, output.nQrCodeLen);
            description.qrCode.assign(qrCodeBuffer.begin(), qrCodeBuffer.begin() + qrLen);
        }

        Log("get reset password description by ip succeeded");
        return true;
    }

    bool TryResetPasswordByStandard(
        const char* localIp,
        const char* user,
        const char* mac,
        unsigned char initStatus,
        unsigned char pwdResetWay,
        const char* newPwd,
        const char* securityCode,
        const char* contact,
        bool setContact,
        std::string& errorMessage)
    {
        (void)localIp;
        (void)pwdResetWay;
        (void)contact;
        (void)setContact;

        NET_IN_RESET_PWD input{};
        input.dwSize = sizeof(input);
        input.byInitStaus = initStatus;
        strcpy_s(input.szUserName, user);
        strcpy_s(input.szPwd, newPwd);
        strcpy_s(input.szSecurity, securityCode);
        if (mac != nullptr && mac[0] != '\0')
        {
            strcpy_s(input.szMac, mac);
        }

        NET_OUT_RESET_PWD output{};
        output.dwSize = sizeof(output);

        LogResetPwdRequest("ResetPwd", input.szMac, input.szUserName, "", input.byInitStaus, 0, "", input.szSecurity, input.szPwd);

        if (!CLIENT_ResetPwd(&input, &output, 5000, NULL))
        {
            char buffer[256]{};
            sprintf_s(buffer, "reset password failed, error: 0x%08X", CLIENT_GetLastError());
            errorMessage = buffer;
            Log(errorMessage.c_str());
            return false;
        }

        Log("reset password succeeded");
        return true;
    }

    bool TryResetPasswordByIp(
        const char* ip,
        const char* localIp,
        const char* user,
        const char* mac,
        unsigned char initStatus,
        unsigned char pwdResetWay,
        const char* newPwd,
        const char* securityCode,
        const char* contact,
        bool setContact,
        std::string& errorMessage)
    {
        NET_IN_RESET_PWD_BYIP input{};
        input.dwSize = sizeof(input);
        input.byInitStaus = initStatus;
        input.byPwdResetWay = pwdResetWay;
        strcpy_s(input.szDeviceIP, ip);
        strcpy_s(input.szUserName, user);
        strcpy_s(input.szPwd, newPwd);
        strcpy_s(input.szSecurity, securityCode);
        if (mac != nullptr && mac[0] != '\0')
        {
            strcpy_s(input.szMac, mac);
        }
        if (contact != nullptr && contact[0] != '\0')
        {
            strcpy_s(input.szContact, contact);
        }
        if (localIp != nullptr && localIp[0] != '\0')
        {
            strcpy_s(input.szLocalIP, localIp);
        }
        input.bSetContact = setContact ? TRUE : FALSE;
        input.bUpdateRemote = FALSE;

        NET_OUT_RESET_PWD_BYIP output{};
        output.dwSize = sizeof(output);

        LogResetPwdRequest("ResetPwdByIP", input.szMac, input.szUserName, input.szLocalIP, input.byInitStaus, input.byPwdResetWay, input.szContact, input.szSecurity, input.szPwd);

        if (!CLIENT_ResetPwdByIP(&input, &output, 5000))
        {
            char buffer[256]{};
            sprintf_s(buffer, "reset password by ip failed, error: 0x%08X", CLIENT_GetLastError());
            errorMessage = buffer;
            Log(errorMessage.c_str());
            return false;
        }

        Log("reset password by ip succeeded");
        return true;
    }
}

void InitPlayer(HWND hwnd)
{
    g_hwnd = hwnd;
}

void LoginAndPlay(const char* ip, unsigned short port, const char* user, const char* pwd, int channel)
{
    if (g_hwnd == NULL)
    {
        MessageBoxA(NULL, "play window not initialized", "Dahua SDK", MB_ICONERROR);
        return;
    }

    if (ip == NULL || ip[0] == '\0')
    {
        MessageBoxA(NULL, "IP is empty", "Dahua SDK", MB_ICONERROR);
        return;
    }

    StopCurrentPlay();

    NET_DEVICEINFO_Ex deviceInfo{};
    int error = 0;
    g_login = CLIENT_LoginEx2(ip, port, user, pwd, EM_LOGIN_SPEC_CAP_TCP, NULL, &deviceInfo, &error);
    if (g_login == 0)
    {
        const std::string message = FormatSdkErrorMessage("登录", CLIENT_GetLastError());
        Log(message.c_str());
        MessageBoxA(NULL, message.c_str(), "Dahua SDK", MB_ICONERROR);
        return;
    }

    g_play = CLIENT_RealPlayEx(g_login, channel, g_hwnd);
    if (g_play == 0)
    {
        const std::string message = FormatSdkErrorMessage("播放", CLIENT_GetLastError());
        Log(message.c_str());
        MessageBoxA(NULL, message.c_str(), "Dahua SDK", MB_ICONERROR);
        CLIENT_Logout(g_login);
        g_login = 0;
        return;
    }

    Log("login and real play succeeded");
}

bool QueryVideoSourceResolution(const char* ip, unsigned short port, const char* user, const char* password, int channel, int& width, int& height, std::string& errorMessage)
{
    width = 0;
    height = 0;
    errorMessage.clear();

    if (ip == NULL || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }

    if (user == NULL || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }

    LLONG loginId = LoginForDeviceOperation(ip, port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    char buffer[16 * 1024]{};
    int error = 0;
    const BOOL getConfigResult = CLIENT_GetNewDevConfig(loginId, const_cast<char*>(CFG_CMD_ENCODE), channel, buffer, sizeof(buffer), &error, 5000);
    if (!getConfigResult)
    {
        CLIENT_Logout(loginId);
        errorMessage = FormatSdkErrorMessage("获取编码配置", CLIENT_GetLastError());
        return false;
    }

    AV_CFG_Encode encodeInfo{};
    encodeInfo.nStructSize = sizeof(encodeInfo);
    HMODULE configModule = LoadLibraryA("dhconfigsdk.dll");
    if (configModule == NULL)
    {
        CLIENT_Logout(loginId);
        errorMessage = "load dhconfigsdk.dll failed";
        Log(errorMessage.c_str());
        return false;
    }

    using ClientParseDataFunc = BOOL (CALL_METHOD*)(char*, char*, LPVOID, DWORD, void*);
    const ClientParseDataFunc parseData = reinterpret_cast<ClientParseDataFunc>(GetProcAddress(configModule, "CLIENT_ParseData"));
    if (parseData == NULL)
    {
        FreeLibrary(configModule);
        CLIENT_Logout(loginId);
        errorMessage = "get CLIENT_ParseData failed";
        Log(errorMessage.c_str());
        return false;
    }

    if (!parseData(const_cast<char*>(CFG_CMD_ENCODE), buffer, &encodeInfo, sizeof(encodeInfo), NULL))
    {
        FreeLibrary(configModule);
        CLIENT_Logout(loginId);
        errorMessage = "parse encode config failed";
        Log(errorMessage.c_str());
        return false;
    }

    FreeLibrary(configModule);

    CLIENT_Logout(loginId);

    width = encodeInfo.stuMainFormat[0].nVideoWidth;
    height = encodeInfo.stuMainFormat[0].nVideoHeight;
    if (width <= 0 || height <= 0)
    {
        errorMessage = "invalid video source resolution";
        return false;
    }

    return true;
}

bool ControlCurrentPtz(int channel, unsigned int command, int speed, bool stop, std::string& errorMessage)
{
    return ControlCurrentPtzEx(channel, command, 0, speed, 0, stop, errorMessage);
}

bool ControlCurrentPtzEx(int channel, unsigned int command, int param1, int param2, int param3, bool stop, std::string& errorMessage)
{
    errorMessage.clear();

    if (g_login == 0)
    {
        errorMessage = "请先播放设备后再操作云台";
        return false;
    }

    if (!CLIENT_DHPTZControlEx2(g_login, channel, command, param1, param2, param3, stop ? TRUE : FALSE, NULL))
    {
        errorMessage = FormatSdkErrorMessage("云台控制", CLIENT_GetLastError());
        Log(errorMessage.c_str());
        return false;
    }

    return true;
}

bool ResetDevicePassword(const char* ip, const char* localIp, const char* user, const char* oldPwd, const char* newPwd, std::string& errorMessage)
{
    errorMessage.clear();

    if (ip == NULL || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }

    if (user == NULL || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }

    if (oldPwd == NULL || oldPwd[0] == '\0')
    {
        errorMessage = "current password is empty";
        return false;
    }

    if (newPwd == NULL || newPwd[0] == '\0')
    {
        errorMessage = "new password is empty";
        return false;
    }

    NET_IN_MODIFY_DEV_PASSWORD input{};
    input.dwSize = sizeof(input);
    input.emModifyType = EM_MODIFY_PASSWORD_TYPE_BY_UNICAST;
    input.emVerifyPasswdType = EM_VERIFY_PASSWORD_TYPE_PLAIN;
    strcpy_s(input.szDeviceIP, ip);
    strcpy_s(input.szUserName, user);
    strcpy_s(input.szOldPwd, oldPwd);
    strcpy_s(input.szNewPwd, newPwd);
    if (localIp != NULL && localIp[0] != '\0')
    {
        strcpy_s(input.szLocalIP, localIp);
    }

    NET_OUT_MODIFY_DEV_PASSWORD output{};
    output.dwSize = sizeof(output);

    if (!CLIENT_ModifyDevPassword(&input, &output, 5000))
    {
        errorMessage = FormatSdkErrorMessage("修改密码", CLIENT_GetLastError());
        if (output.nRemainModifyTimes >= 0)
        {
            errorMessage += ", remain tries: ";
            errorMessage += std::to_string(output.nRemainModifyTimes);
        }
        if (output.nRemainLockSeconds >= 0)
        {
            errorMessage += ", lock seconds: ";
            errorMessage += std::to_string(output.nRemainLockSeconds);
        }
        Log(errorMessage.c_str());
        return false;
    }

    Log("reset password succeeded");
    return true;
}

bool GetResetPasswordDescription(const char* ip, const char* localIp, const char* user, const char* mac, unsigned char initStatus, unsigned char pwdResetWay, unsigned char pwdFindVersion, unsigned char abroadInfo, ResetPasswordDescription& description, std::string& errorMessage)
{
    description = ResetPasswordDescription{};
    errorMessage.clear();

    if (ip == NULL || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }

    if (localIp == NULL || localIp[0] == '\0')
    {
        errorMessage = "local IP is empty";
        return false;
    }

    if (user == NULL || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }

    if (mac == NULL || mac[0] == '\0')
    {
        errorMessage = "mac is empty";
        return false;
    }

    NET_IN_DESCRIPTION_FOR_RESET_PWD input{};
    input.dwSize = sizeof(input);
    input.byInitStatus = 1;
    strcpy_s(input.szMac, mac);
    strcpy_s(input.szUserName, user);

    std::vector<char> qrCodeBuffer(1024, 0);

    NET_OUT_DESCRIPTION_FOR_RESET_PWD output{};
    output.dwSize = sizeof(output);
    output.pQrCode = qrCodeBuffer.data();
    output.nQrCodeLen = static_cast<unsigned int>(qrCodeBuffer.size());

    char localIpBuffer[64]{};
    strcpy_s(localIpBuffer, localIp);

    LogResetPwdDeviceContext("GetDescriptionForResetPwd", ip, input.szMac, input.szUserName, localIp, initStatus, input.byInitStatus, pwdResetWay, pwdFindVersion, abroadInfo);
    LogResetPwdRequest("GetDescriptionForResetPwd", input.szMac, input.szUserName, localIp, input.byInitStatus, -1, nullptr, nullptr, nullptr);

    if (!CLIENT_GetDescriptionForResetPwd(&input, &output, 5000, localIpBuffer))
    {
        errorMessage = FormatSdkErrorMessage("获取重置密码信息", CLIENT_GetLastError());
        Log(errorMessage.c_str());
        return false;
    }

    description.cellPhone = output.szCellPhone;
    description.mailAddress = output.szMailAddr;
    LogResetPwdDescriptionResult("GetDescriptionForResetPwd", output);
    if (output.nQrCodeLenRet > 0)
    {
        const unsigned int qrLen = min(output.nQrCodeLenRet, output.nQrCodeLen);
        description.qrCode.assign(qrCodeBuffer.begin(), qrCodeBuffer.begin() + qrLen);
    }

    Log("get reset password description succeeded");
    return true;
}

bool ResetDevicePasswordBySecurityCode(const char* ip, const char* localIp, const char* user, const char* mac, unsigned char initStatus, unsigned char pwdResetWay, unsigned char pwdFindVersion, const char* newPwd, const char* securityCode, const char* contact, bool setContact, std::string& errorMessage)
{
    errorMessage.clear();

    if (ip == NULL || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }

    if (localIp == NULL || localIp[0] == '\0')
    {
        errorMessage = "local IP is empty";
        return false;
    }

    if (user == NULL || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }

    if (newPwd == NULL || newPwd[0] == '\0')
    {
        errorMessage = "new password is empty";
        return false;
    }

    if (securityCode == NULL || securityCode[0] == '\0')
    {
        errorMessage = "security code is empty";
        return false;
    }

    if (mac == NULL || mac[0] == '\0')
    {
        errorMessage = "mac is empty";
        return false;
    }

    return TryResetPasswordByStandard(localIp, user, mac, initStatus, pwdResetWay, newPwd, securityCode, contact, setContact, errorMessage);
}

bool ModifyDeviceNetwork(const Device& device, const char* user, const char* password, const char* newIp, const char* subnetMask, const char* gateway, std::string& errorMessage)
{
    errorMessage.clear();

    if (device.ip.empty())
    {
        errorMessage = "device IP is empty";
        return false;
    }
    if (user == nullptr || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }
    if (password == nullptr || password[0] == '\0')
    {
        errorMessage = "password is empty";
        return false;
    }
    if (newIp == nullptr || newIp[0] == '\0')
    {
        errorMessage = "new IP is empty";
        return false;
    }
    if (subnetMask == nullptr || subnetMask[0] == '\0')
    {
        errorMessage = "subnet mask is empty";
        return false;
    }
    if (gateway == nullptr || gateway[0] == '\0')
    {
        errorMessage = "gateway is empty";
        return false;
    }

    DEVICE_NET_INFO_EX2 targetInfo{};
    if (device.hasSearchInfo)
    {
        targetInfo = device.searchInfo;
    }

    targetInfo.stuDevInfo.iIPVersion = 4;
    strcpy_s(targetInfo.stuDevInfo.szIP, newIp);
    strcpy_s(targetInfo.stuDevInfo.szSubmask, subnetMask);
    strcpy_s(targetInfo.stuDevInfo.szGateway, gateway);
    strcpy_s(targetInfo.stuDevInfo.szUserName, user);
    strcpy_s(targetInfo.stuDevInfo.szPassWord, password);

    NET_IN_MODIFY_IP input{};
    input.dwSize = sizeof(input);
    input.stuDevNetInfo = targetInfo;
    input.bModifyByTTLV = FALSE;

    NET_OUT_MODIFY_IP output{};
    output.dwSize = sizeof(output);

    if (CLIENT_ModifyDeviceEx(&input, &output, 5000))
    {
        Log("modify device ip succeeded");
        return true;
    }

    const std::string standardError = FormatSdkErrorMessage("修改IP", CLIENT_GetLastError());
    Log(standardError.c_str());

    NET_IN_MODIFY_IP_BYIP inputByIp{};
    inputByIp.dwSize = sizeof(inputByIp);
    inputByIp.stuDevNetInfo = targetInfo;
    inputByIp.bModifyByTTLV = FALSE;
    strcpy_s(inputByIp.szDeviceIP, device.ip.c_str());

    NET_OUT_MODIFY_IP_BYIP outputByIp{};
    outputByIp.dwSize = sizeof(outputByIp);

    if (CLIENT_ModifyDeviceByIP(&inputByIp, &outputByIp, 5000))
    {
        Log("modify device ip by ip succeeded");
        return true;
    }

    const std::string fallbackError = FormatSdkErrorMessage("按IP修改IP", CLIENT_GetLastError());
    Log(fallbackError.c_str());
    errorMessage = standardError + " | fallback: " + fallbackError;
    return false;
}

bool RestoreDeviceFactorySettings(const char* ip, unsigned short port, const char* user, const char* password, std::string& errorMessage)
{
    errorMessage.clear();

    if (ip == nullptr || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }
    if (user == nullptr || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }
    if (password == nullptr || password[0] == '\0')
    {
        errorMessage = "password is empty";
        return false;
    }

    LLONG loginId = LoginForDeviceOperation(ip, port == 0 ? 37777 : port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    auto buildErrorText = [](const char* action, DWORD code)
    {
        return FormatSdkErrorMessage(action, code);
    };

    auto isRestoreSuccessWithDisconnect = [](DWORD code)
    {
        return code == NET_NETWORK_ERROR || code == NET_LOGIN_ERROR_NETWORK || code == NET_LOGIN_ERROR_CONNECT;
    };

    std::vector<std::string> errors;

    NET_CTRL_RESTORE_DEFAULT restoreDefault{};
    restoreDefault.dwSize = sizeof(restoreDefault);
    static const char kEmptyCfgNames[] = "";
    restoreDefault.szCfgNames = kEmptyCfgNames;

    if (CLIENT_ControlDeviceEx(loginId, DH_CTRL_RESTOREDEFAULT_EX, &restoreDefault, nullptr, 5000))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings succeeded via ControlDeviceEx");
        return true;
    }

    const DWORD lastError = CLIENT_GetLastError();
    const std::string exBuffer = buildErrorText("恢复出厂设置", lastError);
    Log(exBuffer.c_str());
    errors.push_back(exBuffer);

    DWORD restoreMask = DH_RESTORE_ALL;
    if (CLIENT_ControlDevice(loginId, DH_CTRL_RESTOREDEFAULT, &restoreMask, 5000))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings succeeded via ControlDevice");
        return true;
    }

    DWORD fallbackError = CLIENT_GetLastError();
    if (isRestoreSuccessWithDisconnect(fallbackError))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings likely succeeded via ControlDevice and device disconnected/rebooted");
        return true;
    }

    const std::string fallbackBuffer = buildErrorText("恢复出厂设置回退", fallbackError);
    Log(fallbackBuffer.c_str());
    errors.push_back(fallbackBuffer);

    const DWORD restoreMaskAllFlags = DH_RESTORE_COMMON
        | DH_RESTORE_CODING
        | DH_RESTORE_VIDEO
        | DH_RESTORE_COMM
        | DH_RESTORE_NETWORK
        | DH_RESTORE_ALARM
        | DH_RESTORE_VIDEODETECT
        | DH_RESTORE_PTZ
        | DH_RESTORE_OUTPUTMODE
        | DH_RESTORE_CHANNELNAME
        | DH_RESTORE_VIDEOINOPTIONS
        | DH_RESTORE_CPS
        | DH_RESTORE_INTELLIGENT
        | DH_RESTORE_REMOTEDEVICE
        | DH_RESTORE_DECODERVIDEOOUT
        | DH_RESTORE_LINKMODE
        | DH_RESTORE_COMPOSITE;

    restoreMask = restoreMaskAllFlags;
    if (CLIENT_ControlDevice(loginId, DH_CTRL_RESTOREDEFAULT, &restoreMask, 5000))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings succeeded via ControlDevice with combined flags");
        return true;
    }

    fallbackError = CLIENT_GetLastError();
    if (isRestoreSuccessWithDisconnect(fallbackError))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings likely succeeded via ControlDevice combined flags and device disconnected/rebooted");
        return true;
    }

    const std::string fallbackAllFlagsBuffer = buildErrorText("恢复出厂设置组合回退", fallbackError);
    Log(fallbackAllFlagsBuffer.c_str());
    errors.push_back(fallbackAllFlagsBuffer);

    if (CLIENT_ControlDevice(loginId, DH_CTRL_RESTOREDEFAULT, nullptr, 5000))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings succeeded via ControlDevice with null param");
        return true;
    }

    fallbackError = CLIENT_GetLastError();
    if (isRestoreSuccessWithDisconnect(fallbackError))
    {
        CLIENT_Logout(loginId);
        Log("restore factory settings likely succeeded via ControlDevice null param and device disconnected/rebooted");
        return true;
    }

    CLIENT_Logout(loginId);

    const std::string fallbackNullBuffer = buildErrorText("恢复出厂设置空参数回退", fallbackError);
    Log(fallbackNullBuffer.c_str());
    errors.push_back(fallbackNullBuffer);

    errorMessage.clear();
    for (size_t i = 0; i < errors.size(); ++i)
    {
        if (i != 0)
        {
            errorMessage += " | ";
        }
        errorMessage += errors[i];
    }
    return false;
}

bool ActivateDevice(const Device& device, const char* user, const char* password, std::string& errorMessage)
{
    errorMessage.clear();

    if (device.mac.empty())
    {
        errorMessage = "MAC is empty";
        return false;
    }
    if (device.searchLocalIp.empty())
    {
        errorMessage = "local IP is empty";
        return false;
    }
    if (user == nullptr || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }
    if (password == nullptr || password[0] == '\0')
    {
        errorMessage = "password is empty";
        return false;
    }

    NET_IN_INIT_DEVICE_ACCOUNT input{};
    NET_OUT_INIT_DEVICE_ACCOUNT output{};
    input.dwSize = sizeof(input);
    output.dwSize = sizeof(output);

    input.byPwdResetWay = device.pwdResetWay;
    strcpy_s(input.szMac, device.mac.c_str());
    strcpy_s(input.szUserName, user);
    strcpy_s(input.szPwd, password);

    char buffer[1024]{};
    sprintf_s(
        buffer,
        "[InitDevAccount] mac=%s, user=%s, localIp=%s, pwdResetWay=%u",
        input.szMac,
        input.szUserName,
        device.searchLocalIp.c_str(),
        static_cast<unsigned int>(input.byPwdResetWay));
    Log(buffer);

    if (!CLIENT_InitDevAccount(&input, &output, 5000, const_cast<char*>(device.searchLocalIp.c_str())))
    {
        errorMessage = FormatSdkErrorMessage("激活设备", CLIENT_GetLastError());
        Log(errorMessage.c_str());
        return false;
    }

    Log("activate device succeeded");
    return true;
}

bool SetResetPasswordContact(const char* ip, unsigned short port, const char* user, const char* password, int contactMode, const char* contact, std::string& errorMessage)
{
    errorMessage.clear();

    if (ip == nullptr || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }
    if (user == nullptr || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }
    if (password == nullptr || password[0] == '\0')
    {
        errorMessage = "password is empty";
        return false;
    }
    if (contact == nullptr || contact[0] == '\0')
    {
        errorMessage = "contact is empty";
        return false;
    }

    LLONG loginId = LoginForDeviceOperation(ip, port == 0 ? 37777 : port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    NET_IN_SET_CONTACT_FOR_RESET_PASSWD input{};
    NET_OUT_SET_CONTACT_FOR_RESET_PASSWD output{};
    input.dwSize = sizeof(input);
    output.dwSize = sizeof(output);
    input.emMode = static_cast<EM_CONTACT_MODE_FOR_RESET_PASSWD>(contactMode);
    strcpy_s(input.szContact, contact);

    char buffer[512]{};
    sprintf_s(buffer, "[SetContactForResetPasswd] ip=%s, user=%s, mode=%d, contact=%s", ip, user, contactMode, contact);
    Log(buffer);

    if (!CLIENT_SetContactForResetPasswd(loginId, &input, &output, 5000))
    {
        errorMessage = FormatSdkErrorMessage("设置重置密码联系方式", CLIENT_GetLastError());
        CLIENT_Logout(loginId);
        Log(errorMessage.c_str());
        return false;
    }

    CLIENT_Logout(loginId);
    Log("set reset password contact succeeded");
    return true;
}

bool QueryDeviceChannelNames(const char* ip, unsigned short port, const char* user, const char* password, std::vector<std::string>& channelNames, std::string& errorMessage)
{
    channelNames.clear();
    errorMessage.clear();

    if (ip == nullptr || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }
    if (user == nullptr || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }
    if (password == nullptr || password[0] == '\0')
    {
        errorMessage = "password is empty";
        return false;
    }

    LLONG loginId = LoginForDeviceOperation(ip, port == 0 ? 37777 : port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    std::vector<char> buffer(16 * DH_CHAN_NAME_LEN, 0);
    int channelCount = 0;
    if (!CLIENT_QueryChannelName(loginId, buffer.data(), static_cast<int>(buffer.size()), &channelCount, 5000))
    {
        errorMessage = FormatSdkErrorMessage("查询通道名称", CLIENT_GetLastError());
        CLIENT_Logout(loginId);
        Log(errorMessage.c_str());
        return false;
    }

    CLIENT_Logout(loginId);

    if (channelCount <= 0)
    {
        channelCount = static_cast<int>(buffer.size() / DH_CHAN_NAME_LEN);
    }

    const int maxCount = static_cast<int>(buffer.size() / DH_CHAN_NAME_LEN);
    channelCount = min(channelCount, maxCount);
    for (int i = 0; i < channelCount; ++i)
    {
        const char* namePtr = buffer.data() + i * DH_CHAN_NAME_LEN;
        channelNames.push_back(std::string(namePtr, strnlen(namePtr, DH_CHAN_NAME_LEN)));
    }

    return true;
}

bool QueryDeviceChannelName(const char* ip, unsigned short port, const char* user, const char* password, int channel, std::string& channelName, std::string& errorMessage)
{
    channelName.clear();
    errorMessage.clear();

    if (channel < 0)
    {
        errorMessage = "channel is invalid";
        return false;
    }

    if (ip == nullptr || ip[0] == '\0')
    {
        errorMessage = "IP is empty";
        return false;
    }
    if (user == nullptr || user[0] == '\0')
    {
        errorMessage = "user is empty";
        return false;
    }
    if (password == nullptr || password[0] == '\0')
    {
        errorMessage = "password is empty";
        return false;
    }

    LLONG loginId = LoginForDeviceOperation(ip, port == 0 ? 37777 : port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    NET_ENCODE_CHANNELTITLE_INFO channelTitle{};
    channelTitle.dwSize = sizeof(channelTitle);
    if (!CLIENT_GetConfig(loginId, NET_EM_CFG_ENCODE_CHANNELTITLE, channel, &channelTitle, sizeof(channelTitle), 5000))
    {
        errorMessage = FormatSdkErrorMessage("查询当前通道名称", CLIENT_GetLastError());
        CLIENT_Logout(loginId);
        Log(errorMessage.c_str());
        return false;
    }

    CLIENT_Logout(loginId);
    channelName = channelTitle.szChannelName;
    return true;
}

bool UpdateDeviceChannelName(const char* ip, unsigned short port, const char* user, const char* password, int channel, const char* channelName, std::string& errorMessage)
{
    errorMessage.clear();

    if (channel < 0)
    {
        errorMessage = "channel is invalid";
        return false;
    }
    if (channelName == nullptr || channelName[0] == '\0')
    {
        errorMessage = "channel name is empty";
        return false;
    }

    LLONG loginId = LoginForDeviceOperation(ip, port == 0 ? 37777 : port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    NET_ENCODE_CHANNELTITLE_INFO channelTitle{};
    channelTitle.dwSize = sizeof(channelTitle);
    strcpy_s(channelTitle.szChannelName, channelName);

    int restart = 0;
    if (CLIENT_SetConfig(loginId, NET_EM_CFG_ENCODE_CHANNELTITLE, channel, &channelTitle, sizeof(channelTitle), 5000, &restart))
    {
        CLIENT_Logout(loginId);
        Log("update device channel name succeeded via SetConfig");
        return true;
    }

    const std::string configError = FormatSdkErrorMessage("修改通道名称", CLIENT_GetLastError());
    Log(configError.c_str());
    CLIENT_Logout(loginId);

    std::vector<std::string> channelNames;
    if (!QueryDeviceChannelNames(ip, port, user, password, channelNames, errorMessage))
    {
        return false;
    }

    if (channel >= static_cast<int>(channelNames.size()))
    {
        errorMessage = configError + " | fallback: channel index out of range";
        return false;
    }

    channelNames[static_cast<size_t>(channel)] = channelName;

    loginId = LoginForDeviceOperation(ip, port == 0 ? 37777 : port, user, password, errorMessage);
    if (loginId == 0)
    {
        return false;
    }

    const size_t channelSlotCount = channelNames.size() < 16 ? 16 : channelNames.size();
    std::vector<char> buffer(channelSlotCount * DH_CHAN_NAME_LEN, 0);
    for (size_t i = 0; i < channelNames.size(); ++i)
    {
        memcpy(buffer.data() + i * DH_CHAN_NAME_LEN, channelNames[i].c_str(), min(static_cast<size_t>(DH_CHAN_NAME_LEN - 1), channelNames[i].size()));
    }

    if (!CLIENT_SetupChannelName(loginId, buffer.data(), static_cast<int>(buffer.size())))
    {
        const std::string fallbackError = FormatSdkErrorMessage("修改通道名称回退", CLIENT_GetLastError());
        CLIENT_Logout(loginId);
        Log(fallbackError.c_str());
        errorMessage = configError + " | fallback: " + fallbackError;
        return false;
    }

    CLIENT_Logout(loginId);
    Log("update device channel name succeeded via SetupChannelName fallback");
    return true;
}

void CleanupPlayer()
{
    StopCurrentPlay();
}