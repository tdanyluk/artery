#!/bin/bash
# On Linux: fetches what build-windows.sh needs besides linux/get-tools.sh, once: the same files get-tools.ps1 takes on
# Windows, each checked against its SHA-256. MinGW's headers and libraries come out of llvm-mingw; they need no licence
# to be accepted. Microsoft's own SDK is a step of its own: linux/win/xwin.sh.
set -e
cd "$(dirname "$0")/../.."; dl=.tools/dl; mkdir -p $dl .tools/win .work/win
source linux/win/fetch.sh

# Only the parts for x86-64: headers, import libraries, start-up objects and Clang's builtins. About 180 MB.
llvm=llvm-mingw-20261215-ucrt-x86_64
if [ ! -d .tools/win/mingw ]; then
  fetch llvm-mingw.zip 3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797 https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/$llvm.zip
  rm -rf .tools/win/mingw.new; mkdir .tools/win/mingw.new
  unzip -q $dl/llvm-mingw.zip "$llvm/include/*" "$llvm/x86_64-w64-mingw32/lib/*" "$llvm/lib/clang/*/lib/windows/libclang_rt.builtins-x86_64.a" "$llvm/LICENSE*" -d .tools/win/mingw.new
  mv .tools/win/mingw.new/$llvm .tools/win/mingw; rmdir .tools/win/mingw.new
fi
aws=8abe41202f62287f19b816838cccf3aa258d0e39f399bf1a2a77abac702524b3
if [ ! -d engine/pkg/awstls/vendor/windows-x64 ]; then
  fetch awslc-windows.zip $aws https://anoma.ly/release/awslc/files/$aws/awslc-5.19.0-1-windows-x64.zip
  bash linux/win/awslc.sh $dl/awslc-windows.zip
fi
# Its makers delete builds of a single day after a while, so our release has a copy. Without it: no video and sound.
ff=ffmpeg-N-131207-gda8c815cd5-win64-lgpl-shared
if [ ! -d .work/win/ffmpeg ]; then
  fetch ffmpeg-windows.zip 8363d931496eb098f0199f6dd86e29726d5b1738b92cc3e43c613f15bef2e908 https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-12-30-12-43/$ff.zip https://github.com/tdanyluk/artery/releases/download/v0.1.4/$ff.zip &&
    { rm -rf .work/win/ffmpeg.new; mkdir -p .work/win/ffmpeg.new
      unzip -qj $dl/ffmpeg-windows.zip "$ff/bin/*.dll" "$ff/LICENSE.txt" -d .work/win/ffmpeg.new && mv .work/win/ffmpeg.new .work/win/ffmpeg; } ||
    echo '  without FFmpeg: no video and sound'
fi
echo 'The Windows tools are ready.'
