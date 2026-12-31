@echo off
rem Writes the engine's Linux code into .work\linux\ir-engine. Only build-engine.ps1 -Linux starts it, which guards the PC's memory.
call "%~dp0..\.tools\env.cmd" 21f rem
cd /d "%~dp0..\engine"
blood --db ../.work/db-linux build app.main --target x86_64-unknown-linux-gnu --emit ir -o ../.work/linux/ir-engine --self-profile
