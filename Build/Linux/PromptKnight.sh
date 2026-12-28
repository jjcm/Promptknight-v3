#!/bin/sh
set -eu
# Resolve the launcher even when the installation path contains spaces.
root=$(dirname -- "$(readlink -f -- "$0")")
exec "$root/PromptsNight/Binaries/Linux/PromptsNight-Linux-Shipping" PromptsNight "$@"
