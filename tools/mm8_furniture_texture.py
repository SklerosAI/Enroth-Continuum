#!/usr/bin/env python3
"""Generate the original tileable oak bitmap for the MM8 Necromancers' Guild dormitories.

Usage: mm8_furniture_texture.py <output.png>
"""

import sys

import numpy as np
from PIL import Image

SIZE = 128
SEED = 37019
MEAN_RGB = np.array([89.38, 62.98, 27.55])
SPREAD_RGB = np.array([18.06, 15.66, 11.87])


def grain_noise(rng, across, along):
    """Smooth periodic noise with independent scales across and along the grain."""
    frequency = np.fft.fftfreq(SIZE)
    gain = np.exp(-0.5 * ((frequency[None, :] / across) ** 2 + (frequency[:, None] / along) ** 2))
    noise = np.fft.ifft2(np.fft.fft2(rng.standard_normal((SIZE, SIZE))) * gain).real
    return (noise - noise.mean()) / noise.std()


def texture():
    rng = np.random.default_rng(SEED)
    broad = grain_noise(rng, 0.045, 0.012)
    fibers = grain_noise(rng, 0.31, 0.028)
    warp = grain_noise(rng, 0.016, 0.014)
    columns = np.arange(SIZE)[None, :] + 2.0 * warp
    left = np.floor(columns).astype(int)
    fraction = columns - left
    rows = np.arange(SIZE)[:, None]

    grain = 0.55 * broad + 0.65 * fibers - 0.55 * np.maximum(fibers - 0.65, 0)
    value = (1 - fraction) * grain[rows, left % SIZE] + fraction * grain[rows, (left + 1) % SIZE]
    value += 0.32 * rng.standard_normal((SIZE, SIZE))
    value = (value - value.mean()) / value.std()
    rgb = MEAN_RGB + value[:, :, None] * SPREAD_RGB
    return np.clip(np.rint(rgb), 0, 255).astype(np.uint8)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    Image.fromarray(texture(), 'RGB').save(sys.argv[1], optimize=True)


if __name__ == '__main__':
    main()
