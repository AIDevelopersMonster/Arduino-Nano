import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import night_gui as ng  # noqa: E402


class NightProtocolTests(unittest.TestCase):
    def test_normalize_port(self):
        self.assertEqual(ng.normalize_port("4"), "COM4")
        self.assertEqual(ng.normalize_port("com11"), "COM11")
        self.assertEqual(ng.normalize_port("/dev/ttyUSB0"), "/dev/ttyUSB0")

    def test_parse_state(self):
        ln = "STATE SMART DAY_AUTO GREEN 001 SLP=PWRDOWN POL=AND NIGHT=0 DARK=0 RTCN=1 LDR=864 TH=300/450 RTC=22:52:52 WIN=22-6 CYC=0/2 BASE=1000 BEEP=0 WDT=0 WAKES=0 T=1"
        k, d = ng.parse_line(ln)
        self.assertEqual(k, "STATE")
        self.assertEqual(d["op_mode"], "SMART")
        self.assertEqual(d["policy"], "AND")
        self.assertEqual(d["ldr_val"], 864)
        self.assertEqual(d["th_dark"], 300)
        self.assertEqual(d["th_light"], 450)
        self.assertTrue(d["rtc_night"])
        self.assertFalse(d["is_night"])

    def test_parse_sensor(self):
        ln = "SENSOR RAW=865 LDR=150 SIMLDR=150 DARK=1 TH=300/450 RTC=OK 2026-12-25 05:30:00 SIMH=-1 RTCN=1 WIN=22-6 POL=AND NIGHT=1 T=4200"
        k, d = ng.parse_line(ln)
        self.assertEqual(k, "SENSOR")
        self.assertEqual(d["raw_ldr"], 865)
        self.assertEqual(d["ldr_val"], 150)
        self.assertEqual(d["sim_ldr"], 150)
        self.assertEqual(d["rtc_status"], "OK")
        self.assertEqual(d["rtc_date"], "2026-12-25")
        self.assertTrue(d["is_night"])

    def test_parse_sleep_and_wake(self):
        k1, d1 = ng.parse_line("EV SLEEP_ENTER PWRDOWN LDR=150 NIGHT=1 T=2593")
        self.assertEqual(k1, "SLEEP_ENTER")
        self.assertEqual(d1["sleep_type"], "PWRDOWN")
        k2, d2 = ng.parse_line("EV WAKE UART HOLD=5000 T=3100")
        self.assertEqual(k2, "WAKE")
        self.assertEqual(d2["source"], "UART")

    def test_calc_ldr_thresholds(self):
        ok, td, tl, _ = ng.calc_ldr_thresholds(200, 860)
        self.assertTrue(ok)
        self.assertEqual(td, 431)
        self.assertEqual(tl, 629)
        ok_bad, _, _, _ = ng.calc_ldr_thresholds(500, 510)
        self.assertFalse(ok_bad)

    def test_find_sketch_dir(self):
        p = ng.find_sketch_dir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        self.assertTrue(p.endswith("NANO_P02_NightSleep"))


if __name__ == "__main__":
    unittest.main()
