#!/usr/bin/env bash
# Requires bubblewrap, Xvfb, software Vulkan and Pillow. No player login or GPU access.
set -euo pipefail
umask 077
ulimit -c 0
package=$(realpath -e "${1:?Path to extracted PromptKnight folder}")
out=$(realpath -e "${2:?Empty QA directory}")
inputs=$(realpath -e "${3:?Private synthetic input folder}")
shift 3
test -x "$package/PromptKnight.sh"
test -f "$inputs/cast.json"
test -z "$(ls -A "$out")"
mkdir "$out/profile"
program=$(dirname "$(realpath -e "$0")")/actor_crossplay.py
exec bwrap --new-session --die-with-parent --unshare-net --unshare-pid \
    --ro-bind /usr /usr --ro-bind /etc /etc --ro-bind /sys /sys \
    --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
    --proc /proc --dev /dev --tmpfs /var --dir /var/lib/xkb --tmpfs /tmp --dir /tmp/.X11-unix --tmpfs /dev/shm \
    --ro-bind "$package" /release --ro-bind "$inputs" /inputs \
    --ro-bind "$program" /test.py --bind "$out" /qa --chdir /qa \
    --clearenv --setenv HOME /qa/profile --setenv PATH /usr/bin:/bin \
    --setenv XDG_RUNTIME_DIR /qa --setenv SDL_VIDEODRIVER x11 \
    --setenv SDL_VIDEO_DRIVER x11 --setenv LP_NUM_THREADS 4 \
    --setenv VK_DRIVER_FILES /usr/share/vulkan/icd.d/lvp_icd.json \
    --setenv VK_ICD_FILENAMES /usr/share/vulkan/icd.d/lvp_icd.json \
    --setenv __EGL_VENDOR_LIBRARY_FILENAMES /usr/share/glvnd/egl_vendor.d/50_mesa.json \
    --setenv LIBGL_ALWAYS_SOFTWARE 1 --setenv LANG C.UTF-8 \
    /usr/bin/xvfb-run -e /qa/x11.log -a -s '-screen 0 1280x720x24 -extension GLX -nolisten tcp' \
    /usr/bin/python3 -B -I -u /test.py linux "$@"
