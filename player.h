#pragma once
#include <windows.h>
#include "device.h"
#include <string>
#include <vector>

struct ResetPasswordDescription
{
    std::string cellPhone;
    std::string mailAddress;
    std::vector<unsigned char> qrCode;
};

void InitPlayer(HWND hwnd);
void LoginAndPlay(const char* ip, unsigned short port, const char* user, const char* pwd, int channel);
bool QueryVideoSourceResolution(const char* ip, unsigned short port, const char* user, const char* password, int channel, int& width, int& height, std::string& errorMessage);
bool ControlCurrentPtz(int channel, unsigned int command, int speed, bool stop, std::string& errorMessage);
bool ControlCurrentPtzEx(int channel, unsigned int command, int param1, int param2, int param3, bool stop, std::string& errorMessage);
bool GetResetPasswordDescription(const char* ip, const char* localIp, const char* user, const char* mac, unsigned char initStatus, unsigned char pwdResetWay, unsigned char pwdFindVersion, unsigned char abroadInfo, ResetPasswordDescription& description, std::string& errorMessage);
bool ResetDevicePasswordBySecurityCode(const char* ip, const char* localIp, const char* user, const char* mac, unsigned char initStatus, unsigned char pwdResetWay, unsigned char pwdFindVersion, const char* newPwd, const char* securityCode, const char* contact, bool setContact, std::string& errorMessage);
bool ResetDevicePassword(const char* ip, const char* localIp, const char* user, const char* oldPwd, const char* newPwd, std::string& errorMessage);
bool ModifyDeviceNetwork(const Device& device, const char* user, const char* password, const char* newIp, const char* subnetMask, const char* gateway, std::string& errorMessage);
bool RestoreDeviceFactorySettings(const char* ip, unsigned short port, const char* user, const char* password, std::string& errorMessage);
bool ActivateDevice(const Device& device, const char* user, const char* password, std::string& errorMessage);
bool SetResetPasswordContact(const char* ip, unsigned short port, const char* user, const char* password, int contactMode, const char* contact, std::string& errorMessage);
bool QueryDeviceChannelNames(const char* ip, unsigned short port, const char* user, const char* password, std::vector<std::string>& channelNames, std::string& errorMessage);
bool QueryDeviceChannelName(const char* ip, unsigned short port, const char* user, const char* password, int channel, std::string& channelName, std::string& errorMessage);
bool UpdateDeviceChannelName(const char* ip, unsigned short port, const char* user, const char* password, int channel, const char* channelName, std::string& errorMessage);
void CleanupPlayer();