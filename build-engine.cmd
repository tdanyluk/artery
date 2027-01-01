@echo off
rem Builds the engine safely and fast, and shows how it goes: BUILD.md. The result is engine\out\blood-browser.exe.
rem build-engine.cmd full   starts from nothing. The last good results stay until the new build is good.
cd /d "%~dp0"
tasklist /fi "imagename eq blood.exe" | find /i "blood.exe" >nul && echo A build is already running. Its progress: && goto show
if not exist .work\build-logs mkdir .work\build-logs
set "HOW="
if /i "%1"=="full" set "HOW=-Fresh"
start "Engine build" /min cmd /c .\build-engine-run.cmd %HOW%
ping -n 4 127.0.0.1 >nul
:show
call .\progress.cmd
