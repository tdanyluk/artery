@echo off
rem Engine tests at low priority, paused while memory is short, like a build: test-engine.cmd pkg/paint -k picture
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-engine.ps1" -Test "%*"
exit /b %ERRORLEVEL%
