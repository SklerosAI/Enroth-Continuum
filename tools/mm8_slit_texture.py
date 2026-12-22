#!/usr/bin/env python3
"""Draws the plaster texture that `gameplay.fix_mm8_necromancers_guild_slit` puts on two bare faces of MM8's d19.

The texture is drawn from seeded noise, so a rerun draws it again, and the script reads no game file. Its size, mean
colour, contrast and grain match the plaster ceiling next to the slit, so the slit reads as part of that ceiling. The
size also puts it in the same texture array as that ceiling.

Usage: mm8_slit_texture.py <output .png>
"""

import sys

import numpy as np
from PIL import Image

WIDTH, HEIGHT = 128, 256
MEAN_RGB = np.array([133.0, 131.0, 128.6])  # Mean and spread of the neighbouring ceiling, measured in the MM8 data.
SPREAD = 11.6
SEED = 19


def band_noise(rng, low, high, slope):
    """Periodic noise whose power falls off as frequency^-slope between two frequencies in cycles per pixel."""
    white = rng.standard_normal((HEIGHT, WIDTH))
    fy = np.fft.fftfreq(HEIGHT)[:, None]
    fx = np.fft.fftfreq(WIDTH)[None, :]
    radius = np.hypot(fx, fy)
    gain = np.where((radius >= low) & (radius <= high), np.maximum(radius, 1e-6) ** (-slope / 2), 0.0)
    result = np.real(np.fft.ifft2(np.fft.fft2(white) * gain))
    return result / result.std()


def texture():
    rng = np.random.default_rng(SEED)
    height = band_noise(rng, 0.03, 0.45, 2.5)
    height += 0.5 * np.minimum(band_noise(rng, 0.15, 0.5, 0.0) + 1.8, 0.0)  # Sparse small pits in the plaster.
    shade = height - np.roll(np.roll(height, 1, axis=0), 1, axis=1)  # Lit from the upper left, wraps at the edges.
    albedo = band_noise(rng, 0.004, 0.03, 2.0)
    value = shade + 0.1 * albedo
    value = (value - value.mean()) / value.std()
    rgb = MEAN_RGB[None, None, :] + SPREAD * value[:, :, None] * (MEAN_RGB / MEAN_RGB.mean())[None, None, :]
    return np.clip(np.rint(rgb), 0, 255).astype(np.uint8)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    Image.fromarray(texture(), 'RGB').save(sys.argv[1], optimize=True)


if __name__ == '__main__':
    main()
