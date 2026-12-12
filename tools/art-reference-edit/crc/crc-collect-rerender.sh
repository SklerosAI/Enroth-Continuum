#!/bin/bash
# Mac side, detached: every ten minutes pull finished CRC re-renders for one game onto the SSD, finish them over the
# earlier renders and refresh that game's review board. Exits once the array has drained and everything is imported.
# Usage: crc-collect-rerender.sh mm6. Logs to artifacts/crc-collect-rerender.log. Create artifacts/crc-collect.STOP to end it.
set -uo pipefail
GAME="${1:?usage: $0 mm6|mm7|mm8}"
REPO=/Users/tburton2/Desktop/Repos/Enroth-Continuum
D=/Volumes/EnrothDev/Enroth-Continuum
T=$D/tools/claude-local-images
LOG=$D/artifacts/crc-collect-rerender.log
PY=$T/mflux-venv/bin/python
OUT=$D/artifacts/$GAME/reference-edit-batch
cd "$REPO" || exit 1
while true; do
  [ -e "$D/artifacts/crc-collect.STOP" ] && { echo "$(date) stopped by STOP file" >> "$LOG"; exit 0; }
  if ! /sbin/mount | grep -q ' on /Volumes/EnrothDev '; then
    echo "$(date) SSD image not mounted, waiting" >> "$LOG"; sleep 600; continue  # Never write renders to the internal disk.
  fi
  queued=$(ssh -o BatchMode=yes crcfe01 "qstat -j refedit-$GAME-rr > /dev/null 2>&1 && echo 1 || echo 0" 2>/dev/null | tail -1)
  if bash "$T/crc/crc-sync.sh" down "$GAME" rerender >> "$LOG" 2>&1; then
    result=$(python3 tools/dev-on-ssd.py -- "$PY" -I "$T/mm6-sprite-batch.py" import --game "$GAME" --rerender 2>&1 | tail -1)
    echo "$(date) $GAME rerender $result" >> "$LOG"
    if ! echo "$result" | grep -q '"imported": 0,'; then
      python3 tools/dev-on-ssd.py -- "$PY" -I "$T/mm6-sprite-batch.py" review --game "$GAME" >> "$LOG" 2>&1 &&
        (cd "$OUT/review-project/gallery" && /opt/anaconda3/bin/python build_catalog.py > /dev/null 2>> "$LOG") &&
        echo "$(date) $GAME review board refreshed" >> "$LOG"
    fi
    [ "$queued" = 0 ] && { echo "$(date) $GAME rerender array drained, collector done" >> "$LOG"; exit 0; }
  else
    echo "$(date) $GAME rerender download failed, CRC connection may be down" >> "$LOG"
  fi
  sleep 600
done
