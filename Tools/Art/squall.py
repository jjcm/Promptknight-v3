"""Author the storm outside the tide: rain, the air behind the wall, and water on the lens.

Standalone, like shade.py. It reads Tools/Art/Squall.ush and writes four assets of its own to
/Game/Reef: M_SquallRain, M_SquallVeil, M_SquallLens and T_SquallCover. It neither opens nor
changes anything made by Tools/materials.py. Bake again after any edit to the shader:

    NIGHT_ART=Art/squall.py bash Tools/ue.sh assets

NightSquall.cpp sets every parameter while a match is on. The defaults here all have a strength of
zero, so each material draws nothing until then.
"""
from pathlib import Path
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

# Rain moves its own length every few frames, and temporal antialiasing would keep about a sixth
# of it. Drawing it after that pass keeps each thread crisp. If a renderer drops the late pass,
# turn this off to draw with the other translucency and ask for a faster history instead.
CRISP=True

# Every program in the shader file starts at a line that names it.
programs={}
title=None
for line in (tool_dir/'Squall.ush').read_text().splitlines():
    if line.startswith('//! '):
        title=line[4:].strip()
        programs[title]=[]
    elif title:programs[title].append(line)
def program(key):
    return '\n'.join(programs[key])+'\n'

def choice(kind,*names):
    # Some of these have been renamed between engine versions. Use the first that this one knows.
    for name in names:
        if hasattr(kind,name):return getattr(kind,name)
    raise RuntimeError('No '+' or '.join(names))
def whole(label,start):
    # The plain pin of a vector parameter leaves out its fourth number.
    v=vector(label,start)
    return calc('return float4(Rgb,A);',{'Rgb':v,'A':(v,'A')},4)
def split(surface):
    prop(calc('return Surf.rgb;',{'Surf':surface}),'EMISSIVE_COLOR')
    prop(calc('return Surf.a;',{'Surf':surface},1),'OPACITY')
def weather():
    # Called once for each shader stage, so no two stages share a Custom node.
    return dict(Pos=node('WorldPosition'),Camera=node('CameraPositionWS'),Sec=node('Time'),
                Ring=whole('Ring',(0.,0.,0.,0.)),Wind=whole('Wind',(.309,.1418,2400.,1.)),
                Eye=whole('Eye',(1.7778,.0007,.46,70.)))
def marks():
    return dict(weather(),Front=whole('Front',(0.,0.,0.,0.)),Corner=node('TextureCoordinate',coordinate_index=0),
                Chart=node('TextureCoordinate',coordinate_index=1),Dice=node('TextureCoordinate',coordinate_index=2),
                Heart=whole('Heart',(0.,0.,0.,0.)),Box=whole('Box',(2500.,2500.,1800.,0.)))

# Before the game has read any roofs, each cell stands at the greatest height and stays dry.
cover=neutral('T_SquallCover',(255,255,128,128),True)

late=dict(translucency_pass=choice(u.MaterialTranslucencyPass,'MTP_AFTER_MOTION_BLUR')) if CRISP else dict(enable_responsive_aa=True)
material('M_SquallRain',two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT,
         blend_mode=u.BlendMode.BLEND_TRANSLUCENT,**late)
prop(calc(program('Rain placement'),dict(marks(),DriftA=whole('DriftA',(0.,0.,0.,0.)),DriftB=whole('DriftB',(0.,0.,0.,0.)),
    Rush=whole('Rush',(0.,0.,0.,0.)),Hero=whole('Hero',(0.,0.,0.,0.)),Grid=whole('Grid',(50.,64.,-400.,.37232)),
    Cover=node('TextureObjectParameter',-1160,0,parameter_name='Cover',texture=cover,
               sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))),'WORLD_POSITION_OFFSET')
split(calc(program('Rain colour'),dict(marks(),Screen=node('ScreenPosition'),
    SurfaceDepth=node('SceneDepth'),DropDepth=node('PixelDepth')),4))
save()

# A small box that rides on the camera. It covers each pixel once, whatever stands in front.
material('M_SquallVeil',two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT,
         blend_mode=u.BlendMode.BLEND_TRANSLUCENT,disable_depth_test=True)
prop(calc('return Camera;',dict(Camera=node('CameraPositionWS'))),'WORLD_POSITION_OFFSET')
split(calc(program('Storm air'),dict(weather(),Sight=node('CameraVectorWS'),Depth=node('SceneDepth'),
    Plane=node('PixelDepth'),Screen=node('ScreenPosition'),Open=scalar('Open',1.)),4))
save()

# After the tone curve. The HUD is drawn later still, so no drop can cover it.
material('M_SquallLens',material_domain=u.MaterialDomain.MD_POST_PROCESS,
         blendable_location=choice(u.BlendableLocation,'BL_SCENE_COLOR_AFTER_TONEMAPPING','BL_AFTER_TONEMAPPING'))
screen=node('ScreenPosition')
storm=whole('Storm',(0.,0.,0.,1.7778))
wet=calc(program('Lens water'),dict(Uv=screen,Storm=storm,Sec=node('Time')),4)
shot=node('SceneTexture',scene_texture_id=choice(u.SceneTextureId,'PPI_POST_PROCESS_INPUT0','PPI_POST_PROCESS_INPUT_0'),
          filtered=True)
wire(calc('return Uv+Wet.xy;',dict(Uv=screen,Wet=wet),2),shot)
prop(calc(program('Storm grade'),dict(Shot=shot,Wet=wet,Uv=screen,Storm=storm)),'EMISSIVE_COLOR')
save()
