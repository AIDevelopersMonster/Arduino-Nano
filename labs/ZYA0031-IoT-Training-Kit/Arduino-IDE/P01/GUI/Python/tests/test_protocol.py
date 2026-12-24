import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import traffic_gui as tg  # noqa: E402


class ProtocolTests(unittest.TestCase):
    def test_normalize_port(self):
        self.assertEqual(tg.normalize_port("4"), "COM4")
        self.assertEqual(tg.normalize_port("com12"), "COM12")
        self.assertEqual(tg.normalize_port(" COM4 "), "COM4")
        self.assertEqual(tg.normalize_port("/dev/ttyUSB0"), "/dev/ttyUSB0")
        self.assertEqual(tg.normalize_port(""), "")

    def test_parse_state(self):
        ln = "STATE TICK AUTO GREEN 001 CNT=0/4 OCR1A=62499 BASE=1000 R=4:2:2:1 BLINK=3x400 IRQ RAW=7 IGN=1 ACC=6 DROP=0 T=1234"
        kind, d = tg.parse_line(ln)
        self.assertEqual(kind, "STATE")
        self.assertEqual(d["engine"], "TICK")
        self.assertEqual(d["bits"], "001")
        self.assertEqual(d["ratio"], (4, 2, 2, 1))
        self.assertEqual(d["ocr1a"], 62499)
        self.assertEqual(d["raw"], 7)
        self.assertEqual(d["ign"], 1)
        self.assertEqual(d["acc"], 6)
        self.assertEqual(d["t_ms"], 1234)

    def test_parse_ev_and_bounce(self):
        k1, d1 = tg.parse_line("EV GREEN_BLINK 001 STEP=1/6 OCR1A=24999 T=4400")
        self.assertEqual(k1, "EV")
        self.assertEqual(d1["phase"], "GREEN_BLINK")
        self.assertEqual(d1["step"], 1)
        self.assertEqual(d1["target"], 6)

        k2, d2 = tg.parse_line("BOUNCE RAW=9 IGN=3 DT=12MS T=5000")
        self.assertEqual(k2, "BOUNCE")
        self.assertEqual(d2["dt_ms"], 12)
        self.assertEqual(d2["ign"], 3)

    def test_timing_preview_limits(self):
        ok1, msg1 = tg.calc_timing_preview("TICK", 1000, (4, 2, 2, 1))
        self.assertTrue(ok1)
        self.assertIn("OCR1A=62499", msg1)
        ok2, _ = tg.calc_timing_preview("DIRECT", 1000, (8, 4, 4, 2))
        self.assertFalse(ok2)

    def test_decode_console_bytes(self):
        self.assertEqual(tg.decode_console_bytes("Версия: 1.5.2".encode("utf-8")), "Версия: 1.5.2")
        self.assertEqual(tg.decode_console_bytes("Не удается найти файл.".encode("cp1251")), "Не удается найти файл.")


if __name__ == "__main__":
    unittest.main()
