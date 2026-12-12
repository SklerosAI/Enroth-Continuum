"""Fourth comparison: FLUX.2 Klein reference edit, conditioned directly on each original sprite.

Usage: reference-edit-runner.py [--gallery-only]
Renders serially under the shared gpu-render.lock, skips subjects with a completed receipt,
then writes comparison-4way.png and comparison-4way.html beside the original gallery.
"""
import datetime, fcntl, hashlib, json, os, subprocess, sys, time
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

D = Path('/Volumes/EnrothDev/Enroth-Continuum')
T = D / 'tools/claude-local-images'
R = D / 'artifacts/mm6/local-flux-comparison-20261211'
E = R / 'reference-edit'
SEED = 610101
STEPS = 4
BACKGROUND = (120, 120, 120)
SUBJECTS = {  # Output sizes keep each sprite's aspect at roughly 4x its height, in multiples of 16.
    'minotaur': (1024, 960),
    'death-knight': (672, 1024),
    'female-barbarian': (480, 1200),
    'female-druid': (704, 1120),
}
NAMES = {'minotaur': 'Minotaur', 'death-knight': 'Death Knight', 'female-barbarian': 'Female barbarian',
         'female-druid': 'Female druid'}
TEXT_ENGINES = ['drawthings', 'mflux', 'sdcpp']
TEXT_SUBJECTS = ['female-druid']  # The first three subjects' text renders come from the original nine-sample controller.
PRODUCTION = D / 'artifacts/mm6/full-graphics-8up-2026-12-09/project/assets/cells'
PRODUCTION_IDS = {'minotaur': 'S02657', 'death-knight': 'S02229', 'female-barbarian': 'S00235',
                  'female-druid': 'S01217'}  # min1fia0, knistaa0, bar1sta0, dru1sta0


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def native_env():
    env = os.environ.copy()
    env.update(json.loads((T / 'environment.json').read_text()))
    env.update(HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1', TOKENIZERS_PARALLELISM='false',
               DRAWTHINGS_MODELS_DIR=str(T / 'models/draw-things'), DRAWTHINGS_API_KEY='')
    return env


def prepare_input(subject, size):
    src = Image.open(R / 'references' / f'{subject}-original-front.png').convert('RGBA')
    w, h = size
    scale = min(w * 0.92 / src.width, h * 0.92 / src.height)
    big = src.resize((round(src.width * scale), round(src.height * scale)), Image.Resampling.LANCZOS)
    canvas = Image.new('RGBA', size, BACKGROUND + (255,))
    canvas.alpha_composite(big, ((w - big.width) // 2, (h - big.height) // 2))
    out = E / 'inputs' / f'{subject}.png'
    canvas.convert('RGB').save(out)
    return out


def render(subject, size):
    rep = E / 'reports' / f'{subject}.json'
    out = E / 'outputs' / f'{subject}.png'
    if rep.exists() and json.loads(rep.read_text()).get('status') == 'completed' and out.exists():
        return
    ref = prepare_input(subject, size)
    prompt_file = E / 'prompts' / f'{subject}.txt'
    model = json.loads((T / 'models-hf.json').read_text())['mflux_model']
    cmd = [str(T / 'mflux-venv/bin/mflux-generate-flux2-edit'), '--model', model, '--base-model', 'flux2-klein-4b',
           '--quantize', '4', '--compute-precision', 'float16', '--image-paths', str(ref),
           '--width', str(size[0]), '--height', str(size[1]), '--steps', str(STEPS), '--seed', str(SEED),
           '--prompt-file', str(prompt_file), '--output', str(out), '--make-conf']
    rec = {'engine': 'mflux-flux2-edit', 'subject': subject, 'model': 'FLUX.2 Klein 4B', 'precision': 'q4',
           'seed': SEED, 'width': size[0], 'height': size[1], 'reference_input': str(ref),
           'prompt_file': str(prompt_file), 'prompt_sha256': hashlib.sha256(prompt_file.read_bytes()).hexdigest(),
           'command': cmd, 'cloud_rendering': False, 'status': 'waiting-for-gpu-lock', 'queued_utc': now()}
    run_locked(cmd, rec, rep, E / 'reports' / f'{subject}.log', E / 'outputs', out)


def run_locked(cmd, rec, rep, log_path, cwd, out):
    rep.write_text(json.dumps(rec, indent=2) + '\n')
    lock = T / 'gpu-render.lock'
    lock.touch(exist_ok=True)
    with lock.open('r+') as held:
        fcntl.flock(held, fcntl.LOCK_EX)  # The sdcpp batch and the MCP adapter take the same lock per render.
        rec.update(status='running', started_utc=now())
        rep.write_text(json.dumps(rec, indent=2) + '\n')
        start = time.monotonic()
        with log_path.open('w') as log:
            code = subprocess.call(cmd, cwd=cwd, env=native_env(), stdout=log, stderr=subprocess.STDOUT)
    rec.update(returncode=code, elapsed_seconds=round(time.monotonic() - start, 2), ended_utc=now(),
               status='completed' if code == 0 and out.exists() else 'failed')
    if out.exists():
        rec['output_sha256'] = hashlib.sha256(out.read_bytes()).hexdigest()
    rep.write_text(json.dumps(rec, indent=2) + '\n')
    print(json.dumps({k: rec.get(k) for k in ['engine', 'subject', 'status', 'elapsed_seconds', 'returncode']}), flush=True)


def render_text(engine, subject):
    """Text-only render matching the nine-sample comparison's command, seed and 512x768 canvas."""
    outdir = R / 'outputs' / engine
    outdir.mkdir(parents=True, exist_ok=True)
    rep = R / 'reports' / f'{engine}-{subject}.json'
    out = outdir / f'{subject}.png'
    if rep.exists() and json.loads(rep.read_text()).get('status') == 'completed' and out.exists():
        return
    pf = R / 'prompts' / f'{subject}.txt'
    prompt = pf.read_text().strip()
    files = json.loads((T / 'models-hf.json').read_text())
    if engine == 'mflux':
        cmd = [str(T / 'mflux-venv/bin/mflux-generate-flux2'), '--model', files['mflux_model'], '--base-model', 'flux2-klein-4b',
               '--quantize', '4', '--compute-precision', 'float16', '--width', '512', '--height', '768', '--steps', '4',
               '--seed', str(SEED), '--prompt-file', str(pf), '--output', str(out), '--make-conf']
    elif engine == 'drawthings':
        cmd = [str(T / 'draw-things/draw-things-cli'), 'generate', '--local', '--offline', '--no-download-missing',
               '--models-dir', str(T / 'models/draw-things'), '--model', 'flux_2_klein_4b_q6p.ckpt', '--width', '512',
               '--height', '768', '--steps', '4', '--cfg', '1', '--seed', str(SEED), '--prompt-file', str(pf),
               '--disable-preview', '--output', str(out)]
    else:
        sd = json.loads((T / 'sdcpp-metal.json').read_text())['binary']
        cmd = [sd, '--diffusion-model', files['sd_diffusion'], '--llm', files['sd_text_encoder'], '--vae', files['sd_vae'],
               '--backend', 'metal', '--vae-tiling', '--vae-tile-size', '256x256', '--attn-type', 'flash', '--cfg-scale', '1',
               '--guidance', '1', '--sampling-method', 'euler', '--scheduler', 'flux2', '--steps', '4', '--seed', str(SEED),
               '-W', '512', '-H', '768', '-p', prompt, '-o', str(out), '-b', '1', '--metadata-format', 'json']
    rec = {'engine': engine, 'subject': subject, 'model': 'FLUX.2 Klein 4B', 'precision': 'q6' if engine == 'drawthings' else 'q4',
           'seed': SEED, 'width': 512, 'height': 768, 'prompt_file': str(pf),
           'prompt_sha256': hashlib.sha256(prompt.encode()).hexdigest(), 'command': cmd, 'cloud_rendering': False,
           'requested_by': 'reference-edit-runner.py extra subject', 'status': 'waiting-for-gpu-lock', 'queued_utc': now()}
    run_locked(cmd, rec, rep, R / 'reports' / f'{engine}-{subject}.log', outdir, out)


def fit(im, box):
    im = im.convert('RGBA')
    scale = min(box[0] / im.width, box[1] / im.height)
    resample = Image.Resampling.NEAREST if scale > 1.5 else Image.Resampling.LANCZOS
    im = im.resize((max(1, round(im.width * scale)), max(1, round(im.height * scale))), resample)
    cell = Image.new('RGBA', box, BACKGROUND + (255,))
    cell.alpha_composite(im, ((box[0] - im.width) // 2, (box[1] - im.height) // 2))
    return cell.convert('RGB')


def gallery():
    cols = [('Original sprite', lambda s: R / 'references' / f'{s}-original-front.png'),
            ('Codex production (imagegen)', lambda s: PRODUCTION / f'{PRODUCTION_IDS[s]}.png'),
            ('Draw Things (text)', lambda s: R / 'outputs/drawthings' / f'{s}.png'),
            ('MFLUX (text)', lambda s: R / 'outputs/mflux' / f'{s}.png'),
            ('stable-diffusion.cpp (text)', lambda s: R / 'outputs/sdcpp' / f'{s}.png'),
            ('MFLUX reference edit', lambda s: E / 'outputs' / f'{s}.png')]
    cw, ch, head = 384, 576, 50
    canvas = Image.new('RGB', (cw * len(cols), (ch + head) * len(SUBJECTS)), (24, 27, 31))
    draw = ImageDraw.Draw(canvas)
    try:
        font = ImageFont.truetype('/System/Library/Fonts/Helvetica.ttc', 20)
    except OSError:
        font = ImageFont.load_default()
    cards = []
    for row, subject in enumerate(SUBJECTS):
        for col, (label, path) in enumerate(cols):
            x, y = col * cw, row * (ch + head)
            draw.text((x + 12, y + 6), label, font=font, fill='white')
            draw.text((x + 12, y + 28), NAMES[subject], font=font, fill='white')
            p = path(subject)
            if p.exists():
                canvas.paste(fit(Image.open(p), (cw, ch)), (x, y + head))
                rel = os.path.relpath(p, R)
                cards.append(f'<article><h2>{label} · {NAMES[subject]}</h2><a href="{rel}"><img src="{rel}" alt="{label} {NAMES[subject]}"></a></article>')
            else:
                draw.text((x + 20, y + 200), 'not rendered yet', font=font, fill='#bfc4cc')
                cards.append(f'<article><h2>{label} · {NAMES[subject]}</h2><div class="pending">not rendered yet</div></article>')
    canvas.save(R / 'comparison-4way.png')
    page = ('<!doctype html><html lang="en"><meta charset="utf-8"><title>Local FLUX comparison with reference edit</title>'
            '<style>body{font:16px system-ui;background:#181b1f;color:#f4f4f4;margin:24px}'
            'main{display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:14px}h2{font-size:14px}'
            'img{display:block;width:100%;height:auto;background:#787878;image-rendering:auto}'
            '.pending{aspect-ratio:2/3;background:#333;display:grid;place-content:center}</style>'
            '<h1>Text-prompted renders versus reference-conditioned edit</h1>'
            '<p>Codex production frames came from the built-in image service with Claude-authored prompts. The three local '
            'text columns were rendered from Claude-written text only. The last column feeds each original sprite directly '
            'to FLUX.2 Klein 4B as the reference image. Nothing here replaces game art.</p>'
            f'<main>{"".join(cards)}</main><p>Updated {now()}.</p></html>')
    (R / 'comparison-4way.html').write_text(page)
    print(json.dumps({'gallery': str(R / 'comparison-4way.png')}), flush=True)


if __name__ == '__main__':
    if '--gallery-only' not in sys.argv:
        for subject in TEXT_SUBJECTS:
            for engine in TEXT_ENGINES:
                render_text(engine, subject)
        for subject, size in SUBJECTS.items():
            render(subject, size)
    gallery()
