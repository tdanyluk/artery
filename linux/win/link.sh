#!/bin/bash
# On Linux: joins the compiled parts of one Windows program with LLD. usage: link.sh window|engine
# Makes Artery.exe or engine/blood-browser.exe in dist/windows. build-windows.sh sources linux/win/sdk.sh before it.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); app=$root/dist/windows; objs=$root/.work/win/obj-$1; mkdir -p $app/engine
# What the window, Blood's ui and std, and the engine take from Windows. Unused ones cost nothing.
sys="kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32 uuid ws2_32 bcrypt crypt32 userenv winmm dwmapi comdlg32 imm32
  d3d12 dxgi dwrite dcomp dxguid synchronization ntdll secur32 iphlpapi dnsapi"
out=$app/Artery.exe; own=; ui=console
if [ $1 = window ]; then ui=windows; own=$root/.work/win/artery.res; bash $root/linux/win/resources.sh $own; fi
if [ $1 = engine ]; then out=$app/engine/blood-browser.exe; aws=$root/engine/pkg/awstls/vendor/windows-x64/lib; own="$aws/anomaly_awslc_ssl.lib $aws/anomaly_awslc_crypto.lib"; fi

# Microsoft's way, as build.cmd: the C runtime as a DLL (-fms-runtime-lib=dll), and editbin's subsystem at once.
msvc() {
  local x=$root/.tools/win/xwin libs=
  for l in $sys; do libs="$libs $l.lib"; done
  lld-link -nologo -out:$out.new -subsystem:$ui -entry:mainCRTStartup -opt:ref -opt:icf -libpath:$x/crt/lib/x86_64 \
    -libpath:$x/sdk/lib/um/x86_64 -libpath:$x/sdk/lib/ucrt/x86_64 $objs/*.o $own msvcrt.lib vcruntime.lib ucrt.lib oldnames.lib $libs
}
# MinGW's way: its start-up code and UCRT, Clang's builtins from llvm-mingw, and linux/win/shims.c. AWS-LC's wishes
# for MSVC's libraries are left out (-nodefaultlib); its C++ exception handlers come from vcruntime140 and 140_1.
mingw() {
  local m=$root/.tools/win/mingw w=$root/.work/win libs=
  for l in $sys vcruntime140; do libs="$libs -l$l"; done
  clang --target=x86_64-w64-windows-gnu $ARTERY_WIN_CFLAGS -O2 -c $root/linux/win/shims.c -o $w/shims.o
  printf 'LIBRARY vcruntime140_1.dll\nEXPORTS\n__CxxFrameHandler4\n' > $w/vcruntime140_1.def
  llvm-dlltool -m i386:x86-64 -d $w/vcruntime140_1.def -l $w/libvcruntime140_1.a
  clang --target=x86_64-w64-windows-gnu -fuse-ld=lld --sysroot=$m -resource-dir=$(echo $m/lib/clang/*) -rtlib=compiler-rt \
    -unwindlib=none -Wl,--subsystem,$ui -Wl,--gc-sections -Wl,-Xlink=-nodefaultlib -o $out.new $objs/*.o $w/shims.o $own \
    $libs $w/libvcruntime140_1.a
}
# Beside the old one first, so that a stopped link leaves no half program.
$ARTERY_WIN_SDK; mv -f $out.new $out
ls -la $out
