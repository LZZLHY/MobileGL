# MobileGL - tools/host-tests/run_texture_region_test.py
# Copyright (c) 2025-2026 MobileGL-Dev
# Licensed under the GNU Lesser General Public License v3.0:
#   https://www.gnu.org/licenses/gpl-3.0.txt
#   https://www.gnu.org/licenses/lgpl-3.0.txt
# SPDX-License-Identifier: LGPL-3.0-only
# End of Source File Header

from pathlib import Path
from datetime import datetime
import argparse,subprocess,json,hashlib,os
p=argparse.ArgumentParser();p.add_argument('--output',required=True);a=p.parse_args();out=Path(a.output).resolve();out.mkdir(parents=True,exist_ok=False)
root=Path(__file__).resolve().parents[2];source=root/'tools/host-tests/texture_upload_region_test.cpp';header=root/'MobileGL/MG_Backend/DirectVulkan/Renderer/TextureUploadRegion.h'
def linux(p):
 if os.name != 'nt': return str(p)
 return subprocess.check_output(['wsl.exe','-d','Ubuntu','--','wslpath','-u',p.as_posix()], encoding='utf8').strip()
prefix=['wsl.exe','-d','Ubuntu','--'] if os.name=='nt' else []
r={'at':datetime.now().astimezone().isoformat(),'sourceSha256':hashlib.sha256(source.read_bytes()).hexdigest(),'headerSha256':hashlib.sha256(header.read_bytes()).hexdigest(),'passed':False,'steps':[]}
try:
 for name,flags in [('normal',[]),('sanitized',['-fsanitize=address,undefined','-fno-omit-frame-pointer'])]:
  exe=out/name;built=subprocess.run(prefix+['g++','-std=c++20','-O1','-g',*flags,linux(source),'-o',linux(exe)],capture_output=True);(out/(name+'-build.log')).write_bytes(built.stdout+built.stderr);assert built.returncode==0
  run=subprocess.run(prefix+[linux(exe)],capture_output=True,timeout=30);(out/(name+'.log')).write_bytes(run.stdout+run.stderr);r['steps'].append({'name':name,'exitCode':run.returncode,'output':run.stdout.decode()});assert run.returncode==0;exe.unlink()
 r['passed']=True
finally:(out/'receipt.json').write_text(json.dumps(r,indent=2)+'\n',encoding='utf-8')
print(json.dumps(r))
