#!/usr/bin/env python3
"""Small original glTF fixtures. No external model downloads are needed for tests."""
import argparse, base64, copy, json, pathlib, struct, zlib

def make_fixture(folder):
    folder.mkdir(parents=True,exist_ok=True)
    blob=bytearray(); views=[]; accessors=[]
    def accessor(values,components,kind=5126):
        while len(blob)%4: blob.append(0)
        start=len(blob); fmt={5126:'f',5123:'H',5125:'I',5121:'B'}[kind]
        blob.extend(struct.pack('<'+fmt*len(values),*values))
        views.append(dict(buffer=0,byteOffset=start,byteLength=len(blob)-start))
        a=dict(bufferView=len(views)-1,componentType=kind,count=len(values)//components,type={1:'SCALAR',2:'VEC2',3:'VEC3',4:'VEC4',16:'MAT4'}[components])
        if components==3:
            a['min']=[min(values[i::3]) for i in range(3)]; a['max']=[max(values[i::3]) for i in range(3)]
        accessors.append(a); return len(accessors)-1
    pos=accessor([-1,0,0,1,0,0,0,2,0],3)
    normals=accessor([0,0,1]*3,3)
    idx=accessor([0,1,2],1,5125)
    uv=accessor([0,0,1,0,0.5,1],2)
    times=accessor([0,1,2],1)
    translation=accessor([0,0,0,1,0,0,0,0,0],3)
    primitive=dict(attributes=dict(POSITION=pos,NORMAL=normals,TEXCOORD_0=uv),indices=idx,material=0)
    model=dict(asset=dict(version='2.0',generator='CustomSageEngine original fixture'),scene=0,scenes=[dict(nodes=[0])],
               nodes=[dict(name='Triangle',mesh=0)],meshes=[dict(primitives=[primitive])],
               materials=[dict(name='Red',pbrMetallicRoughness=dict(baseColorFactor=[1,0.05,0.02,1],metallicFactor=0,roughnessFactor=0.7),extensions={'KHR_materials_unlit':{}})],
               extensionsUsed=['KHR_materials_unlit'],animations=[dict(name='Slide',samplers=[dict(input=times,output=translation,interpolation='LINEAR')],channels=[dict(sampler=0,target=dict(node=0,path='translation'))])])
    def save(name,d,glb=False):
        d=copy.deepcopy(d); d['bufferViews']=views; d['accessors']=accessors; d['buffers']=[dict(byteLength=len(blob))]
        if glb:
            js=json.dumps(d,separators=(',',':')).encode(); js+=b' '*((-len(js))%4)
            binary=bytes(blob)+b'\0'*((-len(blob))%4)
            data=struct.pack('<III',0x46546c67,2,12+8+len(js)+8+len(binary))+struct.pack('<II',len(js),0x4e4f534a)+js+struct.pack('<II',len(binary),0x004e4942)+binary
            (folder/name).write_bytes(data)
        else:
            d['buffers'][0]['uri']='data:application/octet-stream;base64,'+base64.b64encode(blob).decode()
            (folder/name).write_text(json.dumps(d,indent=2),encoding='utf-8')
    save('triangle.gltf',model); save('triangle.glb',model,True)
    external=copy.deepcopy(model); save('external.gltf',external)
    external=json.loads((folder/'external.gltf').read_text()); external['buffers'][0]['uri']='geometry%20data.bin'
    (folder/'geometry data.bin').write_bytes(blob); (folder/'external.gltf').write_text(json.dumps(external))
    transform=copy.deepcopy(model); transform['nodes'][0].update(translation=[2,3,4],scale=[2,3,4]); transform.pop('animations')
    save('transform.gltf',transform)
    bad=copy.deepcopy(model); bad['extensionsRequired']=['KHR_draco_mesh_compression']; save('unsupported.gltf',bad)
    # Sparse positions, no base buffer view: zero vertices patched at all three indices.
    sparse=copy.deepcopy(model); sparse_idx=accessor([0,1,2],1,5121)
    sparse_values=accessor([-1,0,0,1,0,0,0,2,0],3)
    a=dict(componentType=5126,count=3,type='VEC3',min=[-1,0,0],max=[1,2,0],sparse=dict(count=3,indices=dict(bufferView=accessors[sparse_idx]['bufferView'],componentType=5121),values=dict(bufferView=accessors[sparse_values]['bufferView'])))
    accessors.append(a); sparse['meshes'][0]['primitives'][0]['attributes']['POSITION']=len(accessors)-1
    save('sparse.gltf',sparse)
    skin=copy.deepcopy(model)
    joints=accessor([0,0,0,0,1,0,0,0,1,0,0,0],4,5121); weights=accessor([1,0,0,0]*3,4)
    identity=[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]; inverse=identity.copy(); inverse[13]=-1
    ibm=accessor(identity+inverse,16)
    moved=accessor([0,1,0,0,2,0,0,1,0],3)
    skin['scenes'][0]['nodes']=[0,1]; skin['nodes']=[dict(name='Skinned',mesh=0,skin=0),dict(name='RootJoint',children=[2]),dict(name='TipJoint',translation=[0,1,0])]
    skin['skins']=[dict(joints=[1,2],inverseBindMatrices=ibm)]
    skin['meshes'][0]['primitives'][0]['attributes'].update(JOINTS_0=joints,WEIGHTS_0=weights)
    skin['animations'][0]['name']='Bend'; skin['animations'][0]['samplers'][0]['output']=moved; skin['animations'][0]['channels'][0]['target']['node']=2
    save('skin.gltf',skin); save('skin.glb',skin,True)
    morph=copy.deepcopy(model); delta=accessor([0,0,0,0,0,2,0,0,0],3); morph_weights=accessor([0,1,0],1)
    morph['meshes'][0]['weights']=[0]; morph['meshes'][0]['primitives'][0]['targets']=[dict(POSITION=delta)]
    morph['animations'][0]['name']='Morph'; morph['animations'][0]['samplers'][0]['output']=morph_weights; morph['animations'][0]['channels'][0]['target']['path']='weights'
    save('morph.gltf',morph)
    flat=copy.deepcopy(model); flat.pop('animations')
    wedge=accessor([0,0,0,1,0,0,0,1,0,0,0,1],3)
    wedge_indices=accessor([0,1,2,0,2,3],1,5123)
    flat['meshes'][0]['primitives'][0]=dict(attributes=dict(POSITION=wedge),indices=wedge_indices,material=0)
    save('flat.gltf',flat)
    # Same normal-mapped triangle with an explicit tangent and with derived
    # tangents. Their captured images should agree for this planar UV layout.
    def chunk(kind,payload):return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload))
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',1,1,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(bytes([0,210,128,232])))+chunk(b'IEND',b'')
    mapped=copy.deepcopy(model);mapped.pop('animations');mapped['materials'][0].pop('extensions')
    mapped['images']=[dict(uri='data:image/png;base64,'+base64.b64encode(png).decode())];mapped['textures']=[dict(source=0)]
    mapped['materials'][0]['normalTexture']=dict(index=0)
    save('normal_derivative.gltf',mapped)
    tangents=accessor([1,0,0,1]*3,4);mapped['meshes'][0]['primitives'][0]['attributes']['TANGENT']=tangents
    save('normal_tangent.gltf',mapped)
    # One missing external resource must fail with an actionable diagnostic.
    missing=json.loads((folder/'external.gltf').read_text()); missing['buffers'][0]['uri']='does-not-exist.bin'
    (folder/'missing.gltf').write_text(json.dumps(missing))
    print(folder)

if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('output',type=pathlib.Path); make_fixture(p.parse_args().output)
