"""Author the runtime materials with the Unreal Editor Python commandlet."""
from pathlib import Path
import struct,zlib
import unreal as u

E=u.MaterialEditingLibrary
L=u.EditorAssetLibrary
A=u.AssetToolsHelpers.get_asset_tools()
BASE='/Game/Reef'
L.make_directory(BASE)
def setopts(o,**kw):
    for k,v in kw.items():o.set_editor_property(k,v)
    return o
def material(name,**kwargs):
    global m
    path=BASE+'/'+name
    m=L.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name,BASE,u.Material,u.MaterialFactoryNew())
    E.delete_all_material_expressions(m)
    setopts(m,**kwargs)
    return m
def node(what,x=-540,y=0,**kwargs):
    return setopts(E.create_material_expression(m,getattr(u,'MaterialExpression'+what),x,y),**kwargs)
def wire(a,b,dst='',src=''):
    if not E.connect_material_expressions(a,src,b,dst):raise RuntimeError(str((a,b,dst,src)))
    return b
def prop(part,out,socket=''):
    assert E.connect_material_property(part,socket,getattr(u.MaterialProperty,'MP_'+out)),out
def scalar(name,t,x=-850,y=0):
    return node('ScalarParameter',x,y,parameter_name=name,default_value=t)
def vector(name,c,x=-850,y=0):
    return node('VectorParameter',x,y,parameter_name=name,default_value=u.LinearColor(*c))
def const(k,x=-235,y=0):return node('Constant',x,y,r=k)
def times(a,b,x=-250,y=0,src=''):
    n=node('Multiply',x,y)
    wire(a,n,'A',src)
    return wire(b,n,'B')
def plus(a,b,x=-190,y=0):
    n=node('Add',x,y)
    wire(a,n,'A')
    return wire(b,n,'B')
def calc(code,args,dim=3,x=-380,y=0):
    kind=getattr(u.CustomMaterialOutputType,'CMOT_FLOAT'+str(dim))
    inputs=[setopts(u.CustomInput(),input_name=k) for k in args]
    n=node('Custom',x,y,code=code,output_type=kind,inputs=inputs)
    for k,v in args.items():
        if isinstance(v,tuple):wire(v[0],n,k,v[1])
        else:wire(v,n,k)
    return n
def save():
    E.layout_material_expressions(m)
    assert L.save_loaded_asset(m,False)
    u.log('Reef saved '+m.get_path_name())

def neutral(name,rgba,linear):
    path=BASE+'/'+name
    if L.does_asset_exist(path):return L.load_asset(path)
    dst=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/(name+'.png')
    def chunk(tag,data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    payload=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',8,8,8,6,0,0,0))
    payload+=chunk(b'IDAT',zlib.compress((b'\0'+bytes(rgba)*8)*8))+chunk(b'IEND',b'')
    dst.write_bytes(payload)
    task=setopts(u.AssetImportTask(),filename=str(dst),destination_path=BASE,destination_name=name,automated=True,save=True)
    A.import_asset_tasks([task])
    tex=L.load_asset(path)
    setopts(tex,srgb=not linear,compression_settings=u.TextureCompressionSettings.TC_DEFAULT)
    assert L.save_loaded_asset(tex,False)
    return tex

def sampler(label,tex,s_type):
    return node('TextureSampleParameter2D',-850,0,parameter_name=label,texture=tex,
                sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+s_type))

