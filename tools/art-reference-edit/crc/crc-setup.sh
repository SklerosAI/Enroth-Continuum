#!/bin/bash
# One-time CRC setup on a front end, in the Savoie group space: a Python venv with CUDA PyTorch and diffusers, and the model in the HF cache.
set -euo pipefail
ROOT="/groups/bsavoie2/$USER/mm6-refedit"
mkdir -p "$ROOT/bundle/logs" "$ROOT/hf"
chmod 700 "$ROOT"
module load python/3.12.15
python3 -m venv "$ROOT/venv"
source "$ROOT/venv/bin/activate"
pip install --upgrade pip
pip install torch --index-url https://download.pytorch.org/whl/cu126
pip install 'diffusers==0.43.0' transformers accelerate safetensors sentencepiece pillow
export HF_HOME="$ROOT/hf"
python - <<'PY'
from huggingface_hub import snapshot_download
print(snapshot_download('black-forest-labs/FLUX.2-klein-4B'))
PY
python -c 'import torch, diffusers; print(torch.__version__, diffusers.__version__)'
