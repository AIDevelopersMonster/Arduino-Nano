"""Independent synthetic fixtures; NOT hardware evidence."""
import csv, importlib.util, tempfile, unittest
from pathlib import Path

p=Path(__file__).resolve().parents[1]/"service"/"server.py"
spec=importlib.util.spec_from_file_location("host",p)
h=importlib.util.module_from_spec(spec);spec.loader.exec_module(h)

def write_csv(path,ch,events,marker=None):
    rows={0:{ch:0}}
    for t,s in events:
        if t<0:rows[0][ch]=s
        else:rows.setdefault(t,{})[ch]=s
    if marker is not None:rows.setdefault(marker,{})[7]=1
    state=[0]*8
    with path.open("w",newline="") as f:
        wr=csv.writer(f);wr.writerow(["Time [s]"]+[f"Channel {i}" for i in range(8)])
        for t,changes in sorted(rows.items()):
            for i,v in changes.items():state[i]=v
            wr.writerow([f"{t/2_000_000:.9f}"]+state)

class Test(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.path=Path(self.tmp.name)/"digital.csv"
    def tearDown(self):self.tmp.cleanup()
    def steady(self,e,wrong=None):
        if e["constant"] is not None:
            write_csv(self.path,e["channel"],[(0,e["constant"])]);return
        period=round(e["period_us"]*2);high=round(e["high_us"]*2)
        events=[]
        for i in range(140):
            t=10+i*period
            events.extend([(t,1),(t+(high//2 if i==wrong else high),0)])
        write_csv(self.path,e["channel"],events)
    def transition(self,mode,bad_marker=False):
        e=h.expected("H6"+mode);events=[];offset=14000;end=offset+62000
        # Independently tabulated edge phases relative to the write-cycle BOTTOM.
        if mode=="F":
            for j in range(-60,1):events.extend([(j*256,1),(j*256+64,0)])
            for j in range(1,250):events.extend([(j*256,1),(j*256+192,0)])
        else:
            for j in range(-30,1):events.extend([(j*510-62,1),(j*510+64,0)])
            events.extend([(320 if mode=="P" else 448,1),(702,0)])
            for j in range(125):events.extend([(830+510*j,1),(1212+510*j,0)])
        write_csv(self.path,e["channel"],[((t+offset)*8,s) for t,s in events if t+offset<=end],(offset+(120 if bad_marker else 96))*8)
        return e
    def test_mapping(self):
        self.assertEqual(len(h.CASES),30)
        self.assertEqual(h.expected("H1F")["tccra"],0x83)
        self.assertEqual(h.expected("H1F")["tccrb"],3)
        self.assertEqual(h.expected("H3F")["tccrb"],4)
        self.assertEqual(h.expected("H10AF")["tccra"],0x22)
        self.assertEqual(h.expected("H10BF")["channel"],6)
        self.assertEqual(h.expected("H10BF")["oc"],"OC4B")
        self.assertEqual([h.expected("H4"+m)["wgm"] for m in "FPC"],[14,10,8])
    def test_model_values(self):
        for case,per,high in [("H1F",1024,512),("H1P",2040,1016),("H2F",1024,256),("H2P",2040,504),
                               ("H5F",804,204),("H5P",1600,400),("H7F",1024,4),("H7P",2040,0),
                               ("H8F",1024,1024),("H9P",2040,1536),("H10AF",256,128),("H10AC",511,255)]:
            e=h.expected(case);self.assertEqual((e["period_us"],e["high_us"]),(per,high),case)
    def test_all_stationary(self):
        for case in h.CASES:
            e=h.expected(case)
            if e["update"]:continue
            with self.subTest(case=case):
                self.steady(e);self.assertTrue(h.analyze(self.path,e,2_000_000)["status"].startswith("PASS"))
    def test_update_all(self):
        for m,delay,width in [("F",640,768),("P",896,1528),("C",1408,1016)]:
            with self.subTest(mode=m):
                e=self.transition(m);r=h.analyze(self.path,e,2_000_000)
                self.assertEqual(r["status"],"PASS_TRANSITION_PATTERN")
                self.assertEqual((r["marker_to_rise_us"],r["transition_high_us"]),(delay,width))
    def test_bad_marker(self):
        e=self.transition("P",True)
        with self.assertRaises(RuntimeError):h.analyze(self.path,e,2_000_000)
    def test_early_anomaly_exposed(self):
        e=h.expected("H1F");self.steady(e,1);r=h.analyze(self.path,e,2_000_000)
        self.assertEqual(len(r["prefix"]["out_of_tolerance"]),1)
    def test_late_anomaly_rejected(self):
        e=h.expected("H1F");self.steady(e,20)
        with self.assertRaises(RuntimeError):h.analyze(self.path,e,2_000_000)
    def test_constant_glitch(self):
        e=h.expected("H8F");write_csv(self.path,e["channel"],[(0,1),(12,0),(20,1)])
        with self.assertRaises(RuntimeError):h.analyze(self.path,e,2_000_000)
    def test_readback(self):
        e=h.expected("H4F");reply="1 130 27 255 127 1 0 0 91 2 2 0"
        self.assertEqual(h.check_snap(reply,e)["tcnt"],91)
        with self.assertRaises(RuntimeError):h.check_snap(reply.replace(" 127 "," 128 "),e)
        h.check_snap("255 0 0 0 0 0 0 0 0 0 0 0")
        with self.assertRaises(RuntimeError):h.check_snap("255 0 0 0 0 0 0 0 0 1 0 0")
    def test_corrupt_csv(self):
        self.path.write_text("Time [s],Channel 0\n0,0\n0.0000002,1\n")
        with self.assertRaises(RuntimeError):h.parse_csv(self.path,2_000_000,[0])
    def test_missing_periods(self):
        e=h.expected("H1F");write_csv(self.path,0,[(10,1),(30,0),(100,1)])
        with self.assertRaises(RuntimeError):h.analyze(self.path,e,2_000_000)
if __name__=="__main__":unittest.main()
