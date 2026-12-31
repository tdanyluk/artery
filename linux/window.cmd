@echo off
rem Writes the window's Linux code into .work\linux\ir-window; linux\objects.py and linux/link.sh make the program of it.
call "%~dp0..\.tools\env.cmd" 28 rem
cd /d "%~dp0..\app"
blood build artery.main --target x86_64-unknown-linux-gnu --emit ir -o ../.work/linux/ir-window
