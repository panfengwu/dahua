@echo off
setlocal
set "SCRIPT_DIR=%~dp0"
start "MockStreamSource-RTSP" cmd /k ""%SCRIPT_DIR%start_rtsp.cmd" %*"
start "MockStreamSource-PS-TCP" cmd /k ""%SCRIPT_DIR%start_ps_tcp.cmd" %*"
start "MockStreamSource-Status" cmd /k ""%SCRIPT_DIR%status_panel.cmd""
echo MockStreamSource started.
