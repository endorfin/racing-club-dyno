#!/usr/bin/env bash
# ./build.sh    builds into dist/: update, first install, version.txt
set -euo pipefail
cd "$(dirname "$0")"

# A newer core may move the partitions or the bootloader; boards in the field depend on both.
CORE=esp32:esp32@3.3.4
LIBS=("LovyanGFX@1.3.2" "NimBLE-Arduino@2.5.2" "ArduinoJson@7.4.3")
APP_MAX=$((0x1e0000))

export ARDUINO_DIRECTORIES_USER="$PWD/.arduino"
sketch=firmware/dyno
version=$(cat version.txt)

{
  printf 'static const char PAGE[] = R"page('
  cat "$sketch/page.html"
  printf ')page";\n'
} >"$sketch/src/page.h"
{
  printf 'static const char SIGNING_KEY[] =\n'
  sed 's/.*/  "&\\n"/' firmware/signing-key.pub.pem
  printf '  ;\n'
} >"$sketch/src/signing_key.h"

if ! arduino-cli core list | grep -q "^esp32:esp32 *${CORE#*@} "; then
  arduino-cli core update-index >/dev/null
  arduino-cli core install "$CORE" >/dev/null
fi
for lib in "${LIBS[@]}"; do
  grep -qs "^version=${lib#*@}" ".arduino/libraries/${lib%@*}/library.properties" || arduino-cli lib install "$lib" >/dev/null
done
nimble="-DCONFIG_BT_NIMBLE_MAX_CONNECTIONS=1 -DCONFIG_BT_NIMBLE_MAX_BONDS=1 -DCONFIG_BT_NIMBLE_ROLE_CENTRAL_DISABLED -DCONFIG_BT_NIMBLE_ROLE_OBSERVER_DISABLED"
arduino-cli compile \
  --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs \
  --build-property "compiler.cpp.extra_flags=-DVERSION=\"$version\" $nimble" \
  --build-property "compiler.c.extra_flags=$nimble" \
  --build-path build/firmware \
  "$sketch"

size=$(wc -c <build/firmware/dyno.ino.bin)
[ "$size" -le "$APP_MAX" ] || { echo "$size bytes do not fit into the $APP_MAX of a partition" >&2; exit 1; }

rm -rf dist
mkdir dist
cp build/firmware/dyno.ino.bin dist/dyno.bin
cp build/firmware/dyno.ino.merged.bin dist/dyno-setup.bin
echo "$version" >dist/version.txt
echo "version $version in dist/, $((size * 100 / APP_MAX)) % of a partition"
