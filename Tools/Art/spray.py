"""Build just the fountain jets with NIGHT_ART=Art/spray.py bash Tools/ue.sh assets."""
from pathlib import Path
import unreal as u

directory = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / 'Tools/Art'
exec(compile((directory / 'material_library.py').read_text(), 'material_library.py', 'exec'))
material('M_Spray', two_sided=False)
paint = node('VertexColor')
motion = dict(Track=node('TextureCoordinate'), Flow=paint, Phase=(paint, 'A'), Sec=node('Time'))
prop(calc((directory/'Spray.ush').read_text(), dict(motion, Axis=node('VertexNormalWS'))),
     'WORLD_POSITION_OFFSET')
ink = calc("""
float3 water=float3(.04,.52,.69);
float3 white=float3(.85,1.,1.);
if(Track.y>.5)return lerp(water,white,Track.y>2.5?.37:.79);
float pulse=Track.x-Sec/max(.3,Flow.b)+Phase;
float streak=sin(19.*pulse+4.*Flow.r)+.37*sin(38.*pulse+5.*Flow.g);
float mist=smoothstep(.68,1.,Track.x);
float lobe=smoothstep(.78,1.25,streak+.15*mist);
float bright=saturate(.04+.47*lobe+.35*mist+.4*Frost);
return lerp(water,white,bright);
""", dict(motion, Frost=node('Fresnel',exponent=2.9,base_reflect_fraction=0.)))
prop(ink,'BASE_COLOR')
prop(times(ink,const(.19)),'EMISSIVE_COLOR')
prop(const(.21),'ROUGHNESS')
prop(const(.38),'SPECULAR')
save()
