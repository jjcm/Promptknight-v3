"""Build just the tiled pool material with NIGHT_ART=Art/basin.py bash Tools/ue.sh assets."""
from pathlib import Path
import unreal as u

directory = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / 'Tools/Art'
exec(compile((directory / 'material_library.py').read_text(), 'material_library.py', 'exec'))


def water_texture(name):
    texture = L.load_asset(BASE + '/T_' + name)
    assert texture, 'Build the island texture maps first with Tools/materials.py'
    return node('TextureObject', texture=texture, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)


material('M_Basin', two_sided=False, shading_model=u.MaterialShadingModel.MSM_UNLIT)
layout = node('VertexColor')
prop(calc((directory / 'Basin.ush').read_text(), {
    'Size': layout, 'Heading': (layout, 'A'), 'Local': node('TextureCoordinate'),
    'Cloud': water_texture('Sundown'), 'Waves': water_texture('Swell'),
    'Eye': node('CameraVectorWS'), 'Sec': node('Time'), 'Pos': node('WorldPosition'),
    'SunPath': vector('SunPath', (1., .72, 0., 0.)), 'Orbit': scalar('Orbit', 9.51),
    'Gain': scalar('Gain', 1.025)
}), 'EMISSIVE_COLOR')
save()
