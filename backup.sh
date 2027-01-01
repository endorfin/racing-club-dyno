#!/usr/bin/env bash
# ./backup.sh                    saves the whole flash of the connected board into backups/
# ./backup.sh restore [<file>]   writes a backup back to the board it came from
# PORT=… picks the port, BAUD=… the speed, ESPTOOL=… the program
set -euo pipefail
umask 077

fail() {
  echo "$*" >&2
  exit 1
}

usage="Aufruf: ./backup.sh oder ./backup.sh restore [<Datei>]"
mode=${1:-save}
file=${2:-}
case $mode in
  save) [ $# -eq 0 ] || fail "$usage" ;;
  restore) [ $# -le 2 ] || fail "$usage" ;;
  *) fail "$usage" ;;
esac
[ -z "$file" ] || [ -r "$file" ] || fail "Datei nicht gefunden: $file"
[ -z "$file" ] || file=$(cd "$(dirname "$file")" && pwd)/$(basename "$file")
cd "$(dirname "$0")"

shopt -s nullglob
esptool=${ESPTOOL:-$(command -v esptool || true)}
if [ -z "$esptool" ]; then
  for found in ~/Library/Arduino15/packages/esp32/tools/esptool_py/5*/esptool ~/.arduino15/packages/esp32/tools/esptool_py/5*/esptool; do
    esptool=$found
  done
fi
[ -n "$esptool" ] || fail "esptool fehlt. Installieren mit: pipx install esptool"
"$esptool" version 2>/dev/null | grep -Eq '^(esptool v)?([5-9]|[1-9][0-9])\.' || fail "esptool ab Version 5 wird gebraucht: $esptool"

port=${PORT:-}
if [ -z "$port" ]; then
  ports=(/dev/cu.usbserial* /dev/cu.wchusbserial* /dev/cu.usbmodem* /dev/ttyUSB* /dev/ttyACM*)
  [ ${#ports[@]} -gt 0 ] || fail "Kein Board gefunden. Das USB-Kabel muss auch Daten übertragen."
  [ ${#ports[@]} -eq 1 ] || fail "Mehrere Anschlüsse gefunden: ${ports[*]}. Einen wählen mit: PORT=${ports[0]} ./backup.sh"
  port=${ports[0]}
fi

# These boards lose bytes above 115200.
baud=${BAUD:-115200}
block=$((0x40000))
keep="--flash-mode keep --flash-freq keep --flash-size keep"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Without the stub the firmware would start between two blocks and change its settings under the backup.
tool() { "$esptool" --chip esp32 --port "$port" --baud "$baud" --after no-reset-stub "$@" >"$work/log" 2>&1; }
restart() { "$esptool" --chip esp32 --port "$port" --baud "$baud" --after hard-reset read-mac >/dev/null 2>&1 || echo "Das Board einmal aus- und einstecken."; }
give_up() {
  tail -5 "$work/log" >&2
  fail "$*"
}
retry() {
  for _ in 1 2 3 4 5; do
    "$@" && return
    sleep 1
  done
  return 1
}
checksum() { if command -v shasum >/dev/null; then shasum -a 256 "$@"; else sha256sum "$@"; fi; }
bytes() { wc -c <"$1" | tr -d ' '; }

retry tool read-mac || give_up "Keine Verbindung zu $port. BOOT halten, kurz RESET drücken und noch einmal starten."
mac=$(grep -Eio '([0-9a-f]{2}:){5}[0-9a-f]{2}' "$work/log" | head -1 | tr -d ':' | tr 'A-F' 'a-f')
[ -n "$mac" ] || give_up "Die MAC-Adresse des Boards ist nicht lesbar."
echo "Board $mac an $port"

read_block() {
  tool read-flash --no-progress $(($1 * block)) $block "$work/block" && [ "$(bytes "$work/block")" -eq $block ]
}
write_block() {
  tool write-flash $keep --no-progress $(($1 * block)) "$work/block" && grep -q "Hash of data verified" "$work/log"
}

save() {
  local size count i image target
  retry tool flash-id || give_up "Die Größe des Speichers ist nicht lesbar."
  size=$(sed -n 's/.*[Ff]lash size: *\([0-9]*\)MB.*/\1/p' "$work/log" | head -1)
  [ -n "$size" ] || give_up "Die Größe des Speichers ist nicht lesbar."
  count=$((size * 1024 * 1024 / block))
  image=$work/image
  : >"$image"
  for ((i = 0; i < count; i++)); do
    retry read_block $i || give_up "Abbruch beim Lesen von Block $((i + 1)). Anderes Kabel oder anderen Anschluss probieren."
    cat "$work/block" >>"$image"
    echo "gelesen: $((i + 1)) von $count"
  done
  retry tool verify-flash $keep 0 "$image" || give_up "Die Sicherung stimmt nicht mit dem Board überein. Nichts gespeichert."
  mkdir -p backups
  target=$mac-$(date +%Y-%m-%d-%H%M%S).bin
  mv "$image" "backups/$target"
  (cd backups && checksum "$target" >"$target.sha256")
  chmod 400 "backups/$target"
  restart
  echo "Gesichert und mit dem Board verglichen: backups/$target"
  if grep -aq "racing-club-dyno" "backups/$target"; then
    echo "Achtung: Auf dem Board lief schon die Firmware vom Racing Club. Das ist nicht das Original."
  fi
}

restore() {
  local own count i
  if [ -z "$file" ]; then
    own=(backups/"$mac"-*.bin)
    [ ${#own[@]} -gt 0 ] || fail "In backups/ liegt keine Sicherung von diesem Board."
    [ ${#own[@]} -eq 1 ] || fail "Mehrere Sicherungen von diesem Board, bitte eine angeben:"$'\n'"$(printf '  %s\n' "${own[@]}")"
    file=${own[0]}
  fi
  case $(basename "$file") in
    "$mac"-*.bin) ;;
    *) fail "Diese Sicherung gehört nicht zu Board $mac. Nichts geschrieben." ;;
  esac
  [ -r "$file.sha256" ] || fail "Die Prüfsumme fehlt: $file.sha256. Nichts geschrieben."
  (cd "$(dirname "$file")" && checksum -c "$(basename "$file").sha256" >/dev/null 2>&1) || fail "Die Datei ist beschädigt. Nichts geschrieben."
  [ "$(bytes "$file")" -gt 0 ] && [ $(($(bytes "$file") % block)) -eq 0 ] || fail "Die Datei ist keine vollständige Sicherung. Nichts geschrieben."
  count=$(($(bytes "$file") / block))
  for ((i = 0; i < count; i++)); do
    dd if="$file" of="$work/block" bs=$block skip=$i count=1 2>/dev/null
    tool verify-flash $keep $((i * block)) "$work/block" || retry write_block $i ||
      give_up "Abbruch beim Schreiben von Block $((i + 1)). Noch einmal starten, fertige Blöcke werden übersprungen."
    echo "geschrieben: $((i + 1)) von $count"
  done
  retry tool verify-flash $keep 0 "$file" || give_up "Das Board stimmt nicht mit der Sicherung überein. Noch einmal starten."
  restart
  echo "Wiederhergestellt und mit dem Board verglichen: $file"
}

$mode
