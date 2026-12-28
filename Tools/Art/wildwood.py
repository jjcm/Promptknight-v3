"""Paint, dress and generate the regional meshes offline. Call through bash Tools/ue.sh grove.

One call does everything the trees need, in order:
  1. leafwork.py paints any bark, leaf mass or leaf that is missing or stale
  2. the paintings are imported to /Game/Archipelago/Copse/T_*
  3. M_Wildwood is authored with its breeze, and M_WildwoodFar without one
  4. each species gets MI_Canopy_<region>_<choice> and a _Far twin
  5. Night.BakeWild writes the meshes, and they are checked

Compile the project first: step 5 runs the C++ that grows the trees. Set
NIGHT_PYTHON if the python3 on PATH has no numpy.
"""
import csv
import hashlib
import os
import subprocess
from pathlib import Path
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
exec(compile((root/'Tools'/'Art'/'material_library.py').read_text(), 'material_library.py', 'exec'))
COPSE = '/Game/Archipelago/Copse'
L.make_directory(COPSE)

# What each species wears: its bark, the mass of its crown and a single leaf.
# Regions and choices run in the order of the table in NightWildwood.cpp.
WEAR = [
    ['Furrow Ovate Ovate', 'Furrow Lance Lance', 'Furrow Ovate Ovate'],
    ['Plate Needle Fir', 'Plate Needle Needles', 'Paper Leaflet Ovate'],
    ['Cherry Blossom Petal', 'Cherry Blossom Petal', 'Cane Lance Lance', 'Smooth Ovate Ovate'],
    ['Smooth Palmate Ovate', 'Smooth Ovate Beech', 'Furrow Fan Fan'],
    ['Furrow Leaflet Pinna', 'Rib Blossom Petal', 'Husk Blossom Sword'],
    ['Furrow Ovate Ovate', 'Plate Needle Needles', 'Plate Cedar Fir'],
    ['Crust Facet Frost', 'Crust Facet Frost', 'Crust Rime Frost'],
    ['Flesh Cap Gill', 'Flesh Cap Shelf', 'Scale Cap Pinna', 'Flesh Cap Gill'],
]
# How far a crest is polished below the roughness in the mesh.
POLISH = {
    'Bark': dict(Furrow=.05, Plate=.06, Paper=.16, Cherry=.34, Smooth=.18, Cane=.16, Rib=.14, Husk=.05, Crust=.22, Flesh=.12, Scale=.12),
    'Mass': dict(Ovate=.16, Lance=.2, Needle=.12, Leaflet=.14, Blossom=.1, Palmate=.16, Fan=.14, Cedar=.12, Facet=.05, Rime=.24, Cap=.04),
    'Blade': dict(Ovate=.24, Lance=.26, Fir=.14, Needles=.16, Petal=.14, Beech=.2, Fan=.2, Pinna=.16, Sword=.08, Frost=.04, Gill=.05, Shelf=.05),
}
# How much light a single leaf lets through.
GLASSY = dict(Ovate=.5, Lance=.55, Fir=.2, Needles=.22, Petal=.6, Beech=.6, Fan=.62, Pinna=.5, Sword=.12, Frost=.35, Gill=.15, Shelf=.15)


# ---- Paint.

def paint():
    # The editor's own Python would leak its paths into another interpreter.
    env = {k: v for k, v in os.environ.items() if k not in ('PYTHONHOME', 'PYTHONPATH')}
    tool = str(root/'Tools'/'Art'/'leafwork.py')
    python = os.environ.get('NIGHT_PYTHON', 'python3')
    done = subprocess.run([python, tool], env=env, cwd=str(root), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for line in done.stdout.splitlines():
        u.log(line)
    if done.returncode:
        raise RuntimeError(f'leafwork.py failed. Try {python} {tool} in a shell; it needs numpy. Its last words:\n{done.stdout[-2000:]}')

def chart(stem):
    file = root/'Saved'/'Grove'/(stem+'.png')
    path = COPSE+'/T_'+stem
    digest = hashlib.sha256(file.read_bytes()).hexdigest()
    tag = 'GroveSHA256'
    tex = L.load_asset(path) if L.does_asset_exist(path) else None
    if tex is None or L.get_metadata_tag(tex, tag) != digest:
        A.import_asset_tasks([setopts(u.AssetImportTask(), filename=str(file), destination_path=COPSE,
            destination_name='T_'+stem, automated=True, save=True, replace_existing=True, replace_existing_settings=True)])
        tex = L.load_asset(path)
        assert tex, path
    setopts(tex, srgb=False, compression_settings=u.TextureCompressionSettings.TC_BC7, never_stream=True)
    if stem.startswith('Blade'):
        # Heel and tip are different ends. Only the sides may wrap.
        setopts(tex, address_y=u.TextureAddress.TA_CLAMP)
    L.set_metadata_tag(tex, tag, digest)
    assert L.save_loaded_asset(tex, False)
    return tex


# ---- The material.

def beside_camera():
    """Position measured from the camera. World coordinates are too coarse at
    the rim of the island to take slopes between neighbouring pixels."""
    here = node('WorldPosition')
    try:
        here.set_editor_property('world_position_shader_offset', u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    except Exception as error:
        u.log_warning(f'Bark relief falls back to world coordinates: {error}')
    return here

# Key.x carries the coat of a surface, as ECoat numbers them: 0 plain paint,
# 1 bark, 2 a mass of leaves, 3 a single leaf, 4 split wood.
LOOK = """
int coat=(int)Key.x;
float2 dx=ddx(Chart),dy=ddy(Chart);
if(coat==1)return Texture2DSampleGrad(Bark,BarkSampler,Chart,dx,dy);
if(coat==2)
{
    // The same leaves again, far larger and turned, break up the repeat.
    float4 near=Texture2DSampleGrad(Mass,MassSampler,Chart,dx,dy);
    float wide=Texture2DSampleGrad(Mass,MassSampler,Chart.yx*.173,dx.yx*.173,dy.yx*.173).b;
    near.b+=.55*(wide-.5);
    return near;
}
if(coat==3)
{
    float2 fit=float2(.5,1.);
    return Texture2DSampleGrad(Blade,BladeSampler,Chart*fit+float2(.5,0.),dx*fit,dy*fit);
}
if(coat==4)
{
    // Fresh wood is the figure of the bark drawn out along the grain.
    float2 fit=float2(2.3,.21);
    float4 grain=Texture2DSampleGrad(Bark,BarkSampler,Chart*fit,dx*fit,dy*fit);
    grain.xy=lerp(float2(.5,.5),grain.xy,.45);
    grain.a=lerp(.75,grain.a,.4);
    return grain;
}
return Texture2DSampleGrad(Grain,GrainSampler,Chart,dx,dy);
"""
# The mesh has no useful tangents. Both axes of the map are found on screen, so
# any chart will do, mirrored or not. Each keeps unit length because the maps
# hold real slopes.
RELIEF = """
int coat=(int)Key.x;
float3 n=normalize(Up)*Side;
float3 px=ddx(Pos),py=ddy(Pos);
float2 ux=ddx(Chart),uy=ddy(Chart);
float3 a=cross(py,n),b=cross(n,px);
float hand=dot(px,a)<0.?-1.:1.;
float3 t=hand*(a*ux.x+b*uy.x),s=hand*(a*ux.y+b*uy.y);
t*=rsqrt(max(dot(t,t),1e-20));
s*=rsqrt(max(dot(s,s),1e-20));
float depth=coat==1?1.:coat==2?.88:coat==3?.8:coat==4?.7:.5*smoothstep(.25,.86,Finish.x);
// What rises on the face of a leaf sinks on its back.
float2 slope=(Look.xy-.5)*(4.*depth*Side);
return normalize(n-t*slope.x-s*slope.y);
"""
# Everything is relative to the colour the tree was modelled in. At a distance
# the maps average out and leave exactly that colour behind.
COLOUR = """
float grip=(int)Key.x==0?.6*smoothstep(.25,.86,Finish.x):1.;
float lift=(Look.b-.5)*grip;
float air=lerp(1.,max(Look.a,.02)/.75,grip);
float3 c=pow(max(Color,.0001),1.-.55*lift);
c*=lerp(float3(.8,.9,1.06),float3(1.2,1.1,.94),.5+lift)*(1.+1.1*lift);
return c*pow(air,float3(1.15,1.,.92));
"""
# The trunk gives a little and mostly downwind, limbs swing across it on their
# own time, and each leaf trembles to its own beat. Gusts cross the island, and
# the heading is the one that combs the grass and the Windward trees. All of it
# is gone before the coarse mesh takes over.
BREEZE = """
float still=smoothstep(5200.,9400.,distance(Camera,Pos));
if(still>=1.)return float3(0.,0.,0.);
float way=.43+.52*sin(Pos.x*.00031+1.6*sin(Pos.y*.00021))+.31*sin(Pos.y*.00083-Pos.x*.00047);
float2 wind=float2(cos(way),sin(way)),off=float2(-wind.y,wind.x);
float run=dot(Pos.xy,float2(.909,.417));
float gust=.56+.3*sin(run*.00105-.55*Sec)+.14*sin(run*.0027+Pos.y*.0009-1.07*Sec);
float own=6.2832*Rand;
float pace=(1.15+.5*Rand)*Sec+own;
float2 lean=wind*(4.6+4.2*(sin(pace)+.35*sin(2.17*pace+1.7*own)))+off*(1.3*sin(.83*pace+2.1*own));
float limb=(1.7+.5*Rand)*Sec+own+dot(Pos,float3(.0093,.0117,.0071));
float2 swing=wind*(2.1*sin(limb))+off*(1.5*sin(1.37*limb+1.9));
float bob=2.6*sin(1.19*limb+.8);
float beat=frac(Key.x);
float leaf=(5.2+3.1*beat)*Sec+40.*beat+own;
float tremble=1.15*gust*Key.y*(sin(leaf)+.5*sin(1.73*leaf+9.*beat));
return (float3(lean*Give.x+swing*Give.y,bob*Give.y)+Up*tremble)*(gust*(1.-still));
"""

# A nearby spray of needles can cut the sightline behind a moving driver
# while leaving the trunk well outside its path. Keep trunks and their
# collision solid. Apply the cut only on the close material in camera passes.
CLEARANCE = """
if (GetShadowReplaceState()) return 1.;
// Give.y is zero on the continuous trunk and rises along free limbs.
// A twig tight against the camera can fall inside the near clip plane.
bool wood = (int)Key.x < 2;
if (wood && Give.y < .022) return 1.;
float d = length(Pos);
if (d > 555.) return 1.;
float2 offset = (Screen.xy - float2(.5, .61)) * float2(1.58, 1.);
float focus = 1. - smoothstep(.19, .57, length(offset));
float start = wood ? lerp(89., 159., focus) : lerp(102., 338., focus);
float show = smoothstep(start, start + (wood ? 106. : 163.), d);
float2 p = floor(Parameters.SvPosition.xy);
float stipple = frac(52.982 * frac(dot(p, float2(.06711, .005837))));
return saturate(.5 + show - max(.003, stipple));
"""


def wood(name, charts, breeze):
    material(name, two_sided=True, used_with_instanced_static_meshes=True, tangent_space_normal=False,
             blend_mode=u.BlendMode.BLEND_MASKED if breeze else u.BlendMode.BLEND_OPAQUE,
             opacity_mask_clip_value=.5, shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    linear = u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    dye = node('VertexColor')
    finish, place, key, give = (node('TextureCoordinate', coordinate_index=k) for k in range(4))
    maps = {slot: node('TextureObjectParameter', -1160, 0, parameter_name=slot, texture=charts[default], sampler_type=linear)
            for slot, default in (('Bark', 'Bark_Furrow'), ('Mass', 'Mass_Ovate'), ('Blade', 'Blade_Ovate'))}
    maps['Grain'] = node('TextureObject', -1160, 0, texture=charts['Grain'], sampler_type=linear)
    look = calc(LOOK, dict(Chart=place, Key=key, **maps), 4)
    up = node('VertexNormalWS')
    shade = calc(COLOUR, dict(Look=look, Color=dye, Finish=finish, Key=key))
    prop(shade, 'BASE_COLOR')
    prop(calc(RELIEF, dict(Look=look, Chart=place, Key=key, Finish=finish, Up=up,
                           Side=node('TwoSidedSign'), Pos=beside_camera())), 'NORMAL')
    prop(calc("""
int coat=(int)Key.x;
float shine=coat==1?Polish.x:coat==2?Polish.y:coat==3?Polish.z:0.;
return clamp(Finish.x-shine*(.4+1.2*Look.b),.06,1.);
""", dict(Look=look, Finish=finish, Key=key, Polish=vector('Polish', (.1, .15, .2, 1.))), 1), 'ROUGHNESS')
    prop(calc('return saturate(Finish.y);', dict(Finish=finish), 1), 'METALLIC')
    prop(calc('int coat=(int)Key.x; return coat==0?.5:coat==3?.4:.3;', dict(Key=key), 1), 'SPECULAR')
    prop(calc("""
int coat=(int)Key.x;
return C*(coat==3?Glassy:coat==2?.35*Glassy:0.);
""", dict(C=shade, Key=key, Glassy=scalar('Glassy', .5))), 'SUBSURFACE_COLOR')
    prop(calc('return (int)Key.x==0?1.:.35+.65*saturate(Look.a/.75);', dict(Look=look, Key=key), 1), 'AMBIENT_OCCLUSION')
    prop(calc('return C*(.069+Glow*4.);', dict(C=shade, Glow=(dye, 'A'))), 'EMISSIVE_COLOR')
    if breeze:
        prop(calc(CLEARANCE,dict(Key=key, Give=give, Pos=beside_camera(), Screen=node('ScreenPosition')),1),'OPACITY_MASK')
        prop(calc(BREEZE, dict(Pos=node('WorldPosition'), Camera=node('CameraPositionWS'), Sec=node('Time'),
                               Rand=node('PerInstanceRandom'), Key=key, Give=give, Up=up)), 'WORLD_POSITION_OFFSET')
    # The instances below look their parameters up in the compiled graph.
    E.recompile_material(m)
    save()
    return m

def dress(name, parent, maps, polish, glassy):
    path = COPSE+'/'+name
    suit = L.load_asset(path) if L.does_asset_exist(path) else \
        A.create_asset(name, COPSE, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    assert suit, path
    E.set_material_instance_parent(suit, parent)
    for slot, tex in maps.items():
        E.set_material_instance_texture_parameter_value(suit, slot, tex)
    E.set_material_instance_vector_parameter_value(suit, 'Polish', u.LinearColor(*polish, 1.))
    E.set_material_instance_scalar_parameter_value(suit, 'Glassy', glassy)
    E.update_material_instance(suit)
    # The setters do not report failure, so ask what is there now.
    for slot, tex in maps.items():
        assert E.get_material_instance_texture_parameter_value(suit, slot) == tex, (name, slot)
    assert abs(E.get_material_instance_scalar_parameter_value(suit, 'Glassy')-glassy) < 1e-4, name
    assert L.save_loaded_asset(suit, False)


if os.environ.get('NIGHT_SPECIES'):
    # Rebuild only the chosen meshes when their materials are unchanged.
    names = os.environ['NIGHT_SPECIES'].split(',')
    assert names and all(n.startswith('SM_') and n.isidentifier() for n in names)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    saved = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))
    out = saved/'SelectedPlants.csv'
    out.unlink(missing_ok=True)
    u.SystemLibrary.execute_console_command(world, 'Night.BakeWild ' + ' '.join(names))
    with out.open() as catalogue:
        changed = {row['name']: row for row in csv.DictReader(catalogue)}
    assert set(names) == set(changed)
    for name, entry in changed.items():
        assert int(entry['tris']) > 0 and float(entry['height']) > 0
        if 'Groundcover' not in name:
            assert 0 < int(entry['coarse']) < int(entry['tris'])
    inventory = saved/'Plants.csv'
    if inventory.exists():
        with inventory.open() as source:
            records = list(csv.DictReader(source))
        with inventory.with_suffix('.tmp').open('w') as target:
            writer = csv.DictWriter(target, fieldnames=list(records[0]), lineterminator='\n')
            writer.writeheader()
            writer.writerows(changed.get(row['name'], row) for row in records)
        inventory.with_suffix('.tmp').replace(inventory)
    u.log(f'Validated {len(changed)} selected species.')
elif os.environ.get('NIGHT_CANOPY_MATERIAL'):
    charts={stem:L.load_asset(COPSE+'/T_'+stem) for stem in ('Bark_Furrow','Mass_Ovate','Blade_Ovate','Grain')}
    assert all(charts.values())
    wood('M_Wildwood', charts, True)
else:
    paint()
    stems = ['Grain']
    for trees in WEAR:
        for wear in trees:
            for slot, kind in zip(POLISH, wear.split()):
                if f'{slot}_{kind}' not in stems:
                    stems.append(f'{slot}_{kind}')
    charts = {stem: chart(stem) for stem in stems}
    near, far = wood('M_Wildwood', charts, True), wood('M_WildwoodFar', charts, False)
    for region, trees in enumerate(WEAR):
        for choice, wear in enumerate(trees):
            kinds = dict(zip(POLISH, wear.split()))
            maps = {slot: charts[f'{slot}_{kind}'] for slot, kind in kinds.items()}
            polish = [POLISH[slot][kind] for slot, kind in kinds.items()]
            for suffix, parent in (('', near), ('_Far', far)):
                dress(f'MI_Canopy_{region}_{choice}{suffix}', parent, maps, polish, GLASSY[kinds['Blade']])
    u.log(f'Dressed {sum(map(len, WEAR))} trees from {len(charts)} paintings.')

    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    out = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / 'Plants.csv'
    out.unlink(missing_ok=True)
    u.SystemLibrary.execute_console_command(world, 'Night.BakeWild')
    with out.open() as catalogue:
        entries = list(csv.DictReader(catalogue))
    assert len(entries) >= 64
    assert sum("Shrub" in row["name"] for row in entries) == 24
    assert sum("Crag" in row["name"] for row in entries) == 16
    assert sum("Canopy" in row["name"] for row in entries) == sum(map(len, WEAR))
    for entry in entries:
        assert int(entry['tris']) > 0 and float(entry['height']) > 0
        if 'Groundcover' not in entry['name']:
            assert 0 < int(entry['coarse']) < int(entry['tris'])
        if 'Canopy' in entry['name']:
            # Both distances must have picked up the suit made for them.
            mesh = L.load_asset(COPSE+'/'+entry['name'])
            suit = entry['name'].replace('SM_', 'MI_', 1)
            assert mesh.get_num_lods() == 2, entry['name']
            assert [mesh.get_material(k).get_name() for k in (0, 1)] == [suit, suit+'_Far'], entry['name']
    u.log(f'Validated {len(entries)} island species.')
