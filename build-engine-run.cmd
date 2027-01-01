@echo off
rem Part of build-engine.cmd: one build, with its output in .work\local-build.log and a copy in .work\build-logs.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File build-engine.ps1 %* > .work\local-build.log 2>&1
set "CODE=%ERRORLEVEL%"
for /f %%t in ('powershell -NoProfile -Command "Get-Date -f MMdd-HHmm"') do copy /y .work\local-build.log .work\build-logs\%%t.log >nul
exit /b %CODE%
