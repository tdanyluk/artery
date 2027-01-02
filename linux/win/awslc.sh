#!/bin/bash
# As engine/tools/vendor-awslc.ps1, on Linux: puts AWS-LC's headers and static libraries for Windows where pkg/awstls
# builds against them. It downloads nothing. usage: awslc.sh path/to/awslc-5.19.0-1-windows-x64.zip
set -e
sha=8abe41202f62287f19b816838cccf3aa258d0e39f399bf1a2a77abac702524b3
to=$(cd "$(dirname "$0")/../.." && pwd)/engine/pkg/awstls/vendor/windows-x64
echo "$sha  $1" | sha256sum -c --quiet || { echo "not the archive of https://anoma.ly/release/awslc/files/$sha/"; exit 1; }
[ -e "$to" ] && { echo "$to is already there; remove it first"; exit 1; }
tmp=$(mktemp -d); trap 'rm -rf $tmp' EXIT
unzip -q "$1" -d $tmp; mkdir -p "$to"
for d in include lib licenses; do cp -r $tmp/awslc-5.19.0-1-windows-x64/$d "$to/"; done
echo "AWS-LC 5.19.0 is in $to"
