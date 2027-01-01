#!/bin/bash
# macOS launcher (item 53): play.bat's settings for halogen-desktop (MoltenVK window).
# Fast path by default: host clock vblanks and native engine meshes (VU1 mesh program skipped).
# Picture: the Vulkan renderer (HALOGEN_GPU_DRAW=1); F9 switches to paraLLEl-GS (the original).
# HALOGEN_PLAY_ORIGINAL=1 runs the original path (guest clock, exact VU1). VU1 thread on.
# HALOGEN_FPS_MODE=60 (auto or 30 to override). First arg "kelethin" loads card s10 slot 0.
# Paths: HALOGEN_ROOT (repo with bin/disc), HALOGEN_EXE, HALOGEN_SAVES (default oracle/saves).
here="$(cd "$(dirname "$0")" && pwd)"
root="${HALOGEN_ROOT:-$(cd "$here/../.." && pwd)}"
exe="${HALOGEN_EXE:-$root/build-desktop/halogen-desktop}"
saves="${HALOGEN_SAVES:-$root/oracle/saves}"
if [ -z "$HALOGEN_PLAY_ORIGINAL" ]; then
  export HALOGEN_HOSTCLOCK="${HALOGEN_HOSTCLOCK:-1}"
  export HALOGEN_ENGINE_DRAW="${HALOGEN_ENGINE_DRAW:-replace}"
  export HALOGEN_GPU_DRAW="${HALOGEN_GPU_DRAW:-1}"
  export HALOGEN_VU1_THREAD="${HALOGEN_VU1_THREAD:-1}"
fi
export HALOGEN_FPS_MODE="${HALOGEN_FPS_MODE:-60}"
case "$1" in
  kelethin) shift; set -- --load-save "$saves/s10:0" "$@" ;;
  cave) shift; set -- --load-save "$saves/s04:1" "$@" ;;
esac
# Vulkan: the LunarG SDK's loader and MoltenVK ICD; HALOGEN_MAC_ICD=kosmickrisp: Mesa's ICD.
sdk="${VULKAN_SDK:-$(ls -d "$HOME"/VulkanSDK/*/macOS 2>/dev/null | sort -V | tail -1)}"
if [ -d "$sdk/lib" ]; then
  export DYLD_LIBRARY_PATH="$sdk/lib${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
  icd="$sdk/share/vulkan/icd.d/MoltenVK_icd.json"
  [ "$HALOGEN_MAC_ICD" = kosmickrisp ] && icd="$sdk/share/vulkan/icd.d/libkosmickrisp_icd.json"
  export VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-$icd}"
fi
cd "$root" || exit 1
exec "$exe" "$root/bin/disc/SLUS_205.65" --cd-root "$root/bin/disc" "$@"
