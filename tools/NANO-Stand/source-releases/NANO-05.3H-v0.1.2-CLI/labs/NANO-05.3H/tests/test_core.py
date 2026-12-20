"""Synthetic fixtures only, never hardware evidence."""
import csv,importlib.util,tempfile,unittest
from pathlib import Path
p=Path(__file__).resolve().parents[1]/"service"/"server.py"
spec=importlib.util.spec_from_file_location("host",p)
h=importlib.util.module_from_spec(spec);spec.loader.exec_module(h)

class Test(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.path=Path(self.tmp.name)/"digital.csv"
    def tearDown(self):self.tmp.cleanup()
    def steady(self,e,wrong=None,cycles=1600,rate=2_000_000):
        period=e["period_us"]*rate/1e6;high=e["high_us"]*rate/1e6
        with self.path.open("w",newline="") as f:
            w=csv.writer(f);w.writerow(["Time [s]",f'Channel {e["channel"]}']);w.writerow([0,0])
            for i in range(cycles):
                t=10+i*period
                for a,s in ((round(t),1),(round(t+(high/2 if i==wrong else high)),0)):
                    w.writerow([f"{a/rate:.10f}",s])
    def test_mapping(self):
        self.assertEqual(len(h.CASES),20)
        for k,w,a,b,ch in [("H1",3,0x83,3,0),("H2",7,0x23,11,1),("H3",7,0x23,11,5),("H6",14,0x82,25,2),("H7",15,0x23,25,3),("H9",8,0x20,17,6),("H9B",8,0x20,17,6)]:
            e=h.expected(k);self.assertEqual((e["wgm"],e["tccra"],e["tccrb"],e["channel"]),(w,a,b,ch),k)
        self.assertEqual(h.expected("H9")["port_latch"],1)
        self.assertEqual(h.expected("H9B")["ddrd_mask"],4)
    def test_values(self):
        for k,p,w in [("H1",1024,512),("H2",1000,500),("H2S",1000,504),("H3",500,250),("H3N",1000,500),("H4",512,256),("H4N9",256,128),("H4N8",128,64),("H5",1000,500),("H5B",1000,500),("H6",1000,500),("H6S",1000,500.0625),("H7",1000,500),("H8",1000,500),("H8C",1000,500),("H9",50,12.5),("H9B",50,12.5),("H10",22.6875,11.375),("H10A",22.625,11.3125),("H10S",22.6875,11.3125)]:
            e=h.expected(k);self.assertEqual((e["period_us"],e["high_us"]),(p,w),k)
        self.assertEqual(h.expected("H2")["step_us"]/h.expected("H6")["step_us"],64)
    def test_all_stationary(self):
        for k in h.CASES:
            with self.subTest(case=k):
                e=h.expected(k);self.steady(e);r=h.analyze(self.path,e,2_000_000)
                self.assertEqual(r["status"],"PASS_STEADY_SELECTED_WINDOW");self.assertEqual(r["preview"]["edges"][0],[0,1])
    def test_pair(self):
        for base,status in [("H2","STEP_CHANGE_OBSERVED_WITHIN_GRID"),("H6","STEP_NOT_RESOLVED")]:
            cases=[]
            for k in (base,base+"S"):
                e=h.expected(k);self.steady(e);r=h.analyze(self.path,e,2_000_000)
                cases.append(dict(case=k,measurement=r,physical_status=r["status"],errors=[]))
            self.assertEqual(h.pair_report(cases)[0]["status"],status)
            cases[1]["errors"]=["missing stop"]
            self.assertEqual(h.pair_report(cases)[0]["status"],"NOT_EVALUATED")
    def test_prefix(self):
        e=h.expected("H2");self.steady(e,1);r=h.analyze(self.path,e,2_000_000)
        self.assertEqual(len(r["prefix"]["out_of_tolerance"]),1)
        self.steady(e,20)
        with self.assertRaises(RuntimeError):h.analyze(self.path,e,2_000_000)
    def test_readback(self):
        e=h.expected("H9")
        v=[3,1,32,17,400,100,1,1,0,90,8,8,4,0]
        self.assertEqual(h.check_snap(" ".join(map(str,v)),e)["tcnt"],90)
        v[7]=0
        with self.assertRaises(RuntimeError):h.check_snap(" ".join(map(str,v)),e)
        h.check_snap("255 255 "+"0 "*12)
    def test_corrupt_csv(self):
        self.path.write_text("Time [s],Channel 0\n0,0\n0.0000002,1\n")
        with self.assertRaises(RuntimeError):h.parse_csv(self.path,2_000_000,[0])
    def test_missing_periods(self):
        e=h.expected("H1");self.steady(e,cycles=15)
        with self.assertRaises(RuntimeError):h.analyze(self.path,e,2_000_000)
    def test_grid(self):
        self.assertEqual(h.analysis_grid(h.expected("H6"),2_000_000)["step_grid"],"STEP_NOT_RESOLVED")
        self.assertEqual(h.analysis_grid(h.expected("H2"),2_000_000)["samples_per_ocr_step"],8)
if __name__=="__main__":unittest.main()
