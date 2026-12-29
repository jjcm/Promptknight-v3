#!/usr/bin/env bash
# On a single NVIDIA Linux machine, run the extracted Shipping player on a
# fresh private display. The optional fourth argument names a cold run to
# reuse for "measure". For "focus" supply a frame cap or omit for default.
set -euo pipefail
umask 077
ulimit -c 0
game=$(realpath -e "${1:?Path to extracted PromptKnight}")
out=$(realpath -m "${2:?New output directory}")
mode=${3:-measure}
[[ "$mode" == measure || "$mode" == photos || "$mode" == focus || "$mode" == idle ]]
test -x "$game/PromptKnight.sh"
program=$(dirname "$(realpath -e "$0")")/linux_drop.py
icd=/usr/share/vulkan/icd.d/nvidia_icd.json
test -f "$icd"
mkdir -m 700 -- "$out"
mkdir -m 700 "$out/profile" "$out/run"
printf 'qa:x:%s:%s:Game:/qa/profile:/bin/sh\n' "$(id -u)" "$(id -g)" > "$out/passwd"
printf 'qa:x:%s:\n' "$(id -g)" > "$out/group"
baseline=cold
if [[ "$mode" == focus ]]; then
    baseline=${4:-0}
    [[ "$baseline" =~ ^(0|30|45|60|75|90|120)$ ]]
elif [ -n "${4:-}" ]; then
    prior=$(realpath -e "$4")
    test -s "$prior/cold.txt"
    cache="$prior/profile/.cache/nvidia"
    test -d "$cache"
    test "$(realpath -e "$cache")" = "$cache"
    test -z "$(find "$cache" ! -type f ! -type d -print -quit)"
    test -n "$(find "$cache" -type f -size +0c -print -quit)"
    mkdir "$out/profile/.cache"
    cp -a -- "$cache" "$out/profile/.cache/"
    baseline=warm
fi
# Xvfb needs software GLX. Only the game uses the NVIDIA Vulkan driver.
# Neither the host display socket nor the user's home is visible here.
exec timeout -k 10s 220s bwrap --new-session --die-with-parent \
    --unshare-net --unshare-pid --unshare-ipc \
    --ro-bind /usr /usr --ro-bind /sys /sys --ro-bind /etc/ld.so.cache /etc/ld.so.cache \
    --ro-bind "$out/passwd" /etc/passwd --ro-bind "$out/group" /etc/group \
    --ro-bind /etc/fonts /etc/fonts --ro-bind /etc/alternatives /etc/alternatives \
    --ro-bind /etc/localtime /etc/localtime --ro-bind-try /etc/vulkan /etc/vulkan \
    --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
    --proc /proc --dev /dev --tmpfs /var --dir /var/lib/xkb \
    --tmpfs /tmp --dir /tmp/.X11-unix --tmpfs /dev/shm \
    --dev-bind /dev/nvidia0 /dev/nvidia0 --dev-bind /dev/nvidiactl /dev/nvidiactl \
    --dev-bind /dev/nvidia-uvm /dev/nvidia-uvm --dev-bind /dev/nvidia-modeset /dev/nvidia-modeset \
    --ro-bind "$game" /game --ro-bind "$program" /test.py \
    --ro-bind "$(dirname "$program")/linux_focus.py" /linux_focus.py --bind "$out" /qa --chdir /qa \
    --clearenv --setenv HOME /qa/profile --setenv PATH /usr/bin:/bin \
    --setenv XDG_RUNTIME_DIR /qa/run --setenv XDG_CONFIG_HOME /qa/profile/.config \
    --setenv XDG_DATA_HOME /qa/profile/.local/share \
    --setenv SDL_VIDEODRIVER x11 --setenv SDL_VIDEO_DRIVER x11 --setenv LANG C.UTF-8 \
    --setenv VK_DRIVER_FILES "$icd" --setenv VK_ICD_FILENAMES "$icd" \
    --setenv __EGL_VENDOR_LIBRARY_FILENAMES /usr/share/glvnd/egl_vendor.d/50_mesa.json \
    --setenv LIBGL_ALWAYS_SOFTWARE 1 \
    /usr/bin/xvfb-run -e /qa/x11.log -a -s '-screen 0 1920x1080x24 +extension GLX -nolisten tcp' \
    /usr/bin/python3 -B -u /test.py "$mode" "$baseline"
