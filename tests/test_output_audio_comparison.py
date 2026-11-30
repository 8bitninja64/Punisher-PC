"""Numerical alignment checks for retained-output comparisons; no sound device."""
import sys
from pathlib import Path
import unittest
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from compare_output_audio import match,waveform_match


class OutputAlignmentTests(unittest.TestCase):
    def test_known_delay_and_gain(self):
        rng=np.random.default_rng(482)
        query=rng.uniform(20,200,4000)
        reference=np.concatenate((rng.uniform(0,10,1352),query*3.5,rng.uniform(0,10,500)))
        result=match(reference,query)
        self.assertEqual(result['reference_start_seconds'],1.352)
        self.assertGreater(result['correlation'],.999999999)

    def test_silence_and_unrelated_control(self):
        rng=np.random.default_rng(483)
        self.assertIsNone(match(rng.random(7000),np.zeros(4000)))
        self.assertLess(match(rng.random(7000),rng.random(4000))['correlation'],.1)

    def test_stereo_sample_refinement(self):
        rng=np.random.default_rng(484);query=rng.normal(size=(4800,2))
        reference=np.concatenate((np.zeros((533,2)),query*.8,np.zeros((200,2))))
        result=waveform_match(reference,query,520)
        self.assertEqual(result['reference_start_seconds'],533/48000)
        self.assertAlmostEqual(result['least_squares_gain'],.8)
        self.assertLess(result['residual_rms'],1e-12)


if __name__=='__main__': unittest.main()
