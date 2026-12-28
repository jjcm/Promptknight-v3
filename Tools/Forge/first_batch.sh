#!/usr/bin/env bash
# The only large GPU consumer at each step exits before the next starts.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p logs
bash Tools/Forge/film.sh first.list >logs/initial.log 2>&1
bash Tools/Forge/train.sh people coils paws2 wings >logs/readers.log 2>&1
bash Tools/Forge/film.sh second.list >logs/next.log 2>&1
