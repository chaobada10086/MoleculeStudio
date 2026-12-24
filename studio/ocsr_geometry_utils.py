"""Pure geometry helper functions extracted from ocsr_geometry.py."""
import cv2
import numpy as np


def glyph(a):
    """Crop a binary glyph mask to its tight bounding box and normalize to (24, 32)."""
    y, x = np.nonzero(a)
    a = a[y.min():y.max() + 1, x.min():x.max() + 1]
    return cv2.resize(a.astype(np.float32), (24, 32), interpolation=cv2.INTER_AREA), a.shape[1] / a.shape[0]


def margin_text(stats, shape, L):
    """Exclude long, detached caption rows at the top or bottom of a drawing."""
    out = np.zeros(len(stats), bool)
    if L < 28 or len(stats) < 50:
        return out
    x, y, w, h, _ = stats.T
    for at_margin in (y + h < 1.1 * L, y > shape[0] - 1.1 * L):
        ids = np.flatnonzero(at_margin & (h > .15 * L) & (h < .65 * L) & (w < .63 * L))
        ids = ids[np.argsort(x[ids])]
        if len(ids) < 9:
            continue
        breaks = np.where(x[ids[1:]] - (x + w)[ids[:-1]] > .34 * L)[0] + 1
        for run in np.split(ids, breaks):
            if len(run) < 9 or np.ptp((y + h * .5)[run]) > .24 * L:
                continue
            left, right = x[run].min(), (x + w)[run].max()
            top, bottom = y[run].min(), (y + h)[run].max()
            if right - left < 2.65 * L:
                continue
            inside = (x >= left) & (x + w <= right) & (y >= top - .14 * L) & (y + h <= bottom + .14 * L)
            near = (x + w > left - .32 * L) & (x < right + .32 * L) & (y + h > top - .32 * L) & (y < bottom + .32 * L)
            if not (near & ~inside)[1:].any():
                out |= inside
    return out
