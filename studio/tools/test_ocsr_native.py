"""Deterministic parity checks for the two optional Windows OCSR kernels."""
from pathlib import Path
import sys
import numpy as np


def run(runtime):
    sys.path.insert(0, str(runtime.resolve()))
    import ocsr_geometry as g
    import ocsr_native as native
    assert native._bonds and native._join, 'Expected a native build'
    rng = np.random.default_rng(2417)
    lines = np.array([[[10,60],[52,60]],[[68,60],[110,60]],[[60,10],[60,110]]],float)
    for n in (2,3):
        trial = lines[:n].copy()
        lengths = np.linalg.norm(trial[:,1]-trial[:,0],axis=1)
        actual = native.native_join(trial, lengths, 100)
        expected = g._python_join_contours(trial, lengths, 100)
        for a,b in zip(actual,expected):
            np.testing.assert_allclose(a,b,atol=1e-9,rtol=0)
    for i in range(100):
        # Co-directed, reversed and diverging edges, with printed halogen labels.
        mask = np.zeros((128,160),np.uint8)
        mask[60:65,25:126] = 1
        if i%3:
            mask[70:73,25:126] = 1
        if i%3==2:
            mask[50:53,25:126] = 1
        trial = np.array([[[25,60],[125,60]],[[125,64],[25,64]],
                          [[25,70],[125,70]],[[25,50],[125,50]],
                          [[25,60],[125,80]]],float)
        trial += rng.uniform(-1,1,trial.shape)
        trial = trial[rng.permutation(len(trial))]
        lengths = np.linalg.norm(trial[:,1]-trial[:,0],axis=1)
        labels = [(np.array([14.,62.]),'Cl',20.,1.)] if i%2 else []
        args = trial,lengths,100.,mask,labels
        expected = g._python_bonds(*args)
        actual = native.native_bonds(*args)
        assert actual is not None and expected[1:]==actual[1:]
        np.testing.assert_allclose(expected[0],actual[0],atol=1e-9,rtol=0)
    print('OCSR native parity passed')


if __name__ == '__main__':
    run(Path(sys.argv[1]))
