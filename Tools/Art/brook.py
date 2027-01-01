"""Rebuild the stream surface with NIGHT_ART=Art/brook.py bash Tools/ue.sh assets."""
from pathlib import Path
import unreal as u

directory = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / 'Tools/Art'
exec(compile((directory / 'material_library.py').read_text(), 'material_library.py', 'exec'))


def pattern(name):
    texture = L.load_asset(BASE + '/T_' + name)
    assert texture, 'Build the island texture maps first with Tools/materials.py'
    return node('TextureObject', texture=texture, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)


material('M_Brook', two_sided=True, tangent_space_normal=False,
         blend_mode=u.BlendMode.BLEND_MASKED, opacity_mask_clip_value=.5,
         dither_opacity_mask=True)
# Use the same temporal coverage as the paths. Fade only over the sea.
finish = node('TextureCoordinate')
prop(calc('return saturate((Finish.x-.12)/.14);', dict(Finish=finish), 1), 'OPACITY_MASK')
flow = calc((directory / 'Brook.ush').read_text(), {
    'Waves': pattern('Swell'), 'Gravel': pattern('Meadow'),
    'Eye': node('CameraVectorWS'), 'Sec': node('Time'),
    'Finish': finish, 'Pos': node('WorldPosition'),
    'Course': node('TextureCoordinate', coordinate_index=1),
    'SectionData': node('TextureCoordinate', coordinate_index=2),
    'Tilt': node('TextureCoordinate', coordinate_index=3)
}, 4)
# xy carries the perturbed normal. z = bed visibility, w = breaking waves.
params = dict(Surface=flow, Tint=node('VertexColor'))
color = calc("""
float3 bank = float3(.16,.34,.28) + Tint*.5;
float3 water = Tint*(.53 + Surface.z*1.2) + bank*Surface.z*.23;
return lerp(water,float3(.73,.92,.99),Surface.w);
""", params)
prop(color, 'BASE_COLOR')
prop(calc('return normalize(float3(Surface.xy,1.));', dict(Surface=flow)), 'NORMAL')
prop(calc('return .21+.29*Surface.w;', dict(Surface=flow), 1), 'ROUGHNESS')
prop(calc('return Water*.17;', dict(Water=color)), 'EMISSIVE_COLOR')
save()
