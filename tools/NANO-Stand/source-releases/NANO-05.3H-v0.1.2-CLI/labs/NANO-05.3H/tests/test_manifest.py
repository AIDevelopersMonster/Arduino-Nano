"""Integrity tests with synthetic artifacts, never a firmware build."""
import contextlib,importlib.util,io,json,shutil,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location("build_manifest",ROOT/"firmware/build_manifest.py")
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)

class TestManifest(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.root=Path(self.tmp.name)
        for name in m.SOURCES:
            dest=self.root/name;dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(ROOT/name,dest)
        self.f=self.root/"firmware"
        for name in m.NAMES:
            if name!="monitor.c":(self.f/name).write_bytes(b"SYNTHETIC TEST FIXTURE ONLY")
        m.ROOT=self.root;m.F=self.f
    def tearDown(self):
        self.tmp.cleanup()
    def make(self):
        with contextlib.redirect_stdout(io.StringIO()):m.make()
    def verify(self):
        with contextlib.redirect_stdout(io.StringIO()):m.verify()
    def test_no_web_required(self):
        self.assertFalse((self.root/"web").exists())
        self.make();self.verify()
        b=json.loads((self.f/"build-info.json").read_text())
        self.assertEqual(set(b["source_files"]),m.SOURCES)
    def test_unrelated_web_not_required(self):
        (self.root/"web").mkdir()
        (self.root/"web/index.html").mkdir() # a file read would fail
        self.make();self.verify()
    def test_missing_source_fails(self):
        (self.root/"service/server.py").unlink()
        with self.assertRaises(FileNotFoundError):self.make()
    def test_scope_edit_fails(self):
        p=self.root/"SOURCE_FILES.txt"
        p.write_text(p.read_text().replace("service/server.py\n",""))
        with self.assertRaisesRegex(RuntimeError,"Unexpected CLI source scope"):self.make()
    def test_tampered_source_fails(self):
        self.make()
        with (self.root/"service/server.py").open("a") as f:f.write("# TEST CHANGE")
        with self.assertRaisesRegex(RuntimeError,"Source changed"):self.verify()
    def test_tampered_artifact_fails(self):
        self.make();(self.f/"monitor.hex").write_bytes(b"TEST CHANGE")
        with self.assertRaisesRegex(RuntimeError,"Artifact changed"):self.verify()
    def test_incomplete_receipt_fails(self):
        self.make();p=self.f/"build-info.json";b=json.loads(p.read_text())
        del b["source_files"]["service/server.py"];p.write_text(json.dumps(b))
        with self.assertRaisesRegex(RuntimeError,"Incomplete manifest"):self.verify()
