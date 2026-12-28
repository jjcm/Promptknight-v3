"""Unreal asset recipe for soft contact occlusion on static scenery."""
from pathlib import Path
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

material('M_Contact', material_domain=u.MaterialDomain.MD_DEFERRED_DECAL,
         blend_mode=u.BlendMode.BLEND_TRANSLUCENT)
prop(vector('Ink',(.009,.006,.018,1.)),'BASE_COLOR')
prop(calc("""float2 P=2.0*Coords.xy-1.0;
float r=dot(P,P);
float f=saturate(1.0-r);
return f*f*(0.44+0.56*f*f)*Amount;""",
          {'Coords':node('TextureCoordinate'),'Amount':scalar('Weight',.4)},1),'OPACITY')
save()
