#!/usr/bin/env sh
# Fetches pinned third-party sources. They are not stored in this repository.
set -eu
cd "$(dirname "$0")"

LVGL_VERSION=v9.6.0
CJSON_VERSION=v1.7.19
LUA_VERSION=v5.4.8

fetch() { # name url tag
  if [ -f "$1/.version" ] && [ "$(cat "$1/.version")" = "$3" ]; then return; fi
  rm -rf "$1"
  git -c advice.detachedHead=false clone --quiet --depth 1 --branch "$3" "$2" "$1"
  rm -rf "$1/.git"
  echo "$3" > "$1/.version"
}

fetch lvgl https://github.com/lvgl/lvgl "$LVGL_VERSION"
fetch cjson https://github.com/DaveGamble/cJSON "$CJSON_VERSION"
fetch lua https://github.com/lua/lua "$LUA_VERSION"
echo "third-party sources ready"
