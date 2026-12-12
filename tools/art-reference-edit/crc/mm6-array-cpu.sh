#!/bin/bash
#$ -N mm6-refedit-cpu
#$ -q long
#$ -t 1-383
#$ -tc 100
#$ -pe smp 16
#$ -j y
#$ -cwd
#$ -o logs/$JOB_NAME.$TASK_ID.log
# Submit with crc-sync.sh submit <game>, which sets -t to the bundle's board count and BUNDLE to its folder.
# One task per board in boards.json: a sprite family, or up to ten textures.
set -euo pipefail
ROOT="/groups/bsavoie2/$USER/mm6-refedit"
export HF_HOME="$ROOT/hf" HF_HUB_OFFLINE=1
module load python/3.12.15
source "$ROOT/venv/bin/activate"
export OMP_NUM_THREADS=16
BUNDLE="${BUNDLE:-$ROOT/bundle}"
python "$BUNDLE/render_worker.py" "$BUNDLE"
