#!/bin/bash
# Once: fetches the small program that starts an AppImage, from its makers (github.com/AppImage/type2-runtime, MIT License).
set -e
to=$(cd "$(dirname "$0")/.." && pwd)/.work/linux/runtime-x86_64; want=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
[ -f "$to" ] || curl -sSfL -m 60 -o "$to.new" https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
[ -f "$to" ] || mv "$to.new" "$to"
echo "$want  $to" | sha256sum -c
