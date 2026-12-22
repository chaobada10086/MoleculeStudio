"""Compare Python and DLL paths on the same images, alternating execution order."""
import sys
from pathlib import Path
from time import perf_counter
import numpy as np

def run(runtime, images):
    sys.path.insert(0, str(runtime.resolve()))
    import ocsr_geometry as g
    import ocsr_native as native
    assert native._bonds and native._join, "Build OcsrGeometry.dll in the runtime first"
    model = g.Geometry()
    impl = [(g._python_join_contours,g._python_bonds),(native.native_join,native.native_bonds)]
    original = g.join_contours,g._extract_bonds
    def track(fn, stats):
        def call(*args):
            start = perf_counter()
            result = fn(*args)
            stats[1] += perf_counter()-start
            assert result is not None, fn.__name__
            return result
        return call
    totals = np.zeros((2,2))
    try:
        model.recognize(str(images[0]))
        for i,path in enumerate(images):
            outputs = []
            times = np.zeros_like(totals)
            for mode in (i%2,1-i%2):
                g.join_contours, g._extract_bonds = [track(fn,times[mode]) for fn in impl[mode]]
                start = perf_counter()
                result = model.recognize(str(path))
                times[mode,0] = perf_counter()-start
                outputs.append((result['molfile'],result['bonds']))
            assert outputs[0] == outputs[1], path
            totals += times
            print(path.name, times.round(5).tolist(),flush=True)
    finally:
        g.join_contours,g._extract_bonds = original
    print('Python vs C++ [geometry seconds, kernel seconds]',totals.tolist())
    print('speedup', totals[0]/totals[1])

if __name__ == '__main__':
    if len(sys.argv)<3:
        sys.exit('Usage: bench_ocsr_native.py runtime_dir image.png [more images...]')
    run(Path(sys.argv[1]),[Path(path) for path in sys.argv[2:]])
