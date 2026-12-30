@echo off
rem Makes .tools\b21f: a copy of Blood 0.0.21 that loads helper.c, for faster memory and a higher type limit.
setlocal
cd /d "%~dp0.."
call .tools\env.cmd
if not exist .tools\b21f\bin\blood.exe xcopy /e /i /q .tools\b21 .tools\b21f || exit /b 1
if not exist .tools\b21f\bin\vcrt140_real.dll copy /y "%SystemRoot%\System32\vcruntime140.dll" .tools\b21f\bin\vcrt140_real.dll || exit /b 1
if not exist .work\helper mkdir .work\helper
cl /nologo /W3 /O2 /MT /LD compiler\helper.c /Fo.work\helper\ /Fe.work\helper\VCRUNTIME140.dll /link /DEF:compiler\helper.def || exit /b 1
copy /y .work\helper\VCRUNTIME140.dll .tools\b21f\bin\ >nul
