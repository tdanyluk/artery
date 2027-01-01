@echo off
setlocal
cd /d "%~dp0"
if "%1"=="engine" (
  powershell -NoProfile -ExecutionPolicy Bypass -File build-engine.ps1 || exit /b 1
)
pushd app
cmd /c ..\.tools\env.cmd 28 blood build artery.main -o ../dist/Artery.exe || exit /b 1
popd
rem A window program should not open a console.
cmd /c .tools\env.cmd 28 editbin /nologo /subsystem:windows dist\Artery.exe || exit /b 1
if not exist dist\engine mkdir dist\engine
copy /y engine\out\blood-browser.exe dist\engine\ >nul || exit /b 1
copy /y engine\LICENSE dist\engine\ >nul
copy /y engine\pkg\awstls\vendor\windows-x64\licenses\* dist\engine\ >nul || exit /b 1
rem Everybody's notices have to go with the program. linux\appimage.sh packs the same ones.
if not exist dist\licenses mkdir dist\licenses
copy /y LICENSE dist\licenses\Artery.txt >nul || exit /b 1
copy /y engine\THIRD-PARTY.md dist\licenses\engine.md >nul || exit /b 1
copy /y engine\UNICODE-LICENSE.txt dist\licenses\Unicode.txt >nul || exit /b 1
copy /y engine\packaging\blood-notices.md dist\licenses\engine-blood.md >nul || exit /b 1
copy /y engine\pkg\webcrypto\LICENSE dist\licenses\engine-webcrypto.txt >nul || exit /b 1
copy /y engine\pkg\avif\NOTICE dist\licenses\engine-avif.txt >nul || exit /b 1
copy /y engine\pkg\fonts\OFL.txt dist\licenses\engine-font.txt >nul || exit /b 1
copy /y .tools\b28\THIRD-PARTY-NOTICES.md dist\licenses\window-blood.md >nul || exit /b 1
copy /y adverts\list.txt dist\engine\adverts.txt >nul || exit /b 1
if not exist dist\reader mkdir dist\reader
copy /y reader\* dist\reader\ >nul || exit /b 1
rem Sound and video. Without these files everything else still works.
set "FF=.work\ffmpeg-N-131207\files\ffmpeg-N-131207-gda8c815cd5-win64-lgpl-shared"
if exist "%FF%\bin" (
  if not exist dist\ffmpeg mkdir dist\ffmpeg
  for %%f in (avcodec-63 avformat-63 avutil-61 swresample-7 swscale-10) do copy /y "%FF%\bin\%%f.dll" dist\ffmpeg\ >nul || exit /b 1
  copy /y "%FF%\LICENSE.txt" dist\ffmpeg\ >nul
)
echo Built dist\Artery.exe
