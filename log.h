#pragma once
#pragma once

#include <windows.h>

#include <stdio.h>
#include <string>

inline std::string GetAppPath(const char* relativePath)
{
    char modulePath[MAX_PATH]{};
    if (GetModuleFileNameA(NULL, modulePath, static_cast<DWORD>(sizeof(modulePath))) == 0)
    {
        return relativePath != nullptr ? relativePath : "";
    }

    char* lastSlash = strrchr(modulePath, '\\');
    if (lastSlash == nullptr)
    {
        return relativePath != nullptr ? relativePath : "";
    }

    *(lastSlash + 1) = '\0';

    std::string fullPath = modulePath;
    if (relativePath != nullptr)
    {
        fullPath += relativePath;
    }
    return fullPath;
}

inline void Log(const char* msg)
{
    const std::string logPath = GetAppPath("log.txt");

    FILE* f = nullptr;
    if (fopen_s(&f, logPath.c_str(), "a+") != 0 || f == nullptr)
    {
        return;
    }

    fprintf(f, "%s\n", msg);
    fclose(f);
}
