#!/bin/bash
# Mac side, detached: every ten minutes pull finished CRC renders for each game straight onto the SSD, finish them and
# refresh that game's review board. A game is done when every render is back or its array has drained.
# Logs to artifacts/crc-collect.log. Create artifacts/crc-collect.STOP to end it early.
set -uo pipefail
REPO=/Users/tburton2/Desktop/Repos/Enroth-Continuum
D=/Volumes/EnrothDev/Enroth-Continuum
T=$D/tools/claude-local-images
LOG=$D/artifacts/crc-collect.log
PY=$T/mflux-venv/bin/python
cd "$REPO" || exit 1
while true; do
  [ -e "$D/artifacts/crc-collect.STOP" ] && { echo "$(date) stopped by STOP file" >> "$LOG"; exit 0; }
  if ! /sbin/mount | grep -q ' on /Volumes/EnrothDev '; then
    echo "$(date) SSD image not mounted, waiting" >> "$LOG"; sleep 600; continue  # Never write renders to the internal disk.
  fi
  finished=0
  for GAME in mm6 mm7 mm8; do
    OUT=$D/artifacts/$GAME/reference-edit-batch
    [ -e "$OUT/review-project/BUILT" ] && { finished=$((finished+1)); continue; }
    bash "$T/crc/crc-sync.sh" down "$GAME" >> "$LOG" 2>&1 || { echo "$(date) $GAME download failed, CRC connection may be down" >> "$LOG"; continue; }
    result=$(python3 tools/dev-on-ssd.py -- "$PY" -I "$T/mm6-sprite-batch.py" import --game "$GAME" 2>&1 | tail -1)
    echo "$(date) $GAME $result" >> "$LOG"
    if ! echo "$result" | grep -q '"imported": 0,'; then  # Refresh the board whenever new renders arrived.
      python3 tools/dev-on-ssd.py -- "$PY" -I "$T/mm6-sprite-batch.py" review --game "$GAME" >> "$LOG" 2>&1 &&
        (cd "$OUT/review-project/gallery" && /opt/anaconda3/bin/python build_catalog.py > /dev/null 2>> "$LOG") &&
        echo "$(date) $GAME review board refreshed" >> "$LOG"
    fi
    queued=$(ssh -o BatchMode=yes crcfe01 "qstat -j refedit-$GAME > /dev/null 2>&1 && echo 1 || echo 0" 2>/dev/null | tail -1)  # qstat's table truncates job names.
    if echo "$result" | grep -q '"missing": 0' || { [ "$queued" = 0 ] && [ -e "$OUT/review-project/gallery/catalog.js" ]; }; then
      date > "$OUT/review-project/BUILT"; echo "$(date) $GAME finished: $result" >> "$LOG"
    fi
  done
  [ "$finished" -eq 3 ] && { echo "$(date) all review boards built" >> "$LOG"; exit 0; }
  sleep 600
done
