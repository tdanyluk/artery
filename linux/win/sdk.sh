# Sourced by build-windows.sh: which headers and libraries the Windows program is built with.
# Microsoft's own SDK and C runtime (linux/win/xwin.sh, once) give what build.cmd makes. Without them MinGW's
# (linux/win/tools.sh) stand in: no licence to accept, the same program, only another C runtime under it.
xwin=$root/.tools/win/xwin; mingw=$root/.tools/win/mingw
if [ -d $xwin/crt/include ] && [ -z "$ARTERY_MINGW" ]; then
  export ARTERY_WIN_SDK=msvc
  ARTERY_WIN_CFLAGS=; for d in crt/include sdk/include/ucrt sdk/include/um sdk/include/shared sdk/include/winrt; do ARTERY_WIN_CFLAGS="$ARTERY_WIN_CFLAGS -isystem $xwin/$d"; done
else
  export ARTERY_WIN_SDK=mingw
  # As Microsoft's headers do by themselves: Windows 10's calls.
  ARTERY_WIN_CFLAGS="--sysroot=$mingw -isystem $mingw/include -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00"
fi
export ARTERY_WIN_CFLAGS
