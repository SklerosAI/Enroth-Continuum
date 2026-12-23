#!/usr/bin/env python3
"""Exact local-only quarantine writer, with unchanged native profile and resource guards."""
import fcntl, importlib.util, json, os, re, subprocess, sys
from pathlib import Path
sys.path.insert(0, '/Volumes/EnrothDev/Enroth-Continuum/artifacts/runners')
import mm8_service_gate_common as common
P=Path('/Volumes/EnrothDev/Enroth-Continuum/artifacts/mm8/next-200-from-360-2026-12-21')
ROOT=Path('/Volumes/EnrothDev/Enroth-Continuum/checkouts/mm8/Enroth-Continuum')
if not __debug__:
    raise RuntimeError('Run with Python assertions enabled')
build_path=Path(sys.argv[1]).resolve(strict=True);label=sys.argv[2]
assert label.replace('-','').isalnum()
assert build_path.name=='build.json' and build_path.parent.parent==P and re.fullmatch(r'build-game-[0-9]+',build_path.parent.name), (
    'Expected build-game-N/build.json in the round artifacts directory')
build=json.loads(build_path.read_text());root=Path(build['source_root']).resolve()
assert root==ROOT, 'Expected the continuing MM8 checkout'
assert build['passed'] and build['source_unchanged'] and not build.get('configure_only') and build['target']=='OpenEnroth_GameTest'
assert Path(build['output']).resolve()==build_path.parent, 'Build receipt moved from its recorded directory'
spec=importlib.util.spec_from_file_location('build_fence',P/'runners/build-mm8.py');f=importlib.util.module_from_spec(spec);spec.loader.exec_module(f)
common.ROOT=root;common.BINARY=root/f.TARGETS['OpenEnroth_GameTest'];common.OUTPUT=P/'claude-profile-runs/quarantine'
assert Path(build['binary']).resolve()==common.BINARY.resolve(), 'Build receipt names a different binary'
spec=importlib.util.spec_from_file_location('native_guard',P/'runners/native-profile-guard.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
common.require_external_environment()
with (common.ARTIFACTS/'mm8/mm8-central-build.lock').open('a') as central, (P/'trilogy-build.lock').open('a') as compiler, common.LOCK.open('a') as lock:
    for handle in [central,compiler,lock]:fcntl.flock(handle,fcntl.LOCK_EX|fcntl.LOCK_NB)
    g.resource_guard();data=g.data_identity(common.DATA)
    def fence():
        assert subprocess.check_output(['git','branch','--show-current'],cwd=root,text=True).strip()=='codex/mm8', 'Expected codex/mm8'
        for k,v in f.source_state(root).items():assert build[k]==v
        assert f.digest(common.BINARY)==build['binary_sha256']
        assert Path(g.build_tree_source(common.BINARY)['source']).resolve()==root
        assert g.data_identity(common.DATA)==data
    fence();out=common.new_output(label);profile=common.new_profile()
    pattern=sys.argv[3] if len(sys.argv)==4 else 'MM8SaveQuarantine.DISABLED_LoadMenuRetainsMalformedFilesAndUsesAValidBackup'
    assert pattern in ['MM8SaveQuarantine.DISABLED_LoadMenuRetainsMalformedFilesAndUsesAValidBackup','MM8CodexUiContracts.DISABLED_SelectionsSurviveCancelScrollingAndAlternatingMenus']
    xml=out/'profile.xml';command=common.arguments(profile,pattern,xml)
    record={'passed':False,'source':build['source_commit'],'build_receipt':str(build_path),'profile':str(profile),'command':command,'data':data}
    common.save_json(out/'receipt.json',record)
    try:
        env={k:v for k,v in os.environ.items() if not k.startswith(('GTEST_','MM8_','ENROTH_MM8_'))}
        record.update(g.launch(command,out/'profile.log',env,180))
        record['cases']=g.executed_cases(xml) if xml.exists() else []
        fence();record['fences_pass']=True
        record['profile_inventory']=common.profile_inventory(profile)
        record['passed']=record['code']==0 and not record['timeout'] and not record.get('resource_abort') and record['cases']==[{'name':pattern,'failed':False,'skipped':False}]
    except BaseException as error:
        record['error']=type(error).__name__+': '+str(error)
    finally:common.save_json(out/'receipt.json',record)
    print(json.dumps({'passed':record['passed'],'receipt':str(out/'receipt.json')}))
    raise SystemExit(0 if record['passed'] else 1)
