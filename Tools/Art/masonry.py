"""Unreal asset recipe for M_Masonry, the relief on every wall, floor and roof.

It needs the maps from Tools/Art/building_maps.py in Art/Buildings, and T_Meadow from
Tools/materials.py, because the brushwork is the same as in M_Lacquer. M_Lacquer itself
is not touched. Buildings go back to it when M_Masonry does not exist.
"""
from pathlib import Path
import hashlib
import json
import re
import unreal as u
project=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
tool_dir=project/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

folder=project/'Art'/'Buildings'
table=json.loads((folder/'Masonry.json').read_text())
if not L.does_asset_exist(BASE+'/T_Meadow'):
    raise RuntimeError('T_Meadow is missing. Run Tools/materials.py first.')

def building_map(stem):
    file=folder/(stem+'.png')
    digest=hashlib.sha256(file.read_bytes()).hexdigest()
    if digest!=table['maps'][stem]:
        raise RuntimeError(stem+'.png does not belong to Masonry.json. Run Tools/Art/building_maps.py again.')
    path=BASE+'/T_'+stem
    key='MasonrySHA256'
    present=L.load_asset(path) if L.does_asset_exist(path) else None
    if present is None or L.get_metadata_tag(present,key)!=digest:
        task=setopts(u.AssetImportTask(),filename=str(file),destination_path=BASE,destination_name='T_'+stem,
            automated=True,save=True,replace_existing=True,replace_existing_settings=True)
        A.import_asset_tasks([task])
    tex=L.load_asset(path)
    if tex is None:raise RuntimeError(path+' was not imported')
    # Procedural meshes report no texel density to the streamer, so both stay resident.
    setopts(tex,srgb=False,compression_settings=u.TextureCompressionSettings.TC_BC7,never_stream=True)
    L.set_metadata_tag(tex,key,digest)
    assert L.save_loaded_asset(tex,False)
    return tex

def data(tex):
    return node('TextureObject',-1160,0,texture=tex,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

surfaces=table['surfaces']
def column(name,pick):
    rows=['float4('+','.join('%.7f'%value for value in pick(s))+')' for s in surfaces]
    return 'const float4 %s[%d]={%s};\n'%(name,len(rows),','.join(rows))

size=table['size']
count='const int Rows=%d;\n'%len(surfaces)
columns=dict(
    Lay=column('Lay',lambda s:(s['cols'],s['rows'],s['top']/size,s['px']/s['rows']/size)),
    Unit=column('Unit',lambda s:(*s['unit'],s['depth'],s['reach'])),
    Bond=column('Bond',lambda s:(*s['bond'],s['lifts'],s['cover'])),
    Look=column('Look',lambda s:(*s['joint'],*s['gain'])))
parts=dict(re.findall(r'^//= (\w+)\n(.*?)(?=^//= |\Z)',(tool_dir/'Masonry.ush').read_text(),re.M|re.S))

def program(key):
    code=re.sub(r'^[ \t]*//@ (\w+)[ \t]*\n',lambda hit:parts[hit[1]],parts[key],flags=re.M)
    assert '//@' not in code,key
    used=''.join(text for name,text in columns.items() if name+'[' in code)
    return (count+used if used else '')+code

relief,pigment=building_map('MasonryRelief'),building_map('MasonryPigment')
meadow=L.load_asset(BASE+'/T_Meadow')

material('M_Masonry',two_sided=True,blend_mode=u.BlendMode.BLEND_MASKED,opacity_mask_clip_value=.5)
# Only the camera side of a nearby jamb fades. Wall faces normal to
# the sightline, floors, other cameras and the shadow pass stay intact.
near=node('WorldPosition')
near.set_editor_property('world_position_shader_offset',u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
prop(calc(program('Clearance'),dict(Relative=near,Wall=node('VertexNormalWS')),1),'OPACITY_MASK')
dye=node('VertexColor')
finish=node('TextureCoordinate',coordinate_index=0)
where=node('TextureCoordinate',coordinate_index=1)
kind=node('TextureCoordinate',coordinate_index=2)
normal=node('VertexNormalWS')
along=node('VertexTangentWS')
# Towards the key light. Only the shading that the relief casts on itself reads it.
sun=vector('Sun',(.637,-.516,.574,1.))
cuts=data(relief)
sight=calc(program('Sight'),dict(Where=where,Kind=kind,Relief=cuts,Normal=normal,Along=along,Finish=finish,
    Eye=node('CameraVectorWS'),Sun=sun,Depth=scalar('Depth',1.)),4)
carve=calc(program('Carve'),dict(Where=where,Kind=kind,Relief=cuts,Sight=sight,Strength=scalar('Relief',1.)),4)
stain=calc(program('Stain'),dict(Where=where,Kind=kind,Pigment=data(pigment),Sight=sight),4)
coat=calc(program('Coat'),dict(Color=dye,Finish=finish,Kind=kind,Normal=normal,Along=along,Pos=node('WorldPosition'),
    Paint=data(meadow),Sun=sun,Weather=scalar('Weather',1.),Sight=sight,Carve=carve,Stain=stain))
prop(coat,'BASE_COLOR')
prop(calc(program('Bump'),dict(Carve=carve)),'NORMAL')
prop(calc(program('Gloss'),dict(Finish=finish,Carve=carve,Stain=stain),1),'ROUGHNESS')
prop(calc(program('Metal'),dict(Finish=finish,Stain=stain),1),'METALLIC')
prop(calc(program('Shelter'),dict(Carve=carve),1),'AMBIENT_OCCLUSION')
prop(calc(program('Shine'),dict(Carve=carve),1),'SPECULAR')
prop(calc(program('Glow'),dict(Tone=coat,Lamp=(dye,'A'))),'EMISSIVE_COLOR')
save()
