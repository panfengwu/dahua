@echo off
setlocal
if "%~1"=="" (
    echo Usage: %~nx0 ^<media_file^>
    exit /b 1
)
set "SCRIPT_DIR=%~dp0"
set "INPUT_FILE=%~f1"
start "MockStreamSource-RTSP" cmd /k ""%SCRIPT_DIR%start_rtsp.cmd" --input-file "%INPUT_FILE%" --loop-input"
start "MockStreamSource-PS-TCP" cmd /k ""%SCRIPT_DIR%start_ps_tcp.cmd" --input-file "%INPUT_FILE%" --loop-input"
start "MockStreamSource-Status" cmd /k ""%SCRIPT_DIR%status_panel.cmd""
echo MockStreamSource file loop started: %INPUT_FILE%
