"""Update only terrain and exposed cliff faces with NIGHT_ART=Art/bedrock.py bash Tools/ue.sh assets."""
from pathlib import Path
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

def paint_texture(stem):
    texture=L.load_asset(BASE+'/T_'+stem)
    assert texture,stem
    return node('TextureObject',-1160,0,texture=texture,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

def wall_texture(stem):
    name='T_'+stem
    if not L.does_asset_exist(BASE+'/'+name):
        task=setopts(u.AssetImportTask(),filename=str(tool_dir/(name+'.png')),
                     destination_path=BASE,destination_name=name,automated=True,save=True)
        A.import_asset_tasks([task])
        tex=L.load_asset(BASE+'/'+name)
        assert tex,name
        # The shader reads the original painted channel values as relief.
        setopts(tex,srgb=False,compression_settings=u.TextureCompressionSettings.TC_DEFAULT)
        assert L.save_loaded_asset(tex,False)
    return paint_texture(stem)

def bed_inputs():
    return dict(Pattern=paint_texture('Meadow'),Granite=wall_texture('Granite'),
                Sandstone=wall_texture('Sandstone'),RockNormal=node('PixelNormalWS'))

def stone_source(key):
    source=(tool_dir/(key+'.ush')).read_text()
    assert source.count('//@ beds')==1
    return source.replace('//@ beds',(tool_dir/'Beds.ush').read_text())

material('M_Lawn',two_sided=False)
col=node('VertexColor')
lawn=dict(**bed_inputs(),Palette=paint_texture('Palette'),Pos=node('WorldPosition'),Tint=col,
          Trail=(col,'A'),Bank=node('TextureCoordinate',coordinate_index=0),
          Mineral=node('TextureCoordinate',coordinate_index=1),Ore=node('TextureCoordinate',coordinate_index=2),
          Spur=node('TextureCoordinate',coordinate_index=3))
v=calc(stone_source('Lawn'),lawn)
prop(v,'BASE_COLOR')
prop(times(v,scalar('Scatter',.059)),'EMISSIVE_COLOR')
prop(const(.89),'ROUGHNESS')
prop(const(.19),'SPECULAR')
save()

material('M_Scarp',two_sided=False)
col=node('VertexColor')
stone_uv=node('TextureCoordinate',coordinate_index=0)
stone_colour=calc(stone_source('Scarp'),dict(**bed_inputs(),Pigment=col,
    Pos=node('WorldPosition'),Glow=(col,'A'),Finish=stone_uv))
prop(stone_colour,'BASE_COLOR')
prop(calc('return saturate(Finish.x);',{'Finish':stone_uv},1),'ROUGHNESS')
prop(const(0.),'METALLIC')
prop(calc('return C*(.057+Glow*4.);',{'C':stone_colour,'Glow':(col,'A')}),'EMISSIVE_COLOR')
save()
