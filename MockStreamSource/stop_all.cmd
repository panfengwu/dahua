@echo off
setlocal
for %%T in ("MockStreamSource-RTSP" "MockStreamSource-PS-TCP" "MockStreamSource-Status") do (
    taskkill /FI "WINDOWTITLE eq %%~T" /T /F >nul 2>nul
)
echo MockStreamSource stopped.
