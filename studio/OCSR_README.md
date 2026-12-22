# OCSR
The default vector-geometry recognizer uses OpenCV, Pillow, NumPy and RDKit from the local Python environment. Five compact OpenCV DNN detectors trained on synthetic glyphs and lines complement contour tracing. Keep ocsr_glyphs.onnx, ocsr_junctions.onnx, ocsr_formula.onnx, ocsr_sequence.onnx and ocsr_indices.onnx next to the Python service. Without the glyph or junction detector the algorithm uses contours alone. The formula, variable-length text and R index readers are optional. The five ONNX files total about 2.42 MB. V15 reads additional condensed formulas, checks printed terminal groups and uses bond strokes to resolve some overlapping endpoints, wedges and imine stereochemistry. V16 improves printed R subscripts, bonds next to stacked NH labels, long silicon-oxygen bonds and overlapping bond strokes. V17 reads numbered R groups at unlabelled endpoints, traces wavy single bonds and distinguishes detached reaction arrows from carbon fragments. The recognizer checks for periodic print screens, re-evaluates some fragmented results at a second resolution and flags affected results for review. Shaded chair projections and long macrocycle bonds are flagged for manual review. Geometry does not import Torch or require MolScribe. Select a single clear structure and review the overlay, especially element labels, short bonds and crossings. Wedge direction is estimated from stroke width and dash spacing. Verify stereochemistry manually. Only a limited set of charges, isotope labels and abbreviations is supported. The service accepts backend="geometry" or backend="model". Hold Shift when clicking the recognition button to use the optional MolScribe backend.

Optional MolScribe image/PDF recognition. Install the matching OCSR add-on beside the Core package. Models and licensing are described in ocsr_runtime/models/MODELS.json. Recognition is offline; verify the resulting structure. Runtime caches and recognition records are user data and must never be published.
## Optional native contour and bond extraction

The Windows build compiles `ocsr_native.cpp` as `OcsrGeometry.dll` alongside
`ocsr_native.py`. The library reconnects interrupted contours, groups strokes,
samples bond order and merges endpoints. OpenCV detection, graph repairs and
export still use the original pipeline. Set `MOLECULE_STUDIO_OCSR_PYTHON=1`
before launching the worker to compare against the reference implementation.
A missing or incompatible DLL also selects the reference path.

Use the runtime Python interpreter with NumPy, OpenCV and RDKit. From the
repository root, replace RUNTIME with the built Studio directory and choose
an empty temporary directory for FIXTURES.

```text
python studio/tools/test_geometry_ocsr.py FIXTURES
python studio/tools/test_ocsr_native.py RUNTIME
python studio/tools/bench_ocsr_native.py RUNTIME FIXTURES/0.png FIXTURES/1.png
```

The benchmark warms up first, alternates the two paths and checks molfile
and bond equality. Kernel timings are a subset of geometry timings. Neither
includes the service's overlay generation or CDXML export.
