import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import therm_gui as tg  # noqa: E402


class ThermProtocolTests(unittest.TestCase):
    def test_normalize_port(self):
        self.assertEqual(tg.normalize_port("4"), "COM4")
        self.assertEqual(tg.normalize_port("com9"), "COM9")
        self.assertEqual(tg.normalize_port("/dev/ttyUSB0"), "/dev/ttyUSB0")

    def test_parse_state(self):
        ln = "STATE RUN PID 1H PWM SRC=PLANT PROG=OFF FLT=NONE TEMP=34.77 SP=40.00 OUT1=66.0 OUT2=0.0 P1=660 P2=0 ACT=1 BLK=0 P=78.5 I=1.9 D=-14.4 ADC=512 T=6410"
        k, d = tg.parse_line(ln)
        self.assertEqual(k, "STATE")
        self.assertTrue(d["running"])
        self.assertEqual(d["ctrl"], "PID")
        self.assertEqual(d["topology"], "1H")
        self.assertAlmostEqual(d["temp_c"], 34.77)
        self.assertAlmostEqual(d["out1"], 66.0)
        self.assertAlmostEqual(d["d_term"], -14.4)
        self.assertTrue(d["act"])

    def test_parse_diag(self):
        ln = "DIAG VCC=5012mV MCUT=27.4C ADC8=294 ADC1=531 B=3950 R0=10000 KP=12.00 KI=0.400 KD=4.00 TS=200 WIN=4 DEL=0/0/0/2 RTC=16:30:01 STEPS=12"
        k, d = tg.parse_line(ln)
        self.assertEqual(k, "DIAG")
        self.assertEqual(d["vcc_mv"], 5012)
        self.assertEqual(d["adc8"], 294)
        self.assertAlmostEqual(d["mcu_temp_c"], 27.4)

    def test_parse_atune_done(self):
        ln = "EV ATUNE_DONE Ku=41.63 Tu=1.60 ZN=24.98/31.221/5.00 TL=18.92/5.375/4.81"
        k, d = tg.parse_line(ln)
        self.assertEqual(k, "ATUNE_DONE")
        self.assertAlmostEqual(d["ku"], 41.63)
        self.assertAlmostEqual(d["tl"][0], 18.92)

    def test_find_sketch_dir(self):
        p = tg.find_sketch_dir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        self.assertTrue(p.endswith("NANO_P03_ThermostatPID"))


if __name__ == "__main__":
    unittest.main()
