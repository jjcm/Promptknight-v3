"""Skeletal shield overlay and articulated loot finishes. Run via ue.sh assets."""
from pathlib import Path
import unreal as u
here=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((here/'material_library.py').read_text(),'material_library.py','exec'))

# A translucent pass exists only during a hit. The underlying rig, its
# textures and any other actors wearing the same outfit stay untouched.
material('M_Ward',used_with_skeletal_mesh=True,blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
         shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True)
# Raise this second pass a few millimetres toward the eye so a folded
# sleeve and a metallic back plate remain visible on the depth buffer.
prop(calc("return normalize(Eye-Here)*.68;",dict(Eye=node("CameraPositionWS"),Here=node("WorldPosition"))),'WORLD_POSITION_OFFSET')
glow=calc((here/'Ward.ush').read_text(),dict(
     Pos=node('WorldPosition'),Origin=vector('Strike',(0.,0.,0.,1.)),Eye=node('CameraVectorWS'),
     Axis=node('PixelNormalWS'),Life=scalar('Age',0.),Cracked=scalar('Cracked',0.),
     Side=vector('Direction',(0.,0.,1.,1.)),Heat=scalar('Heat',0.)),4)
prop(calc('return Surface.rgb;',dict(Surface=glow)),'EMISSIVE_COLOR')
prop(calc('return Surface.a;',dict(Surface=glow),1),'OPACITY')
save()

# The marks are in the weapon's space, including the travelling bolt
# and magazine. No world-aligned pattern slides as the weapon turns.
material('M_Regalia',two_sided=False)
coat=node('VertexColor')
channels=node('TextureCoordinate',coordinate_index=0)
xy=node('TextureCoordinate',coordinate_index=1)
z=node('TextureCoordinate',coordinate_index=2)
tier=scalar('Rank',4.)
plate=calc((here/'Plate.ush').read_text(),dict(Old=coat,Glow=(coat,'A'),
           Channels=channels,Plane=xy,Height=z,Grade=tier),4)
prop(calc('return Metal.rgb;',dict(Metal=plate)),'BASE_COLOR')
prop(calc('return saturate(Metal.a);',dict(Metal=plate),1),'METALLIC')
prop(calc('return lerp(max(.33,Channels.x),.265-.036*Grade,saturate(Metal.a));',
          dict(Metal=plate,Channels=channels,Grade=tier),1),'ROUGHNESS')
prop(calc((here/'Glint.ush').read_text(),dict(Plate=plate,Glow=(coat,'A'),Plane=xy,Height=z,Grade=tier,
          Eye=node('CameraVectorWS'),Axis=node('PixelNormalWS'),Sec=node('Time'))),'EMISSIVE_COLOR')
save()
