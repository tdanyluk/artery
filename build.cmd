@echo off
setlocal
cd /d "%~dp0"
if "%1"=="engine" (
  powershell -NoProfile -ExecutionPolicy Bypass -File build-engine.ps1 || exit /b 1
)
pushd app
cmd /c ..\.tools\env.cmd 28 blood build artery.main --release -o ../dist/Artery.exe || exit /b 1
popd
rem A window program should not open a console.
cmd /c .tools\env.cmd 28 editbin /nologo /subsystem:windows dist\Artery.exe || exit /b 1
if not exist dist\engine mkdir dist\engine
copy /y engine\out\blood-browser.exe dist\engine\ >nul || exit /b 1
copy /y engine\LICENSE dist\engine\ >nul
echo Built dist\Artery.exe
