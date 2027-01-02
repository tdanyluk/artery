#!/bin/bash
# Once, by you: fetches Microsoft's Windows SDK and C runtime with xwin into .tools/win/xwin. Then build-windows.sh makes
# the program with them, as build.cmd does with Visual Studio. xwin shows Microsoft's licence and asks whether you accept
# it: only you can. About 700 MB to download, 1.5 GB on the disk. Without this step MinGW's files stand in.
# usage: linux/win/xwin.sh [more words for xwin]      xwin itself: cargo install xwin --locked, or its release on GitHub.
set -e
cd "$(dirname "$0")/../.."; to=.tools/win/xwin
command -v xwin > /dev/null || { echo 'xwin is missing: cargo install xwin --locked, or https://github.com/Jake-Shadle/xwin/releases'; exit 1; }
[ ! -d $to/crt/include ] || { echo "$to is there already; remove it to fetch it again"; exit 0; }
# Only what an x86-64 program needs. Beside it first, so that a stopped run leaves no half SDK.
rm -rf $to.new; mkdir -p .tools/win .work/win/xwin-cache
xwin --arch x86_64 --variant desktop --cache-dir .work/win/xwin-cache "$@" splat --output $to.new
mv $to.new $to; rm -rf .work/win/xwin-cache
echo "Microsoft's SDK is in $to. build-windows.sh takes it from now on (ARTERY_MINGW=1 takes MinGW's again)."
