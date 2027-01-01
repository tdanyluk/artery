#!/bin/bash
# On Linux, after linux/link.sh for both programs or after build.sh: packs them into one file that runs without being installed.
# usage: appimage.sh [out]      Needs squashfs-tools (linux/setup.sh) and .work/linux/runtime-x86_64 (linux/runtime.sh).
set -e
root=$(cd "$(dirname "$0")/.." && pwd); app=${ARTERY_OUT:-~/artery}; out=${1:-$root/dist/Artery-x86_64.AppImage}; dir=$(mktemp -d); trap 'rm -rf $dir' EXIT
chmod 755 $dir; mkdir -p $dir/app/engine $dir/app/ffmpeg $dir/app/reader
install -s $app/Artery $app/libwgpu_native.so $dir/app/
install -s $app/engine/blood-browser $dir/app/engine/
install -m644 $app/ffmpeg/* $dir/app/ffmpeg/
install -m644 $root/reader/* $dir/app/reader/
install -m644 $root/adverts/list.txt $dir/app/engine/adverts.txt
install -m644 $root/engine/LICENSE $dir/app/engine/LICENSE
# Everybody's notices have to go with the program. build.cmd copies the same ones.
mkdir -p $dir/app/licenses
install -m644 $root/engine/pkg/awstls/vendor/linux-x64/licenses/* $dir/app/engine/
install -m644 $root/LICENSE $dir/app/licenses/Artery.txt
install -m644 $root/engine/THIRD-PARTY.md $dir/app/licenses/engine.md
install -m644 $root/engine/UNICODE-LICENSE.txt $dir/app/licenses/Unicode.txt
install -m644 $root/engine/packaging/blood-notices.md $dir/app/licenses/engine-blood.md
install -m644 $root/engine/pkg/webcrypto/LICENSE $dir/app/licenses/engine-webcrypto.txt
install -m644 $root/engine/pkg/avif/NOTICE $dir/app/licenses/engine-avif.txt
install -m644 $root/engine/pkg/fonts/OFL.txt $dir/app/licenses/engine-font.txt
blood=$root/.tools/linux/b28; [ -d $blood ] || blood=$root/.tools/b28
install -m644 $blood/THIRD-PARTY-NOTICES.md $dir/app/licenses/window-blood.md
install -m755 $root/linux/menu.sh $dir/app/
install -m644 $root/icon/artery.png $dir/artery.png; ln -s artery.png $dir/.DirIcon
# The file can't be written to, so settings and cookies go where Linux programs keep theirs.
cat > $dir/AppRun <<'RUN'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
if [ -z "$ARTERY_SETTINGS" ]; then
  folder=${XDG_CONFIG_HOME:-$HOME/.config}/artery
  mkdir -p -m 700 "$folder" && export ARTERY_SETTINGS="$folder/settings.json"
fi
case $1 in
  --add-to-menu) exec "$here/app/menu.sh" add ;;
  --remove-from-menu) exec "$here/app/menu.sh" remove ;;
esac
exec "$here/app/Artery" "$@"
RUN
chmod 755 $dir/AppRun
cat > $dir/artery.desktop <<'ENTRY'
[Desktop Entry]
Type=Application
Name=Artery
Comment=A browser powered by Blood Browser
Exec=Artery %u
Icon=artery
StartupWMClass=Artery
Categories=Network;WebBrowser;
MimeType=text/html;x-scheme-handler/http;x-scheme-handler/https;
Actions=private;agents;

[Desktop Action private]
Name=New private window
Exec=Artery --private

[Desktop Action agents]
Name=Artery for agents
Exec=Artery --agents
ENTRY
mksquashfs $dir $dir.squash -root-owned -noappend -comp zstd -quiet -no-progress
cat $root/.work/linux/runtime-x86_64 $dir.squash > $dir.image; rm $dir.squash
mkdir -p "$(dirname "$out")"; mv $dir.image "$out"; chmod 755 "$out"; ls -la "$out"; sha256sum "$out"
