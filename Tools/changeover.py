"""Animate the equipment handoff in prop space, including the sliding pieces."""
from pathlib import Path
import unreal as u
home=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((home/'material_library.py').read_text(),'material_library.py','exec'))

material('M_Exchange',blend_mode=u.BlendMode.BLEND_MASKED,
         opacity_mask_clip_value=.5,two_sided=False)
col=node('VertexColor')
pbr=node('TextureCoordinate',coordinate_index=0)
xy=node('TextureCoordinate',coordinate_index=1)
z=node('TextureCoordinate',coordinate_index=2)
prop(col,'BASE_COLOR')
prop(calc('return saturate(Channels.x);',{'Channels':pbr},1),'ROUGHNESS')
prop(calc('return saturate(Channels.y);',{'Channels':pbr},1),'METALLIC')
sweep=calc("""
float3 p=float3(Plane.xy,Height.x)-float3(0.,0.,1.8);
float3 key=floor(p/2.26);
float3 q=frac(key*float3(.1031,.1030,.0973));
q+=dot(q,q.yzx+33.33);
float seed=frac((q.x+q.y)*q.z);
float span=length(p*float3(1.,1.36,1.05));
float stop=Radius-span;
float df=stop+(seed-.44)*8.0;
float flare=saturate(1.-abs(df-1.7)/6.6);
float fill=saturate(1.-abs(stop+1.)/19.);
return float3(df+.5,flare*flare,fill*fill);
""",dict(Plane=xy,Height=z,Radius=scalar('Reach',140.)))
prop(calc('return Edge.x;',dict(Edge=sweep),1),'OPACITY_MASK')
prop(calc("""
float3 spark=lerp(float3(.016,1.24,1.92),float3(.56,1.44,.16),Warm);
return C*(.057+Glow*4.)+Edge.y*float3(2.42,2.54,2.20)+Edge.z*spark*1.18;
""",dict(C=col,Glow=(col,'A'),Edge=sweep,Warm=scalar('Unfold',1.))),'EMISSIVE_COLOR')
save()
