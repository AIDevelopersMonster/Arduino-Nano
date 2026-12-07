"""Host-only tests. Synthetic CSV is never called a physical capture."""
import sys
import tempfile
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"service"))
from core import choose_ctc,preset_commands,measure_csv
class CoreTests(unittest.TestCase):
    def test_ctc_all(self):
        for t in range(5):
            p,cmd=preset_commands(t,1000)
            self.assertAlmostEqual(p["expected_hz"],1000)
            self.assertEqual(cmd[:2],["STOP","H 3"])
            self.assertEqual(cmd[-1],"L")
            self.assertEqual(p["output"],"B" if t>=3 else "A")
    def test_shared_output_port_gate(self):
        for timer in range(5):
            _, commands=preset_commands(timer,1000)
            if timer>=3:
                self.assertIn("M 43 4 4",commands)
                self.assertLess(commands.index("M 43 4 4"),commands.index("M 42 4 4"))
                self.assertLess(commands.index("M 42 4 4"),commands.index("L"))
            else:
                self.assertNotIn("M 43 4 4",commands)
    def test_bad_frequency(self):
        for hz in (0, float("nan"), 100000, "1000"):
            with self.assertRaises(ValueError):choose_ctc(0,hz)
    def test_csv(self):
        rows=["Time [s],Channel 0,Channel 7","0,0,0","0.1,0,1"]
        for i in range(20):
            rows.append(f"{0.11+i*.001:.6f},1,1")
            rows.append(f"{0.1105+i*.001:.6f},0,1")
        rows.append("0.14,0,0")
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"digital.csv";p.write_text("\n".join(rows))
            r=measure_csv(p,0)
            self.assertEqual(r["status"],"MEASURED")
            self.assertAlmostEqual(r["frequency_hz"],1000)
            self.assertAlmostEqual(r["duty_percent"],50)
            p.write_text("Time [s],Channel 0,Channel 7\n0,0,0\n1,0,0\n")
            self.assertEqual(measure_csv(p,0)["status"],"NOT_VERIFIED")
if __name__=="__main__":unittest.main()
