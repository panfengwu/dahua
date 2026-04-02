@echo off
setlocal

set OUTDIR=%~1
set CONFIG=%~2
if "%OUTDIR%"=="" exit /b 1

xcopy /Y /D "%~dp0SDK\Bin\*.dll" "%OUTDIR%" >nul

if /I "%CONFIG%"=="Debug" (
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\bin\Qt6Cored.dll" "%OUTDIR%" >nul
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\bin\Qt6Guid.dll" "%OUTDIR%" >nul
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\bin\Qt6Widgetsd.dll" "%OUTDIR%" >nul
) else (
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\bin\Qt6Core.dll" "%OUTDIR%" >nul
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\bin\Qt6Gui.dll" "%OUTDIR%" >nul
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\bin\Qt6Widgets.dll" "%OUTDIR%" >nul
)

if not exist "%OUTDIR%platforms" mkdir "%OUTDIR%platforms"
if /I "%CONFIG%"=="Debug" (
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\plugins\platforms\qwindowsd.dll" "%OUTDIR%platforms\" >nul
) else (
    xcopy /Y /D "C:\Qt\6.11.0\msvc2022_64\plugins\platforms\qwindows.dll" "%OUTDIR%platforms\" >nul
)

exit /b 0
