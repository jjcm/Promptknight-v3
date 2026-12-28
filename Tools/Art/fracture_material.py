"""Build the two-sided, depth-writing elimination material. See NightFracture.cpp."""
from pathlib import Path
import unreal as u
here=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((here/'material_library.py').read_text(),'material_library.py','exec'))

material('M_Fracture',used_with_skeletal_mesh=True,two_sided=True,blend_mode=u.BlendMode.BLEND_MASKED,
         shading_model=u.MaterialShadingModel.MSM_UNLIT,opacity_mask_clip_value=.5)
paint=sampler('Paint',neutral('T_Paint',(221,223,228,255),False),'COLOR')
pivots=node('TextureObjectParameter',-1160,0,parameter_name='Pivots',
            texture=neutral('T_Channels',(128,128,142,4),True),
            sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
shared=dict(Right=vector('Right',(0.,1.,0.,1.)),Forward=vector('Forward',(1.,0.,0.,1.)),
            Up=vector('Up',(0.,0.,1.,1.)),Fields=node('TextureCoordinate',coordinate_index=1),
            Pivots=pivots,Rows=scalar('Rows',1.),Here=node('WorldPosition'),
            Centre=vector('Centre',(0.,0.,0.,1.)),Age=scalar('Age',1.),Strike=vector('Strike',(0.,0.,0.,1.)),
            InverseSpan=scalar('InverseSpan',.01))
clock=(here/'FractureClock.ush').read_text()
# The same release time in the vertex and pixel programs. The packed
# pivot, noise and start time are constant over each entire piece.
# Give temporal antialiasing the actual prior position of every spinning
# plate. The skeletal pose itself is frozen, only the material is moving.
sample=node('PreviousFrameSwitch')
wire(shared['Age'],sample,'Current Frame')
wire(scalar('PreviousAge',1.),sample,'Previous Frame')
displace=calc(clock+(here/'FractureFlight.ush').read_text(),dict(shared,Age=sample,
    Carry=vector('Carry',(0.,0.,0.,1.))))
prop(displace,'WORLD_POSITION_OFFSET')
finish=calc(clock+(here/'FractureLight.ush').read_text(),dict(shared,
    Tint=paint,Axis=node('PixelNormalWS'),Eye=node('CameraVectorWS')),4)
prop(calc('return Finish.rgb;',dict(Finish=finish)),'EMISSIVE_COLOR')
prop(calc('return Finish.a;',dict(Finish=finish),1),'OPACITY_MASK')
save()
