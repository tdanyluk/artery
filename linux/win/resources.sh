#!/bin/bash
# The window's icon and the words Explorer shows for it, as Blood puts them in on Windows from app/package.blood.
# usage: resources.sh OUT.res
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
version=$(grep -m1 -o 'version: "[0-9.]*"' $root/app/package.blood | grep -o '[0-9.]*[0-9]')
product=$(grep -o 'product: "[^"]*"' $root/app/package.blood | cut -d'"' -f2)
about=$(grep -o 'windows: Windows {.*description: "[^"]*"' $root/app/package.blood | sed 's/.*description: "//; s/"$//')
rc=${1%.res}.rc; numbers=${version//./,},0
cat > $rc <<RC
1 ICON "$root/app/icon.ico"
1 VERSIONINFO FILEVERSION $numbers PRODUCTVERSION $numbers FILEOS 0x40004 FILETYPE 1
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904b0"
    BEGIN
      VALUE "ProductName", "$product"
      VALUE "FileDescription", "$about"
      VALUE "ProductVersion", "$version"
      VALUE "FileVersion", "$version"
      VALUE "OriginalFilename", "Artery.exe"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
RC
llvm-rc -no-preprocess -fo $1 $rc
