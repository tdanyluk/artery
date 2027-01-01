#!/bin/bash
# Ours: puts AWS-LC's headers and static libraries for Linux where pkg/awstls builds against them, as vendor-awslc.ps1 does
# for Windows. It downloads nothing. usage: vendor-awslc-linux.sh path/to/awslc-5.19.0-1-linux-x64.tar.gz
set -e
sha=eca8d3abe9fdde789e2a13c6585b7289cbd0a63378c9756216a3efc41cf80597
source=https://anoma.ly/release/awslc/files/$sha/awslc-5.19.0-1-linux-x64.tar.gz
to=$(cd "$(dirname "$0")/.." && pwd)/pkg/awstls/vendor/linux-x64
echo "$sha *$1" | sha256sum -c --quiet || { echo "not the archive of $source"; exit 1; }
[ -e "$to" ] && { echo "$to is already there; remove it first"; exit 1; }
mkdir -p "$to"; tar xzf "$1" -C "$to" --strip-components=1
echo "AWS-LC 5.19.0 is in $to"
