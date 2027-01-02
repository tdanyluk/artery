#!/bin/bash
# Starts the Windows build of Artery (./build-windows.sh) in the Windows 11 test VM, from a clean state each time.
# usage: ./run-windows-vm.sh [--headless]   In the VM, Artery is S:\artery\Artery.exe (a CD made at each start).
# The VM is made once, and again when its 90 days of evaluation are over, with new-vm.sh in its folder (BUILD.md).
cd "$(dirname "$0")"; vm=${ARTERY_VM:-$HOME/vm/win11}
[ -f dist/windows/Artery.exe ] || { echo 'No dist/windows/Artery.exe yet: start ./build-windows.sh first.'; exit 1; }
[ -x "$vm/run.sh" ] || { echo "No test VM in $vm: make one with new-vm.sh (BUILD.md), or set ARTERY_VM."; exit 1; }
rm -rf "$vm/share/artery"
cp -r dist/windows "$vm/share/artery"
exec "$vm/run.sh" --fresh "$@"
