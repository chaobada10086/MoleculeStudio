import unittest
from ai_vector import knots

class VectorTests(unittest.TestCase):
    def test_relative(self):
        p,c,z=knots('m1 2 3 4 h5 v6 q3 4 5 6 t5 6z')
        self.assertTrue(z)
        self.assertEqual(p[-1],[19,24])
        self.assertEqual(len(c),2)

    def test_circle(self):
        p,c,z=knots('M0 0 A20 20 0 1 1 40 0 a20 20 0 1 1 -40 0Z')
        self.assertEqual(p[0],p[-1])
        for i,(x,y) in enumerate(p):
            if i not in c:self.assertAlmostEqual(abs(complex(x-20,y)),20,delta=.03)

    def test_invalid(self):
        for d in ['M0 0 L1','M0 0 M1 1','M0 0 X1 2','M0 0 L1e999 0',
                  'M0 0 A1 2 3 5 6 7 8','M0 0'+' L1 2'*129]:
            with self.assertRaises(ValueError):knots(d)

    def test_action(self):
        from ai_assistant import DrawingTools
        t=DrawingTools({})
        t.call('draw_path',dict(d='M0 0 C0 40 20 60 40 40 S60 0 80 20Z',
                                fill='#ABCDEF',gradient_end='#223355'))
        self.assertEqual(t.actions[-1].get('gradient_end'),'#223355')
        self.assertTrue(any(p.get('control') for p in t.actions[-1]))

if __name__=='__main__':unittest.main()
