#!/bin/sh
set -eu
# Resolve the launcher even when the installation path contains spaces.
root=$(dirname -- "$(readlink -f -- "$0")")
# On a first launch with no cache directory, the NVIDIA Vulkan driver can
# discard pipelines Unreal just compiled. Make caching possible before it loads.
cache_home=${XDG_CACHE_HOME:-}
if [ -z "$cache_home" ] && [ -n "${HOME:-}" ]; then
    cache_home="$HOME/.cache"
fi
case "$cache_home" in
    /*)
        if [ ! -d "$cache_home" ]; then
            (umask 077; mkdir -p -- "$cache_home") 2>/dev/null || :
        fi
        ;;
esac
exec "$root/PromptsNight/Binaries/Linux/PromptsNight-Linux-Shipping" PromptsNight "$@"
