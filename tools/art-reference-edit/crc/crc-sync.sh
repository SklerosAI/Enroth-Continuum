#!/bin/bash
# Mac side, run with the SSD mounted. Usage: crc-sync.sh up|down|submit mm6|mm7|mm8
#   up      send the game's bundle and the worker scripts to the Savoie group space on CRC
#   down    fetch finished raw renders straight into the game's bundle on the SSD
#   submit  submit the game's 16-core CPU array, one task per board, at most 100 at once
set -euo pipefail
HOST=crcfe01
GAME="${2:?usage: $0 up|down|submit mm6|mm7|mm8}"
B="/Volumes/EnrothDev/Enroth-Continuum/artifacts/$GAME/reference-edit-batch/crc-bundle"
C=/Volumes/EnrothDev/Enroth-Continuum/tools/claude-local-images/crc
[ -f "$B/boards.json" ] || { echo "Mount the SSD and export the $GAME bundle first"; exit 1; }
ROOT=/groups/bsavoie2/tburton2/mm6-refedit
DIR="$ROOT/bundle"; [ "$GAME" = mm6 ] || DIR="$ROOT/bundle-$GAME"
case "$1" in
  up)
    ssh "$HOST" "mkdir -p $DIR/logs"
    rsync -a --stats "$B/manifest.jsonl" "$B/inputs" "$B/boards.json" "$C/render_worker.py" "$C/mm6-array.sh" \
      "$C/mm6-array-cpu.sh" "$C/mm6-timing-cpu.sh" "$HOST:$DIR/"
    ;;
  down)
    mkdir -p "$B/raw"
    rsync -a --stats --exclude='*.partial.png' "$HOST:$DIR/raw/" "$B/raw/"
    ;;
  submit)
    TASKS=$(python3 -c "import json,sys;print(len(json.load(open(sys.argv[1]))))" "$B/boards.json")
    ssh "$HOST" "cd $DIR && qsub -N refedit-$GAME -t 1-$TASKS -v BUNDLE=$DIR mm6-array-cpu.sh"
    ;;
  *) echo "usage: $0 up|down|submit mm6|mm7|mm8"; exit 2 ;;
esac
