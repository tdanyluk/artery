#!/bin/bash
# Once, as root, in a new Ubuntu 26.04 (WSL): what the window needs to be built, run and tested. usage: setup.sh
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -q > /dev/null
apt-get install -yq --no-install-recommends gcc libc6-dev libwayland-dev libxcb1-dev libxkbcommon-dev libfontconfig-dev libfreetype-dev \
  libharfbuzz-dev libdbus-1-dev mesa-vulkan-drivers libvulkan1 libx11-6 libasound2t64 python3 nodejs unzip xdg-user-dirs xdg-utils \
  gnome-keyring libsecret-1-0 libsecret-tools zenity squashfs-tools fuse3 fonts-dejavu-core fonts-liberation fonts-noto-color-emoji ca-certificates > /root/setup.log 2>&1 || { tail -5 /root/setup.log; exit 1; }
id tester > /dev/null 2>&1 || useradd -m -s /bin/bash tester # no password: only WSL itself can start it
printf '[boot]\nsystemd=true\n[user]\ndefault=tester\n' > /etc/wsl.conf
node --version; gcc --version | head -1; dpkg -l | awk '/mesa-vulkan-drivers|libwayland-dev/ {print $2, $3}'; df -h / | tail -1
