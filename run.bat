@echo off
rem Starts Artery. usage: run.bat [address]
if not exist "%~dp0dist\Artery.exe" echo Artery is not built yet: start build.bat first.& pause & exit /b 1
start "" "%~dp0dist\Artery.exe" %*
