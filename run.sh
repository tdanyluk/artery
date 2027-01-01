#!/bin/sh
# Starts Artery. usage: run.sh [address]
program=$(dirname "$(readlink -f "$0")")/dist/linux/Artery
[ -x "$program" ] || { echo 'Artery is not built yet: start ./build.sh first.'; exit 1; }
exec "$program" "$@"
