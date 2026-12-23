#!/usr/bin/env python3
"""Parent-only exact disposable fatal-profile chain. Never run against owner profiles."""
from pathlib import Path
import argparse,fcntl,hashlib,tempfile,importlib.util,json,os,re,resource,shutil,signal,subprocess,sys,xml.etree.ElementTree as ET
sys.path.insert(0,'/Volumes/EnrothDev/Enroth-Continuum/artifacts/runners')
import mm8_service_gate_common as common
P=Path('/Volumes/EnrothDev/Enroth-Continuum/artifacts/mm8/next-200-from-360-2026-12-21')
ROOT=Path('/Volumes/EnrothDev/Enroth-Continuum/checkouts/mm8/Enroth-Continuum')
if not __debug__:
    raise RuntimeError('Run with Python assertions enabled')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('build_receipt',type=Path)
parser.add_argument('label')
parser.add_argument('--capture-dir',type=Path)
parser.add_argument('--source-root',type=Path,required=True)
args=parser.parse_args()
assert args.label and '/' not in args.label and args.label not in ['.','..']
build_path=args.build_receipt.resolve(strict=True)
assert build_path.name=='build.json' and build_path.parent.parent==P and re.fullmatch(r'build-game-[0-9]+',build_path.parent.name), (
    'Expected build-game-N/build.json in the round artifacts directory')
build=json.loads(build_path.read_text())
root=args.source_root.resolve(strict=True)
assert root==ROOT and Path(build['source_root']).resolve()==root, 'Expected the continuing MM8 checkout'
assert build['passed'] and build['source_unchanged'] and not build.get('configure_only') and build['target']=='OpenEnroth_GameTest'
assert Path(build['output']).resolve()==build_path.parent, 'Build receipt moved from its recorded directory'
spec=importlib.util.spec_from_file_location('build_fence',P/'runners/build-mm8.py');fence=importlib.util.module_from_spec(spec);spec.loader.exec_module(fence)
binary=root/fence.TARGETS['OpenEnroth_GameTest']
assert Path(build['binary']).resolve()==binary.resolve(), 'Build receipt names a different binary'
common.ROOT=root;common.BINARY=binary;common.OUTPUT=P/'claude-profile-runs/fatal'
common.require_external_environment();lock=common.lock_file()
central=(common.ARTIFACTS/'mm8/mm8-central-build.lock').open('a');fcntl.flock(central,fcntl.LOCK_EX|fcntl.LOCK_NB)
compiler=(P/'trilogy-build.lock').open('a');fcntl.flock(compiler,fcntl.LOCK_EX|fcntl.LOCK_NB)
caplock=(common.ARTIFACTS/'capture-budget.lock').open('a');fcntl.flock(caplock,fcntl.LOCK_EX|fcntl.LOCK_NB)
spec=importlib.util.spec_from_file_location('native_guard',P/'runners/native-profile-guard.py');guard=importlib.util.module_from_spec(spec);spec.loader.exec_module(guard)
def check_build():
    assert subprocess.check_output(['git','branch','--show-current'],cwd=root,text=True).strip()=='codex/mm8', 'Expected codex/mm8'
    for k,v in fence.source_state(root).items():assert build[k]==v
    assert fence.digest(binary)==build['binary_sha256']
    cache=root/'build/CMakeCache.txt'
    home=next(line.split('=',1)[1] for line in cache.read_text().splitlines() if line.startswith('CMAKE_HOME_DIRECTORY:'))
    assert Path(home).resolve()==root, 'Build tree is not configured from the continuing MM8 checkout'
check_build()
guard.resource_guard();data_identity=guard.data_identity(common.DATA)
resource.setrlimit(resource.RLIMIT_CORE,(0,0))
out=common.new_output(args.label)
launch_cwd=Path(tempfile.mkdtemp(prefix='mm8-cwd-empty-')).resolve();launch_cwd.chmod(0o700);assert launch_cwd.parent==common.DEV/'tmp' and not any(launch_cwd.iterdir())
receipt={'status':'running','passed':False,'source':build['source_commit'],'build_receipt':str(build_path),'source_root':str(root),'binary_sha256':build['binary_sha256'],'steps':[],'profiles':[],'one_initialized_game':True,'data':data_identity,'launch_cwd':str(launch_cwd),'unrelated_cwd_initially_empty':True}
def save():common.save_json(out/'receipt.json',receipt)
def recheck():
    check_build()
    assert guard.data_identity(common.DATA)==data_identity,'Selected data changed'
def saves(profile):
    return {p.name:hashlib.file_digest(p.open('rb'),'sha256').hexdigest() for p in (profile/'saves').iterdir() if p.is_file() and not p.name.startswith('crashsave.')}
def step(profile,name,signal_expected=None,capture=None):
    guard.resource_guard();recheck();index=len(receipt['steps']);log=out/f'{index}-{name}.log';xml=out/f'{index}-{name}.xml';pattern='MM8FatalCrashProfile.DISABLED_'+name
    command=common.arguments(profile,pattern,xml);env=os.environ.copy()
    for key in list(env):
        if key.startswith(('GTEST_','MM8_','ENROTH_MM8_')):env.pop(key)
    if capture:
        command.remove('--headless');command.insert(1,'--offscreen-gl');env['MM8_CRASH_SAVE_CAPTURE_PATH']=str(capture)
    command=['/bin/bash','-c','cd -- "$1" && shift && exec "$@"','codex-profile-cwd',str(launch_cwd),*command]
    record={'phase':name,'profile':str(profile),'filter':pattern,'log':str(log),'xml':str(xml),'expected_signal':signal_expected};receipt['steps'].append(record);save()
    record.update(guard.launch(command,log,env,180));code=record['code']
    assert not record['timeout'] and not record.get('resource_abort'),'Profile child was interrupted by a safety guard'
    if signal_expected is not None:
        record['passed']=code==-signal_expected
    else:
        cases=ET.parse(xml).getroot().findall('.//testcase') if xml.exists() else []
        record['passed']=code==0 and len(cases)==1 and cases[0].get('status')=='run' and cases[0].get('classname')=='MM8FatalCrashProfile' and cases[0].get('name')=='DISABLED_'+name and cases[0].find('failure') is None and cases[0].find('skipped') is None
    record['launch_cwd_unchanged_empty']=not any(launch_cwd.iterdir());save();recheck();assert record['passed'] and record['launch_cwd_unchanged_empty'],name
    return record
try:
    base=common.new_profile();receipt['profiles'].append(str(base));save();step(base,'Prepare');baseline=saves(base);assert 'save000.mm8' in baseline
    causes=[('Abort',signal.SIGABRT),('Terminate',signal.SIGABRT),('FatalSignal',signal.SIGSEGV),('AbortWithoutCrashFix',signal.SIGABRT)]
    if args.capture_dir:
        assert args.capture_dir.resolve().is_relative_to(Path('/Volumes/EnrothDev/Enroth-Continuum/artifacts/mm8/review-captures/checkpoints'))
        args.capture_dir.mkdir(parents=True,exist_ok=False)
    for name,expected_signal in causes:
        profile=common.new_profile();shutil.copytree(base,profile,dirs_exist_ok=True,symlinks=True);receipt['profiles'].append(str(profile));save();before=saves(profile);assert before==baseline
        step(profile,name,expected_signal);assert saves(profile)==before,'Ordinary save bytes changed'
        crash=profile/'saves/crashsave.mm8'
        if name=='AbortWithoutCrashFix':
            assert not crash.exists(),'Off control published a crash save'
        else:
            assert crash.is_file() and crash.stat().st_size>0,'Fatal entry produced no crash save'
            step(profile,'Verify');assert saves(profile)==before
            if args.capture_dir:
                capture=args.capture_dir/(name.lower()+'-crashsave.png');step(profile,'Capture',capture=capture);assert capture.is_file();assert saves(profile)==before
    receipt.update(status='passed',passed=True,ordinary_save_bytes_conserved=True,retained_profiles='All test-produced profiles retained on SSD for inspection. No owner profile or game asset copied.',limits='Native arm64 POSIX fatal-signal chain. Unit death cases cover deadline/reentry/normal cleanup. No corrupted-memory semantic recovery guarantee.');save()
except BaseException as error:
    receipt.update(status='failed',passed=False,error=type(error).__name__+': '+str(error));save();raise
finally:caplock.close();compiler.close();central.close();lock.close()
print(json.dumps({'passed':receipt['passed'],'receipt':str(out/'receipt.json'),'phases':len(receipt['steps'])}))
