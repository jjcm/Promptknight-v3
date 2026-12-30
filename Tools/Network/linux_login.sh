#!/bin/bash
# Exercise only a fresh Secret Service on a private bus. No existing wallet
# or game profile is ever used. The test payload is unrelated to a login.
set -eu
umask 077
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror Tools/Network/linux_login.cpp -ldl -o "$tmp/check"
env -i HOME="$tmp" PATH=/usr/bin:/bin XDG_RUNTIME_DIR="$tmp" XDG_DATA_HOME="$tmp/data" XDG_CONFIG_HOME="$tmp/config" \
  dbus-run-session -- bash -eu <<'PK_VAULT'
cd "$HOME"
head -c 32 /dev/urandom | base64 | tr -d '\n' | gnome-keyring-daemon --unlock --components=secrets >/dev/null
for i in {1..20}; do
  if gdbus call --session --dest org.freedesktop.secrets --object-path /org/freedesktop/secrets --method org.freedesktop.Secret.Service.ReadAlias default 2>/dev/null | grep -q '/collection/'; then break; fi
  sleep .1
done
slot=$(tr -d '-' </proc/sys/kernel/random/uuid)
other=$(tr -d '-' </proc/sys/kernel/random/uuid)
./check "$slot" empty
test "$(./check "$slot" write)" = "saved desktop"
./check "$other" empty
./check "$slot" read
./check "$slot" clear
./check "$slot" empty
echo 'Separate process startup, isolated lookup and sign-out passed'
export DBUS_SESSION_BUS_ADDRESS="unix:path=$HOME/absent"
case "$(./check "$other" write)" in
  "saved login") ./check "$other" read; ./check "$other" clear; ./check "$other" empty; echo 'Kernel session fallback passed';;
  "session only") ./check "$other" empty; echo 'No kernel session keyring available, correctly using memory only';;
  *) exit 4;;
esac
PK_VAULT
