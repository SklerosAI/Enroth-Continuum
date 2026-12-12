#!/bin/bash
#$ -N mm6-refedit-timing
#$ -q long
#$ -pe smp 16
#$ -j y
#$ -cwd
#$ -o logs/$JOB_NAME.log
# Timing test: the first sprite of board 4 (the ogre family) on 16 CPU cores.
set -euo pipefail
ROOT="/groups/bsavoie2/$USER/mm6-refedit"
export HF_HOME="$ROOT/hf" HF_HUB_OFFLINE=1
module load python/3.12.15
source "$ROOT/venv/bin/activate"
export OMP_NUM_THREADS=16
/usr/bin/time -v python "$ROOT/bundle/render_worker.py" "$ROOT/bundle" --task 4 --limit 1
