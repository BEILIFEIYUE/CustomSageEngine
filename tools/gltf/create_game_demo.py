#!/usr/bin/env python3
"""Make a separate RA3 base containing one glTF world object; original game files are read-only."""
import argparse,json,pathlib,shutil,struct
p=argparse.ArgumentParser(); p.add_argument('model',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);p.add_argument('--scale',type=float,default=20);p.add_argument('--interactive',action='store_true')
a=p.parse_args();root=pathlib.Path(__file__).resolve().parents[2]
data=a.model.read_bytes()
if struct.unpack_from('<II',data)!=(0x46546c67,2): p.error('the demo packer expects a GLB 2.0 file')
length,kind=struct.unpack_from('<II',data,12)
if kind!=0x4e4f534a:p.error('GLB JSON chunk is missing')
model=json.loads(data[20:20+length]); scene=model['scenes'][model.get('scene',0)]
model['nodes'].append(dict(name='DemoScale',scale=[a.scale]*3,children=scene['nodes']));scene['nodes']=[len(model['nodes'])-1]
js=json.dumps(model,separators=(',',':')).encode();js+=b' '*((-len(js))%4);rest=data[20+length:]
out=a.output.resolve()
if out==root.resolve() or out==a.model.parent.resolve():p.error('use a separate demo directory')
shutil.copytree(root/'GeneralsMD/RA3Base',out,dirs_exist_ok=True)
target=out/'Art/Models/demo.glb';target.parent.mkdir(parents=True,exist_ok=True)
target.write_bytes(struct.pack('<III',0x46546c67,2,20+len(js)+len(rest))+struct.pack('<II',len(js),kind)+js+rest)
clip=model.get('animations',[{}])[0].get('name','animation_0')
if '"' in clip or '\n' in clip or '\r' in clip:p.error('rename the first animation to remove quotes/newlines')
idle=f'    IdleAnimation = "{clip}"\n' if model.get('animations') else ''
ini=out/'Data/INI/Object/GltfDemo.ini';ini.parent.mkdir(parents=True,exist_ok=True)
ini.write_text('Object GltfDemo\n  Draw = RA3ModelDraw ModuleTag_Draw\n    Model = Art/Models/demo.glb\n'+idle+'''  End
  Side = Neutral
  EditorSorting = SYSTEM
  KindOf = SELECTABLE IMMOBILE
  Body = ActiveBody ModuleTag_Body
    MaxHealth = 100
    InitialHealth = 100
  End
  Geometry = BOX
  GeometryMajorRadius = 12
  GeometryMinorRadius = 12
  GeometryHeight = 40
End
''')
scenario='''0: anchor at 1520 1980
0: spawn demo me GltfDemo near start 0 0 facing 0
0: spawn tank me SovietAntiVehicleVehicleTech1 near demo 85 0 facing 0
1: all stop
1: camera demo
40: report demo tank
40: expect demo alive
40: expect tank alive
'''
if not a.interactive:scenario+='100: quit\n'
(out/'gltf_demo.scenario').write_text(scenario)
(out/'MODEL_SOURCE.txt').write_text('Local demonstration copy of '+str(a.model.resolve())+'\nRetain the source model license and attribution when redistributing this folder.\n')
print(out)
