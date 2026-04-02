#include "ui.h"
#include "device.h"
#include "player.h"
#include <commctrl.h>
#include <string>

namespace
{
    HWND hList = NULL;
    HWND hSelectedIP = NULL;
    HWND hSelectedMask = NULL;
    HWND hSelectedGateway = NULL;
    HWND hSelectedSerial = NULL;
    HWND hIP = NULL;
    HWND hPort = NULL;
    HWND hUser = NULL;
    HWND hPwd = NULL;
    HWND hNewPwd = NULL;
    HWND hChannel = NULL;
    HWND hPlayWnd = NULL;

    std::wstring ToWideString(const std::string& text)
    {
        return std::wstring(text.begin(), text.end());
    }

    void SetText(HWND control, const std::string& text)
    {
        const std::wstring wideText = ToWideString(text);
        SetWindowTextW(control, wideText.c_str());
    }

    void ClearSelectedDeviceInfo()
    {
        SetWindowTextW(hSelectedIP, L"");
        SetWindowTextW(hSelectedMask, L"");
        SetWindowTextW(hSelectedGateway, L"");
        SetWindowTextW(hSelectedSerial, L"");
    }

    void UpdateSelectedDeviceInfo()
    {
        const int selected = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
        if (selected < 0)
        {
            ClearSelectedDeviceInfo();
            return;
        }

        auto& list = GetDevices();
        if (selected >= static_cast<int>(list.size()))
        {
            ClearSelectedDeviceInfo();
            return;
        }

        const Device& device = list[selected];
        SetText(hSelectedIP, device.ip);
        SetText(hSelectedMask, device.subnetMask);
        SetText(hSelectedGateway, device.gateway);
        SetText(hSelectedSerial, device.serialNumber);
        SetText(hIP, device.ip);
    }
}

void InitUI(HWND hwnd)
{
    InitCommonControls();

    hList = CreateWindow(WC_LISTVIEW, L"",
        WS_VISIBLE | WS_CHILD | LVS_REPORT | LVS_SINGLESEL,
        10, 50, 600, 550,
        hwnd, NULL, NULL, NULL);

    ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT);

    LVCOLUMN col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH;

    col.pszText = const_cast<LPWSTR>(L"No."); col.cx = 50;
    ListView_InsertColumn(hList, 0, &col);

    col.pszText = const_cast<LPWSTR>(L"IP"); col.cx = 180;
    ListView_InsertColumn(hList, 1, &col);

    col.pszText = const_cast<LPWSTR>(L"Status"); col.cx = 140;
    ListView_InsertColumn(hList, 2, &col);

    CreateWindow(L"BUTTON", L"Scan",
        WS_VISIBLE | WS_CHILD,
        400, 10, 100, 30,
        hwnd, (HMENU)1, NULL, NULL);

    CreateWindow(L"STATIC", L"IP地址:",
        WS_VISIBLE | WS_CHILD,
        650, 20, 90, 20,
        hwnd, NULL, NULL, NULL);
    hSelectedIP = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_READONLY,
        740, 18, 210, 24, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"子网掩码:",
        WS_VISIBLE | WS_CHILD,
        650, 50, 90, 20,
        hwnd, NULL, NULL, NULL);
    hSelectedMask = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_READONLY,
        740, 48, 210, 24, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"网关:",
        WS_VISIBLE | WS_CHILD,
        650, 80, 90, 20,
        hwnd, NULL, NULL, NULL);
    hSelectedGateway = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_READONLY,
        740, 78, 210, 24, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"设备序列号:",
        WS_VISIBLE | WS_CHILD,
        650, 110, 90, 20,
        hwnd, NULL, NULL, NULL);
    hSelectedSerial = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_READONLY,
        740, 108, 210, 24, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"播放IP",
        WS_VISIBLE | WS_CHILD,
        650, 150, 60, 20,
        hwnd, NULL, NULL, NULL);
    hIP = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_READONLY,
        650, 170, 200, 25, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"Port",
        WS_VISIBLE | WS_CHILD,
        860, 150, 60, 20,
        hwnd, NULL, NULL, NULL);
    hPort = CreateWindow(L"EDIT", L"37777",
        WS_VISIBLE | WS_CHILD | WS_BORDER,
        860, 170, 90, 25, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"User",
        WS_VISIBLE | WS_CHILD,
        650, 205, 60, 20,
        hwnd, NULL, NULL, NULL);
    hUser = CreateWindow(L"EDIT", L"admin",
        WS_VISIBLE | WS_CHILD | WS_BORDER,
        650, 225, 200, 25, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"Password",
        WS_VISIBLE | WS_CHILD,
        650, 260, 80, 20,
        hwnd, NULL, NULL, NULL);
    hPwd = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_PASSWORD,
        650, 280, 140, 25, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"New Password",
        WS_VISIBLE | WS_CHILD,
        810, 260, 110, 20,
        hwnd, NULL, NULL, NULL);
    hNewPwd = CreateWindow(L"EDIT", L"",
        WS_VISIBLE | WS_CHILD | WS_BORDER | ES_PASSWORD,
        810, 280, 140, 25, hwnd, NULL, NULL, NULL);

    CreateWindow(L"STATIC", L"Channel",
        WS_VISIBLE | WS_CHILD,
        650, 315, 70, 20,
        hwnd, NULL, NULL, NULL);
    hChannel = CreateWindow(L"EDIT", L"0",
        WS_VISIBLE | WS_CHILD | WS_BORDER,
        650, 335, 140, 25, hwnd, NULL, NULL, NULL);

    CreateWindow(L"BUTTON", L"Reset Password",
        WS_VISIBLE | WS_CHILD,
        805, 332, 145, 30,
        hwnd, (HMENU)3, NULL, NULL);

    CreateWindow(L"BUTTON", L"Play",
        WS_VISIBLE | WS_CHILD,
        650, 375, 300, 40,
        hwnd, (HMENU)2, NULL, NULL);

    hPlayWnd = CreateWindow(L"STATIC", NULL,
        WS_VISIBLE | WS_CHILD | WS_BORDER,
        650, 430, 300, 170,
        hwnd, NULL, NULL, NULL);

    ClearSelectedDeviceInfo();
    InitPlayer(hPlayWnd);
}

void HandleCommand(HWND hwnd, WPARAM wParam)
{
    if (LOWORD(wParam) == 1)
    {
        StartScan(hwnd);
    }
    else if (LOWORD(wParam) == 2)
    {
        char ip[64]{};
        char portText[16]{};
        char user[64]{};
        char pwd[64]{};
        char channelText[16]{};

        GetWindowTextA(hIP, ip, static_cast<int>(sizeof(ip)));
        GetWindowTextA(hPort, portText, static_cast<int>(sizeof(portText)));
        GetWindowTextA(hUser, user, static_cast<int>(sizeof(user)));
        GetWindowTextA(hPwd, pwd, static_cast<int>(sizeof(pwd)));
        GetWindowTextA(hChannel, channelText, static_cast<int>(sizeof(channelText)));

        unsigned short port = 37777;
        int channel = 0;

        if (portText[0] != '\0')
        {
            port = static_cast<unsigned short>(atoi(portText));
        }
        if (channelText[0] != '\0')
        {
            channel = atoi(channelText);
        }

        LoginAndPlay(ip, port, user, pwd, channel);
    }
    else if (LOWORD(wParam) == 3)
    {
        char ip[64]{};
        char user[64]{};
        char pwd[64]{};
        char newPwd[64]{};

        GetWindowTextA(hIP, ip, static_cast<int>(sizeof(ip)));
        GetWindowTextA(hUser, user, static_cast<int>(sizeof(user)));
        GetWindowTextA(hPwd, pwd, static_cast<int>(sizeof(pwd)));
        GetWindowTextA(hNewPwd, newPwd, static_cast<int>(sizeof(newPwd)));

        std::string localIp;
        const int selected = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
        auto& list = GetDevices();
        if (selected >= 0 && selected < static_cast<int>(list.size()))
        {
            localIp = list[selected].searchLocalIp;
        }

        std::string errorMessage;
        if (!ResetDevicePassword(ip, localIp.c_str(), user, pwd, newPwd, errorMessage))
        {
            MessageBoxA(hwnd, errorMessage.c_str(), "Dahua SDK", MB_ICONERROR);
            return;
        }

        SetWindowTextA(hPwd, newPwd);
        MessageBoxA(hwnd, "password reset succeeded", "Dahua SDK", MB_ICONINFORMATION);
    }
}

void HandleNotify(LPARAM lParam)
{
    const LPNMHDR header = reinterpret_cast<LPNMHDR>(lParam);
    if (header == NULL || header->hwndFrom != hList)
    {
        return;
    }

    if (header->code == NM_CLICK || header->code == LVN_ITEMCHANGED)
    {
        UpdateSelectedDeviceInfo();
    }
}

void RefreshDeviceList()
{
    auto& list = GetDevices();
    ListView_DeleteAllItems(hList);
    ClearSelectedDeviceInfo();

    for (int i = 0; i < static_cast<int>(list.size()); i++)
    {
        std::wstring indexStr = std::to_wstring(i + 1);
        std::wstring ipStr = ToWideString(list[i].ip);
        std::wstring statusStr = ToWideString(list[i].status);

        LVITEM item{};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = const_cast<LPWSTR>(indexStr.c_str());
        ListView_InsertItem(hList, &item);

        ListView_SetItemText(hList, i, 1, const_cast<LPWSTR>(ipStr.c_str()));
        ListView_SetItemText(hList, i, 2, const_cast<LPWSTR>(statusStr.c_str()));
    }
}