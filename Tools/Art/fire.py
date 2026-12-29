"""Author just the animated hearth material. Shared with the full material pass."""
from pathlib import Path
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))
material('M_Fire',two_sided=False,shading_model=u.MaterialShadingModel.MSM_UNLIT,
         blend_mode=u.BlendMode.BLEND_TRANSLUCENT)
fuel=node('VertexColor')
fire=calc((tool_dir/'Fire.ush').read_text(),dict(Coordinates=fuel,Seed=(fuel,'A'),
    Box=node('TextureCoordinate'),Eye=node('CameraVectorWS'),Sec=node('Time'),
    Front=node('PixelDepth'),Solid=node('SceneDepth'),
    Camera=node('CameraPositionWS'),Pos=node('WorldPosition')),4)
prop(calc('return Flame.rgb;',{'Flame':fire}),'EMISSIVE_COLOR')
prop(calc('return Flame.a;',{'Flame':fire},1),'OPACITY')
save()
