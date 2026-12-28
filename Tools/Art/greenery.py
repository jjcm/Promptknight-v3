"""Author the island-specific natural materials on copied Petalwake static meshes."""
from pathlib import Path
import json
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

BASE='/Game'
props=json.loads((tool_dir/'Tropics.json').read_text())
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
def spec(name,key,limit):
    loc='/Game/Woodland/'+name+'_'+key
    tex=L.load_asset(loc)
    assert tex,loc
    cmd='Night.BakeAtlas '+loc+' '+str(limit)
    u.SystemLibrary.execute_console_command(world,cmd)
    setopts(tex,max_texture_size=limit,lod_bias=0)
    L.save_loaded_asset(tex,False)
    return tex
measure={}
for name,(kind,res) in props.items():
    leaf=kind in ('leaf','bloom')
    paint=spec(name,'Paint',res)
    normal=spec(name,'Relief',min(1024,res))
    trace=spec(name,'Irradiance',min(1024,res))
    material('Grove_'+name,used_with_instanced_static_meshes=True,two_sided=leaf or kind=='skiff',dithered_lod_transition=True)
    surf=sampler('Paint',paint,'COLOR')
    relief=sampler('Engraving',normal,'NORMAL')
    light=sampler('Visibility',trace,'MASKS')
    coord=node('TextureCoordinate',coordinate_index=2)
    seed=node('PerInstanceRandom')
    code="""
float luma=dot(P,float3(.255,.65,.095));
float high=saturate(Grade.x*3.25);
float shadow=saturate(.38+.42*Light.r+.20*Light.g);
float3 color=lerp(float3(.008,.009,.022),P,1.24);
"""
    if leaf:
        code+="""
float veg=smoothstep(.09,.46,(P.g-P.r)/(.027+luma));
float3 lush=lerp(float3(.014,.196,.156),float3(.44,.739,.105),high*.34+luma*.67+.31*Rand);
float3 grass=lerp(float3(.014,.148,.125),lush,smoothstep(.018,.375,luma));
grass+=.55*P.g*float3(.12,.69,.36);
float3 petal=P*float3(1.79,1.36,1.51)+float3(.07,.019,.027);
color=lerp(petal,grass,veg);
color*=.66+.46*high;
"""
    elif kind=='rock':
        code+="""
float strata=Light.b-.50;
float3 warm=lerp(float3(.195,.11,.176),float3(.841,.527,.374),saturate(luma*1.64+strata*.17));
float3 cool=lerp(float3(.079,.079,.171),float3(.512,.467,.579),saturate(luma*1.75+strata*.19));
float3 core=lerp(cool,warm,.21+Rand*.49);
float top=step(.68,1.-Grade.y)*smoothstep(.06,.52,Grade.x);
float3 moss=float3(.088,.292,.173)*(.67+1.54*luma);
color=lerp(core,moss,top*smoothstep(.45,.684,Light.b+.17*Rand)*.65);
color*=.66+.38*high;
"""
    else:
        code+="""
float3 stain=lerp(float3(.19,.052,.106),float3(.81,.443,.185),saturate(luma*2.1));
color=lerp(P*float3(1.63,1.36,1.35),stain,.27);
color*=.86+.18*high;
"""
    code+="return max(float3(.018,.014,.021),color)*shadow;"
    result=calc(code,dict(P=surf,Grade=coord,Light=light,Rand=seed))
    prop(result,'BASE_COLOR')
    prop(calc('return normalize(lerp(float3(0,0,1),Map,.68));',dict(Map=relief)),'NORMAL')
    prop(calc('return saturate(.22+.47*L.r+.31*L.g);',dict(L=light),1),'AMBIENT_OCCLUSION')
    prop(const(.704 if leaf else .806),'ROUGHNESS')
    prop(const(.29 if leaf else .21),'SPECULAR')
    prop(times(result,scalar('Bounce',.127 if leaf else .076)),'EMISSIVE_COLOR')
    if leaf or kind=='skiff':
        program="""
float a=(Pos.x*.0032+Pos.y*.0018);
float b=Rand*6.283;
float wind=sin(a*.41+Sec*1.45+b*.3)+.53*sin(Sec*2.535+b+a);
float height=saturate(Grade.x*2.7);
float curl=sin(Pos.z*.021+a+2.31*Sec);
return float3(1.27*wind,.78*wind+.64*curl,.44*curl)*height*height*1.41;
""" if leaf else """
float a=1.172*Sec+Rand*6.28;
return float3(0.,0.,3.*sin(a)+2.5*cos(a*1.67)*Plane.x+1.3*sin(a*1.17)*(1.-Plane.y));
"""
        prop(calc(program,dict(Pos=node('WorldPosition'),Sec=node('Time'),Rand=seed,Grade=coord,
                               Plane=node('TextureCoordinate',coordinate_index=1))),'WORLD_POSITION_OFFSET')
    save()
    mesh=L.load_asset('/Game/Woodland/SM_'+name)
    assert mesh and mesh.get_material(0)==m, name
    bounds=mesh.get_bounding_box()
    measure[name]={'lower':list(bounds.min.to_tuple()),'upper':list(bounds.max.to_tuple()),
                   'levels':mesh.get_num_lods()}
    u.log(str(measure[name]))
out=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Canopy.json'
out.write_text(json.dumps(measure,indent=2))
