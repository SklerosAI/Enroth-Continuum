#!/bin/bash
#$ -N mm6-refedit
#$ -q gpu
#$ -l gpu_card=1
#$ -t 1-383
#$ -tc 16
#$ -pe smp 16
#$ -j y
#$ -cwd
#$ -o logs/$JOB_NAME.$TASK_ID.log
# Submit from a bundle directory with qsub -t 1-<boards> -v BUNDLE=<that directory> mm6-array.sh.
# One task per board in boards.json: a sprite family, or up to ten textures.
set -euo pipefail
ROOT="/groups/bsavoie2/$USER/mm6-refedit"
export HF_HOME="$ROOT/hf" HF_HUB_OFFLINE=1
module load python/3.12.15
source "$ROOT/venv/bin/activate"
export OMP_NUM_THREADS=16
BUNDLE="${BUNDLE:-$ROOT/bundle}"
python "$BUNDLE/render_worker.py" "$BUNDLE"
