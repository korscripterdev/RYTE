"""Actual entry-point patches and registered-state migration in an owned fixture process."""
import json, os, pathlib, platform, shlex, shutil, subprocess, sys, tempfile, time, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
@unittest.skipUnless(sys.platform in ('darwin','linux') and platform.machine().lower() in ('arm64','aarch64','x86_64','amd64'),'native patch architecture unavailable')
class NativeLiveTest(unittest.TestCase):
    def test_repeated_patch_preserves_state(self):
        compiler,debugger=shutil.which('clang++'),shutil.which('lldb')
        if not compiler or not debugger:self.skipTest('clang++ and LLDB are required')
        with tempfile.TemporaryDirectory(prefix='ryte-native-live-') as tmp:
            root=pathlib.Path(tmp)
            source=root/'fixture.cpp'
            source.write_text(r'''#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
struct State { int count; };
extern "C" { State *ryte_fixture_state; }
extern "C" __attribute__((noinline)) int ryte_fixture_update(){asm volatile(".rept 40\n nop\n .endr\n");return ryte_fixture_state->count+1;}
int main(){
#ifdef __linux__
prctl(PR_SET_PTRACER,PR_SET_PTRACER_ANY,0,0,0);
#endif
ryte_fixture_state=(State*)malloc(sizeof(State));ryte_fixture_state->count=41;
for(int i=0;i<600;++i){printf("%d\n",ryte_fixture_update());fflush(stdout);usleep(100000);}return 0;}
''')
            executable=root/'fixture'
            subprocess.run([compiler,'-g','-O0','-Wl,-export_dynamic' if sys.platform=='darwin' else '-rdynamic',str(source),'-o',str(executable)],check=True,capture_output=True,timeout=20)
            output=root/'values.txt'
            with output.open('w') as stream:
                target=subprocess.Popen([str(executable)],stdout=stream)
                try:
                    time.sleep(0.2)
                    for version in (1,2):
                        folder=root/'.ryte'/'hot-reload'/str(version);folder.mkdir(parents=True)
                        script=folder/'hotswap.py';shutil.copyfile(ROOT/'resources/native/hotswap.py',script)
                        replacement=folder/'replacement.cpp';replacement.write_text('struct State {int count;int bonus;}; extern "C" {extern State *ryte_fixture_state;} extern "C" int ryte_fixture_update(){return ryte_fixture_state->count+ryte_fixture_state->bonus+%d;}'%(version*100))
                        library=folder/('replacement.dylib' if sys.platform=='darwin' else 'replacement.so')
                        args=[compiler,'-g','-O0']+(['-dynamiclib','-undefined','dynamic_lookup'] if sys.platform=='darwin' else ['-shared','-fPIC'])+[str(replacement),'-o',str(library)]
                        subprocess.run(args,check=True,capture_output=True,timeout=20)
                        layout={'handle':'ryte_fixture_state','before':{'size':4,'fields':[{'name':'count','offset':0,'size':4,'type':'i32'}]},'after':{'size':8,'fields':[{'name':'count','offset':0,'size':4,'type':'i32'},{'name':'bonus','offset':4,'size':4,'type':'i32'}]}}
                        config=folder/'config.json';config.write_text(json.dumps({'pid':target.pid,'symbol':'ryte_fixture_update','library':str(library),'stateHandlesOnly':True,'state':[layout] if version==1 else []}))
                        for attempt in range(5):
                            result=subprocess.run([debugger,'-b','-o','command script import '+shlex.quote(str(script)),'-o','ryte-hot-swap '+shlex.quote(str(config))],capture_output=True,text=True,timeout=20)
                            if result.returncode==0:break
                            if 'thread is executing' not in result.stderr:break
                            time.sleep(0.15)
                        self.assertEqual(result.returncode,0,result.stdout+'\n'+result.stderr)
                        expected=str(41+version*100)
                        deadline=time.monotonic()+3
                        while time.monotonic()<deadline and expected not in output.read_text().splitlines():time.sleep(0.05)
                        self.assertIn(expected,output.read_text().splitlines())
                finally:
                    target.terminate()
                    try:target.wait(timeout=3)
                    except subprocess.TimeoutExpired:target.kill();target.wait(timeout=3)
if __name__=='__main__':unittest.main()
