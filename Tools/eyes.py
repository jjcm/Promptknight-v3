"""Author the curved cornea and moving lid materials in the Editor."""
from pathlib import Path
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

material('M_Cornea',two_sided=False)
field=node('TextureCoordinate',coordinate_index=0)
border=node('TextureCoordinate',coordinate_index=1)
params=dict(P=field,Line=border,Seam=node('VertexColor'),Look=vector('Look',(0.,0.,0.,0.)),
    Eye=vector('Eye',(.08,.041,.021,1.)),White=vector('White',(.94,.89,.78,1.)),
    Pattern=vector('Pattern',(.35,.62,0.,1.)))
base=calc("""
float2 p=P-Look.xy;
float radius=max(.2,Pattern.x);
float2 q=p/radius;
float r=length(q);
float a=atan2(q.y,q.x+.0001);
float top=Look.z*Seam.r;
float bot=1.-Look.z+top;
float toLid=min(Line.y-top,(bot-Line.y)*1.65);
float toRim=min(toLid,1.12*min(Line.x,1.-Line.x));
float3 dark=float3(.004,.002,.008);
float3 white=White*(.88+.12*smoothstep(.11,.59,Line.y));
float streak=sin(a*52.+2.*cos(a*13.+r*8.))*.072+cos(a*94.+.72*sin(a*16.))*.046;
float under=smoothstep(-.83,.88,q.y);
float3 color=Eye*(.58+1.03*under+streak+.093*cos(r*21.+sin(11.*a)));
color*=.29+.71*(1.-smoothstep(.79,1.,r));
color+=float3(.053,.033,.016)*smoothstep(.55,.96,q.y)*(1.-smoothstep(.81,1.,r));
color=lerp(dark+Eye*.017,color,smoothstep(Pattern.y-.022,Pattern.y+.022,r));
color=lerp(color,white,smoothstep(.974,1.017,r));
float2 s=q+Look.xy/radius*.51;
float shine=1.-smoothstep(.121,.177,length(s-float2(-.323,-.443)));
shine+=.69*(1.-smoothstep(.045,.097,length(s-float2(.437,.369))));
float ambient=exp(-dot(s+float2(.09,.47),s+float2(.09,.47))*8.);
color+=float3(.031,.059,.085)*ambient;
color+=float3(1.45,1.52,1.63)*shine;
color*=.59+.41*smoothstep(.02,.37,toLid);
return lerp(dark,color,smoothstep(.016,.062,toRim));
""",params)
prop(base,'BASE_COLOR')
prop(times(base,scalar('Fill',.21)),'EMISSIVE_COLOR')
prop(const(.293),'ROUGHNESS')
prop(const(.267),'SPECULAR')
save()

material('M_Lid',two_sided=False)
paint=node('VertexColor')
uv=node('TextureCoordinate',coordinate_index=0)
tint=calc("""
float lashBand=1.-smoothstep(.0,.008,Strip.y);
float edge=1.-smoothstep(.0,.034,Strip.y);
float crease=1.-smoothstep(.0,.23,Strip.x);
float3 dye=Color*(1.015-.173*crease-.166*edge);
return lerp(dye,Color*.069+float3(.008,.002,.005),lashBand);
""",dict(Strip=uv,Color=paint))
prop(tint,'BASE_COLOR')
prop(times(tint,scalar('Fill',.114)),'EMISSIVE_COLOR')
prop(const(.66),'ROUGHNESS')
prop(const(.22),'SPECULAR')
save()
