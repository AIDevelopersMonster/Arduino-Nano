"""Synthetic parser/logic checks, never hardware evidence."""
import csv,importlib.util,tempfile,unittest,sys,types,zipfile,json,hashlib
from unittest.mock import patch
from pathlib import Path
from decimal import Decimal
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location("pwm",ROOT/"service/server.py")
pwm=importlib.util.module_from_spec(spec);spec.loader.exec_module(pwm)
class Test(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.p=Path(self.tmp.name)/"digital.csv"
    def tearDown(self):self.tmp.cleanup()
    def write(self,edge):
        with self.p.open("w",newline="") as f:
            w=csv.writer(f);w.writerow(["Time [s]"]+["Channel "+str(i) for i in range(8)])
            for t,level in edge:w.writerow([str(Decimal(t)/2_000_000),level,0,0,0,0,0,0,0])
    def periodic(self,e,count=140,wrong=False):
        t=round(e["period_us"]*2);h=round(e["high_us"]*2)
        if wrong:h+=16
        rows=[(0,0)]
        for i in range(count+1):
            start=10+i*t;rows+=[(start,1),(start+h,0)]
        return rows
    def test_all_pwm_cases(self):
        for case in ["H1","H2","H3","H4","H6","H9","H10"]:
            with self.subTest(case=case):
                e=pwm.expected(case);self.write(self.periodic(e))
                m=pwm.analyze(self.p,e,2_000_000);self.assertEqual(m["status"],"PASS_SELECTED_WAVEFORM")
                self.assertAlmostEqual(m["high_us"]["mean"],e["high_us"])
    def test_constant(self):
        for case,level in [("H5A",1),("H5B",0)]:
            e=pwm.expected(case);self.write([(0,level)])
            self.assertEqual(pwm.analyze(self.p,e,2_000_000)["status"],"PASS_NO_TRANSITIONS_IN_TIMED_CAPTURE")
            self.write([(0,level),(100,1-level)])
            with self.assertRaises(RuntimeError):pwm.analyze(self.p,e,2_000_000)
    def test_ddr_stop_no_claim(self):
        for case in ("H7","H8"):
            self.write([(0,1),(100,0)])
            self.assertEqual(pwm.analyze(self.p,pwm.expected(case),2_000_000)["status"],"PIN_LEVEL_NOT_ASSERTED")
    def test_wrong_width(self):
        e=pwm.expected("H2");self.write(self.periodic(e,wrong=True))
        with self.assertRaises(RuntimeError):pwm.analyze(self.p,e,2_000_000)
    def test_too_few_periods(self):
        e=pwm.expected("H4");self.write(self.periodic(e,count=50))
        with self.assertRaises(RuntimeError):pwm.analyze(self.p,e,2_000_000)
    def test_missing_pulse(self):
        e=pwm.expected("H4");rows=self.periodic(e);del rows[21:23];self.write(rows)
        with self.assertRaises(RuntimeError):pwm.analyze(self.p,e,2_000_000)
    def test_readback(self):
        for case in pwm.CASES:
            e=pwm.expected(case)
            r=pwm.check_snap(f'{e["com"]*64+3} {pwm.CS[e["n"]]} {e["ocr"]} {e["ddr"]} 0 0 7',e)
            self.assertEqual(r["ocr0a"],e["ocr"])
            with self.assertRaises(RuntimeError):pwm.check_snap("0 0 0 0 0 0 0",e)
        pwm.check_snap("0 0 127 0 0 0 0",pwm.expected("H8"),True)
    def test_csv_errors(self):
        self.write([(1,1)])
        with self.assertRaises(RuntimeError):pwm.parse_csv(self.p,2_000_000)
        self.write([(0,1),(10,0),(10,1)])
        with self.assertRaises(RuntimeError):pwm.parse_csv(self.p,2_000_000)
    def test_case_mapping(self):
        self.assertEqual(pwm.expected("H4")["high_us"],4)
        self.assertEqual(pwm.expected("H10")["duty"],.50390625)
        self.assertEqual(pwm.expected("H6")["period_us"],128)

    def test_batch_archive_synthetic(self):
        # Mock transport and capture integration. Never leave mock results in runs.
        root=Path(self.tmp.name)/"lab";(root/"firmware").mkdir(parents=True)
        for file in ("monitor.hex","build-info.json"):(root/"firmware"/file).write_text("synthetic")
        (root/"FLASH_VERIFIED_SHA256.txt").write_text("synthetic")
        class MockMonitor:
            def __init__(self):
                self.ser=types.SimpleNamespace(port="SYNTHETIC")
                self.info={"info":"SYNTHETIC","version":"MOCK"}
                self.log=[];self.snapshot="0 0 0 0 0 0 0"; self.high=0
            def request(self,cmd):
                self.log.append({"mock":cmd})
                if cmd=="STOP":self.snapshot="0 0 0 0 0 0 0";return ""
                if cmd=="SNAP":return self.snapshot
                n,o,c,d=map(int,cmd.split()[2:])
                self.high=(o+1 if c==2 else 255-o)*n//8
                self.period=256*n//8
                self.snapshot=f"{c*64+3} {pwm.CS[n]} {o} {d} 0 0 0"
                return self.snapshot
        mon=MockMonitor()
        test=self
        class Cap:
            def __enter__(self):return self
            def __exit__(self,*args):pass
            def wait(self):pass
            def save_capture(self,filepath):Path(filepath).write_text("MOCK NOTE: not a real SAL")
            def export_raw_data_csv(self,directory,digital_channels):
                rows=[(0,0)]
                for i in range(141):
                    t=10+mon.period*i;rows.extend([(t,1),(t+mon.high,0)])
                with (Path(directory)/"digital.csv").open("w",newline="") as f:
                    w=csv.writer(f);w.writerow(["Time [s]"]+["Channel "+str(i) for i in range(8)])
                    for t,v in rows:w.writerow([str(Decimal(t)/2_000_000),v,0,0,0,0,0,0,0])
        class M:
            def __enter__(self):return self
            def __exit__(self,*args):pass
            def get_devices(self,**kwargs):return [types.SimpleNamespace(device_id="MOCK",is_simulation=False)]
            def start_capture(self,**kwargs):return Cap()
        stub=types.SimpleNamespace(Manager=types.SimpleNamespace(connect=lambda **kw:M()),
             LogicDeviceConfiguration=lambda **kw:kw,CaptureConfiguration=lambda **kw:kw,TimedCaptureMode=lambda **kw:kw)
        with patch.object(pwm,"ROOT",root),patch.object(pwm,"MON",mon),patch.object(pwm,"BUILD",{"artifacts":{"monitor.hex":"synthetic"}}),patch.dict(sys.modules,{"saleae":types.SimpleNamespace(automation=stub)}),patch.object(pwm.time,"sleep",lambda s:None):
            result=pwm.archive_run(["H1","H4"])
            self.assertEqual(result["report"]["status"],"PASS_SELECTED_SCOPE")
            with zipfile.ZipFile(result["archive"]) as z:
                self.assertIsNone(z.testzip())
                for case in ("H1","H4"):
                    for name in ("capture.sal","digital.csv","uart.json","report.json"):
                        self.assertIn(f"{case}/{name}",z.namelist())
                for line in z.read("SHA256SUMS.txt").decode().splitlines():
                    digest,name=line.split("  ",1);self.assertEqual(digest,hashlib.sha256(z.read(name)).hexdigest())

if __name__=="__main__":unittest.main()
