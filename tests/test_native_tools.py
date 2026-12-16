import unittest, importlib.util, types, sys, tempfile, pathlib, tarfile, io, struct, subprocess, re, json, sqlite3
from contextlib import closing
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.modules.setdefault('lldb',types.ModuleType('lldb'))
def load(name):
    spec=importlib.util.spec_from_file_location(name,ROOT/'resources'/'native'/(name+'.py'))
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module
hot=load('hotswap');archives=load('trace_archive');gpu=load('ncu_source')
class NativeToolsTests(unittest.TestCase):
    def test_sql_read_only(self):
        text=(ROOT/'src/data/SqlSandbox.cpp').read_text()
        script=re.search(r'R"PY\((.*?)\)PY"',text,re.S).group(1)
        def query(path,sql):
            result=subprocess.run([sys.executable,'-c',script],input=json.dumps({'path':str(path),'query':sql}),capture_output=True,text=True,timeout=8)
            self.assertEqual(result.returncode,0,result.stderr)
            return json.loads(result.stdout)
        self.assertEqual(query('','SELECT name FROM sample WHERE score = 42')['rows'],[['Ada']])
        with tempfile.TemporaryDirectory() as tmp:
            path=pathlib.Path(tmp)/'sample.db'
            db=sqlite3.connect(path);db.execute('CREATE TABLE data(value INTEGER)');db.execute('INSERT INTO data VALUES(42)');db.commit();db.close()
            self.assertEqual(query(path,'SELECT value FROM data')['rows'],[[42]])
            self.assertIn('error',query(path,'UPDATE data SET value=0'))
            self.assertIn('error',query(path,'ATTACH DATABASE \'other.db\' AS other'))
            self.assertIn('error',query(path,'SELECT zeroblob(5000000)'))
            with closing(sqlite3.connect(path)) as db:
                self.assertEqual(db.execute('SELECT value FROM data').fetchone()[0],42)
    def test_gpu_source_correlation(self):
        class Metric:
            def has_correlation_ids(self): return True
            def correlation_ids(self): return self
            def num_instances(self): return 2
            def as_uint64(self,i): return 100+i
            def value(self,i): return [3,5][i]
            def unit(self): return 'samples'
        class Action:
            def metric_names(self): return ['stalls']
            def metric_by_name(self,name): return Metric()
            def source_info(self,address): return types.SimpleNamespace(file_name=lambda:'kernel.cu',line=lambda:12)
        section=types.SimpleNamespace(num_actions=lambda:1,action_by_idx=lambda i:Action())
        report=types.SimpleNamespace(num_ranges=lambda:1,range_by_idx=lambda i:section)
        with tempfile.TemporaryDirectory() as tmp:
            out=pathlib.Path(tmp)/'source.csv';gpu.convert(report,out)
            import csv
            with out.open() as source: rows=list(csv.DictReader(source))
            self.assertEqual(len(rows),1);self.assertEqual(rows[0]['Value'],'8');self.assertEqual(rows[0]['Unit'],'samples')
    def test_patch_encoding(self):
        address=0x123456789abcdef0
        x=hot.patch_bytes('x86_64-apple-macos',address)
        self.assertEqual(len(x),18);self.assertEqual(struct.unpack('<Q',x[-8:])[0],address)
        arm=hot.patch_bytes('arm64-apple-macos',address)
        self.assertEqual(len(arm),24);self.assertEqual(struct.unpack('<Q',arm[-8:])[0],address)
        with self.assertRaises(RuntimeError): hot.patch_bytes('riscv64',address)
    def test_migration(self):
        before={'size':8,'fields':[{'name':'count','offset':0,'size':4,'type':'i32'},{'name':'speed','offset':4,'size':4,'type':'f32'}]}
        after={'size':16,'fields':[{'name':'speed','offset':0,'size':4,'type':'f32'},{'name':'count','offset':8,'size':4,'type':'i32'},{'name':'new','offset':12,'size':4,'type':'i32'}]}
        migrated=hot.migrate_bytes(struct.pack('<if',42,2.5),before,after)
        self.assertEqual(struct.unpack('<f',migrated[:4])[0],2.5);self.assertEqual(struct.unpack('<ii',migrated[8:]),(42,0))
        after['fields'][1]['type']='f32'
        with self.assertRaises(RuntimeError): hot.migrate_bytes(b'\0'*8,before,after)
    def test_archive_round_trip(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);source=root/'recording';source.mkdir();(source/'version').write_text('85');(source/'data').write_bytes(bytes(range(256))*30)
            archives.pack(source,root/'snapshot.trace');out=pathlib.Path(archives.unpack(root/'snapshot.trace',root/'out'))
            self.assertEqual((out/'data').read_bytes(),(source/'data').read_bytes())
    def test_hostile_archive(self):
        for name,kind in [('../escape',tarfile.REGTYPE),('/absolute',tarfile.REGTYPE),('trace/link',tarfile.SYMTYPE)]:
            with tempfile.TemporaryDirectory() as tmp:
                root=pathlib.Path(tmp);path=root/'bad.trace'
                with tarfile.open(path,'w:gz') as out:
                    item=tarfile.TarInfo(name);item.type=kind;item.linkname='/etc/passwd';out.addfile(item,io.BytesIO())
                with self.assertRaises(ValueError):archives.unpack(path,root/'out')
if __name__=='__main__':unittest.main()
