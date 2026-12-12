#!/usr/bin/env python3
"""Renders one board of the MM6 reference-edit manifest with FLUX.2 Klein 4B, on a CUDA GPU if one is visible, else CPU.

Each render writes raw/<id>.png and raw/<id>.json. Existing pairs are skipped, so a rerun resumes the shard.
"""
import argparse, datetime, json, os, socket, time
from pathlib import Path

import torch
from diffusers import Flux2KleinPipeline
from PIL import Image

MODEL = 'black-forest-labs/FLUX.2-klein-4B'
SEED = 610101
STEPS = 4


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('bundle', type=Path)
    parser.add_argument('--task', type=int, default=int(task) if (task := os.environ.get('SGE_TASK_ID', '1')).isdigit() else 1)  # Grid Engine sets 'undefined' outside arrays.
    parser.add_argument('--limit', type=int)
    args = parser.parse_args()
    raw = args.bundle / 'raw'
    raw.mkdir(exist_ok=True)
    lines = [json.loads(line) for line in (args.bundle / 'manifest.jsonl').read_text().splitlines()]
    board = json.loads((args.bundle / 'boards.json').read_text())[args.task - 1]  # A sprite family or part of one, or up to ten textures.
    wanted = {m['id']: m for m in lines}
    todo = [wanted[i] for i in board['ids'] if not (raw / f'{i}.json').exists()][:args.limit]
    print(json.dumps({'task': args.task, 'board': board['board'], 'pending': len(todo)}), flush=True)
    if not todo:
        return
    load = time.monotonic()
    pipe = Flux2KleinPipeline.from_pretrained(MODEL, torch_dtype=torch.bfloat16)
    if torch.cuda.is_available():
        device, gpu = 'cuda', torch.cuda.get_device_name(0)
        if torch.cuda.get_device_properties(0).total_memory < 20 * 1024**3:
            pipe.enable_model_cpu_offload()  # Transformer and Qwen3 text encoder together need about 17 GB in bf16.
        else:
            pipe.to('cuda')
    else:
        device, gpu = 'cpu', f"cpu x{os.environ.get('NSLOTS', os.cpu_count())}"
        torch.set_num_threads(int(os.environ.get('NSLOTS', os.cpu_count())))
    print(json.dumps({'device': gpu, 'load_seconds': round(time.monotonic() - load, 1)}), flush=True)
    for m in todo:
        started, start = now(), time.monotonic()
        image = pipe(image=[Image.open(args.bundle / 'inputs' / f"{m['id']}.png").convert('RGB')], prompt=m['prompt'],
                     width=m['width'], height=m['height'], num_inference_steps=STEPS, guidance_scale=1.0,
                     generator=torch.Generator(device).manual_seed(SEED)).images[0]
        partial = raw / f"{m['id']}.partial.png"
        image.save(partial)
        partial.rename(raw / f"{m['id']}.png")
        meta = {'id': m['id'], 'model': f'{MODEL} bf16 (diffusers)', 'host': socket.gethostname(), 'gpu': gpu,
                'started_utc': started, 'ended_utc': now(), 'elapsed_seconds': round(time.monotonic() - start, 2)}
        (raw / f"{m['id']}.json").write_text(json.dumps(meta) + '\n')
        print(json.dumps({k: meta[k] for k in ['id', 'gpu', 'elapsed_seconds']}), flush=True)


if __name__ == '__main__':
    main()
