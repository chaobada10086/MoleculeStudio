"""Unit tests for pure OCSR geometry helpers extracted to ocsr_geometry_utils.py (R15)."""
from pathlib import Path
import sys
import numpy as np

STUDIO_DIR = Path(__file__).resolve().parents[1]
if str(STUDIO_DIR) not in sys.path:
    sys.path.insert(0, str(STUDIO_DIR))

import ocsr_geometry_utils as utils
import ocsr_geometry as geom


def test_glyph_tight_crop_and_aspect():
    canvas = np.zeros((60, 60), dtype=np.uint8)
    canvas[10:30, 15:25] = 1  # height=20, width=10 -> aspect=0.5
    resized, aspect = utils.glyph(canvas)
    assert resized.shape == (32, 24), resized.shape
    assert resized.dtype == np.float32
    assert abs(aspect - 0.5) < 1e-6, aspect
    assert float(resized.min()) == 1.0 and float(resized.max()) == 1.0
    # Re-exported symbol in ocsr_geometry must be the exact same function.
    assert geom.glyph is utils.glyph


def test_margin_text_excludes_detached_top_caption():
    L = 40.0
    shape = (400, 600)
    # Row 0 is background in OpenCV connectedComponentsWithStats convention.
    rows = [[0, 0, shape[1], shape[0], shape[0] * shape[1]]]
    # 12 small glyph boxes forming a detached horizontal caption near the top margin.
    for i in range(12):
        rows.append([40 + i * 16, 12, 10, 14, 140])
    # 40 body components well below the top margin so len(stats) >= 50.
    for i in range(40):
        rows.append([60 + (i % 10) * 40, 140 + (i // 10) * 45, 24, 24, 576])
    stats = np.array(rows, dtype=np.int32)

    mask = utils.margin_text(stats, shape, L)
    assert mask.shape == (len(stats),)
    assert mask[1:13].all(), f"Expected top caption glyphs excluded, got {mask[1:13]}"
    assert not mask[13:].any(), "Body structure components must not be excluded"
    assert geom.margin_text is utils.margin_text

    # Short bond length L < 28 or small component count returns all False.
    assert not utils.margin_text(stats, shape, 20.0).any()
    assert not utils.margin_text(stats[:20], shape, L).any()


def main():
    test_glyph_tight_crop_and_aspect()
    test_margin_text_excludes_detached_top_caption()
    print("ALL OCSR GEOMETRY UTILS TESTS PASSED!")


if __name__ == "__main__":
    main()
