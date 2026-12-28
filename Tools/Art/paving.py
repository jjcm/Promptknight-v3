"""Unreal asset recipe for M_Paving, the surface of the paved roads.

Standalone, like squall.py. It reads Tools/Art/Paving.ush and writes one asset of its own,
/Game/Reef/M_Paving. It needs T_Meadow and T_Palette from Tools/materials.py and changes neither,
nor anything else that script makes. Bake again after any edit to the shader:

    NIGHT_ART=Art/paving.py bash Tools/ue.sh assets

NightPaving.cpp lays the mesh that wears it and falls back to plain tar while it is missing. The
parameters are for art direction and can be tried on an instance without a bake. Wear ages the
painted lines, Dust is how much of the verge lies on the road and Relief is the depth of the grain.
Binder and Bleached are the asphalt in shade and after years of sun. Amber and Cream are the centre
line and the edge lines. All four colours are linear.
"""
from pathlib import Path
import re
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

for stem in ('T_Meadow','T_Palette'):
    if not L.does_asset_exist(BASE+'/'+stem):
        raise RuntimeError(stem+' is missing. Run Tools/materials.py first.')

def data(tex):
    return node('TextureObject',-1160,0,texture=tex,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

# Every part of the shader starts at a line that names it. A part may ask for another by name.
parts=dict(re.findall(r'^//= (\w+)\n(.*?)(?=^//= |\Z)',(tool_dir/'Paving.ush').read_text(),re.M|re.S))
def program(key):
    code=re.sub(r'^[ \t]*//@ (\w+)[ \t]*\n',lambda hit:parts[hit[1]],parts[key],flags=re.M)
    assert '//@' not in code,key
    return code

material('M_Paving',two_sided=False,blend_mode=u.BlendMode.BLEND_MASKED)
# The edge is cut where half of a pixel is pavement. With temporal antialiasing the cut is
# dithered, which blends the last few centimetres of asphalt into the ground instead of
# stepping. Engines that name these differently keep their defaults and a harder edge.
for key,value in dict(opacity_mask_clip_value=.5,dither_opacity_mask=True).items():
    try:m.set_editor_property(key,value)
    except Exception as error:u.log_warning('M_Paving keeps its default %s: %s'%(key,error))

where=node('WorldPosition')
lane=node('TextureCoordinate',coordinate_index=0)
gate=node('TextureCoordinate',coordinate_index=1)
tint=node('VertexColor')
field=calc(program('Field'),dict(Pos=where,Lane=lane,Pattern=data(L.load_asset(BASE+'/T_Meadow'))),4)
grit=calc(program('Grit'),dict(Pos=where),4)
cover=calc(program('Cover'),dict(Lane=lane,Gate=gate,Tint=tint,Field=field,Grit=grit),4)
paint=calc(program('Paint'),dict(Lane=lane,Gate=gate,Tint=tint,Field=field,Grit=grit,Wear=scalar('Wear',1.)),4)
tone=calc(program('Tone'),dict(Pos=where,Shade=(tint,'A'),Field=field,Grit=grit,Cover=cover,Paint=paint,
    Palette=data(L.load_asset(BASE+'/T_Palette')),Dust=scalar('Dust',1.),
    Binder=vector('Binder',(.047,.045,.072,1.)),Bleached=vector('Bleached',(.128,.121,.162,1.)),
    Amber=vector('Amber',(.78,.40,.075,1.)),Cream=vector('Cream',(.80,.75,.63,1.))))
prop(tone,'BASE_COLOR')
# The same fill that the ground under it gets, so a road in shade is no darker than its verge.
prop(times(tone,scalar('Scatter',.059)),'EMISSIVE_COLOR')
prop(calc(program('Gloss'),dict(Field=field,Cover=cover,Paint=paint),1),'ROUGHNESS')
prop(calc(program('Shine'),dict(Cover=cover),1),'SPECULAR')
prop(calc(program('Bump'),dict(Pos=where,Grit=grit,Cover=cover,Paint=paint,Strength=scalar('Relief',1.))),'NORMAL')
prop(calc('return Cover.x;',dict(Cover=cover),1),'OPACITY_MASK')
save()
