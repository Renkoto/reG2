# The MAP's buttons as keys of frame J's metal (zoom in, zoom out, and a blank one the game draws the player's arrow on),
# at 1x and 2x. No game data needed.
# usage: python3 -I make_buttons.py <out dir>
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from mm_lib import Canvas, hexrgb, sd_rrect, profile_round, downsample, quantize, shade_hard

W, H = 30, 22
GUNMETAL = hexrgb('#6a6052')


def button(glyph):
    c = Canvas(W, H)
    body = sd_rrect(c, 0.5, 0.5, W - 0.5, H - 0.5, 4)
    c.paint(body < 0, hexrgb('#3a2b1e'), spec=0.9, shin=45, height=profile_round(np.minimum(-body, 2.5), 5.0, 3.0)
            + np.where(-body > 2.5, 3.0, 0))
    face = sd_rrect(c, 3.5, 3.5, W - 3.5, H - 3.5, 2.5)
    c.paint((face >= 0) & (face < 1.0), GUNMETAL, spec=1.3, shin=60, height=2.6)
    c.paint(face < 0, hexrgb('#1c1610'), spec=0.6, shin=30, height=2.0)
    cx, cy, arm, half = W / 2, H / 2, 5.5, 1.3
    bars = []
    if glyph in ('plus', 'minus'):
        bars.append(sd_rrect(c, cx - arm, cy - half, cx + arm, cy + half, 0.6))
    if glyph == 'plus':
        bars.append(sd_rrect(c, cx - half, cy - arm, cx + half, cy + arm, 0.6))
    for sd in bars:
        c.paint(sd < 0, hexrgb('#e8e2d0'), spec=1.0, shin=40, height=2.0 + profile_round(np.minimum(-sd, 0.8), 1.6, 1.0))
    c.alpha[body < 0] = 1
    return shade_hard(c), c.alpha


def main(out):
    os.makedirs(out, exist_ok=True)
    for glyph in ('plus', 'minus', 'blank'):
        rgb, alpha = button(glyph)
        for s in (1, 2):
            quantize(downsample(rgb, alpha, s), 48).save(os.path.join(out, 'button_%s_%dx.png' % (glyph, s)))


if __name__ == '__main__':
    main(sys.argv[1])
