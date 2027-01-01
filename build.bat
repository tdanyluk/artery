@echo off
rem Builds Artery from nothing: fetches the tools, builds the engine when it is new or changed, then the window.
rem The program is dist\Artery.exe; run.bat starts it. To build only the window: build.cmd. More in BUILD.md.
setlocal
cd /d "%~dp0"
echo [1/3] Tools
powershell -NoProfile -ExecutionPolicy Bypass -File get-tools.ps1 || goto failed
echo [2/3] Engine
if not exist engine\out\blood-browser.exe goto engine
powershell -NoProfile -ExecutionPolicy Bypass -Command ". .\build-results.ps1; exit [int]!(Test-SameSums '%~dp0.work\db2' (Get-Sums engine))" && echo   nothing has changed && goto window
:engine
echo   This takes 20 to 50 minutes and up to 24 GB of RAM and swap file. Another window shows how far it is.
start "Artery engine build" cmd /c "ping -n 5 127.0.0.1 >nul & .\progress.cmd"
call .\build-engine-run.cmd
if errorlevel 1 echo   What went wrong is in .work\local-build.log and .work\check.log.& goto failed
:window
echo [3/3] Window
call .\build.cmd || goto failed
echo.
echo Done. Start it with run.bat
call :wait
exit /b 0
:failed
echo.
echo The build failed.
call :wait
exit /b 1
rem Started with a double click: the window stays until a key is pressed.
:wait
echo %cmdcmdline% | "%SystemRoot%\System32\find.exe" /i "/c """ >nul && pause
exit /b 0
