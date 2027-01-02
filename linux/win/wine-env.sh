# Sourced by run-wine.sh and test/wine.sh, with $root set to the repository: a Wine folder of Artery's own, made once
# (it never touches ~/.wine, and `wineserver -k` ends all that runs in it), and drawing with Mesa alone (lavapipe), so
# that the NVIDIA card stays asleep.
# Wine's own D3D12 (vkd3d) can't run the window's DXIL shaders. ARTERY_VKD3D names a vkd3d-proton folder (with x64/)
# whose d3d12.dll and d3d12core.dll are taken instead, in this Wine folder alone.
export WINEPREFIX=$root/.work/win/wine WINEDEBUG=${WINEDEBUG:--all} WINEDLLOVERRIDES='mscoree,mshtml=' WINEARCH=win64
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
export __GLX_VENDOR_LIBRARY_NAME=mesa WGPU_BACKEND=vulkan LIBGL_ALWAYS_SOFTWARE=1

wine_ready() {
  [ -d "$WINEPREFIX" ] || { echo '  making the Wine folder, once'; wineboot -i > /dev/null 2>&1; wineserver -w; }
  if [ -z "$ARTERY_VKD3D" ]; then export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d12,d3d12core=b"; return; fi
  cp "$ARTERY_VKD3D"/x64/d3d12.dll "$ARTERY_VKD3D"/x64/d3d12core.dll "$WINEPREFIX"/drive_c/windows/system32/
  export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d12,d3d12core=n"
}
