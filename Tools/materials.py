from pathlib import Path
import unreal as u
tool_dir=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools'/'Art'
exec(compile((tool_dir/'material_library.py').read_text(),'material_library.py','exec'))

paint=neutral('T_Paint',(221,223,228,255),False)
surface=neutral('T_Channels',(128,128,142,4),True)

material('M_Cast',used_with_skeletal_mesh=True,two_sided=True)
base=sampler('Paint',paint,'COLOR')
d=sampler('Surface',surface,'LINEAR_COLOR')
prop(base,'BASE_COLOR')
prop(d,'ROUGHNESS','B')
prop(d,'METALLIC','A')
prop(calc('float2 v=(Tex.rg*2.0-1.0)*Gain; return normalize(float3(v,sqrt(saturate(1.0-dot(v,v)))));',
          {'Tex':d,'Gain':scalar('Relief',.78)}),'NORMAL')
prop(const(.34),'SPECULAR')
fill=times(base,scalar('Bounce',.105))
edge=times(node('Fresnel',exponent=3.9,base_reflect_fraction=.0),vector('Edge',(.031,.082,.155,1)))
pulse=times(vector('Signal',(.035,.58,1.,1)),scalar('Pulse',0.))
prop(plus(plus(fill,edge),pulse),'EMISSIVE_COLOR')
save()

material('M_Enamel',two_sided=False,used_with_instanced_static_meshes=True)
col=node('VertexColor')
pbr=node('TextureCoordinate',coordinate_index=0)
prop(col,'BASE_COLOR')
prop(calc('return saturate(Channels.x);',{'Channels':pbr},1),'ROUGHNESS')
prop(calc('return saturate(Channels.y);',{'Channels':pbr},1),'METALLIC')
prop(calc('return C*(0.057+Glow*4.0);',{'C':col,'Glow':(col,'A')}),'EMISSIVE_COLOR')
save()

material('M_Field',two_sided=True,used_with_instanced_static_meshes=True)
col=node('VertexColor')
prop(col,'BASE_COLOR')
prop(const(.81),'ROUGHNESS')
prop(const(.23),'SPECULAR')
prop(times(col,scalar('Fill',.081)),'EMISSIVE_COLOR')
save()

material('M_Color',two_sided=True,used_with_instanced_static_meshes=True)
base=vector('Color',(.48,.55,.72,1.))
prop(base,'BASE_COLOR')
prop(scalar('Roughness',.49),'ROUGHNESS')
prop(scalar('Metallic',0.),'METALLIC')
prop(times(base,scalar('Glow',.074)),'EMISSIVE_COLOR')
save()
for k in ['Glow','Sky','Add','Glass']:
    params=dict(shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,used_with_instanced_static_meshes=True)
    if k=='Add':params['blend_mode']=u.BlendMode.BLEND_ADDITIVE
    if k=='Glass':params['blend_mode']=u.BlendMode.BLEND_TRANSLUCENT
    if k=='Sky':params['is_sky']=True
    material('M_'+k,**params)
    v=node('VertexColor')
    tint=vector('Color',(1.,1.,1.,1.))
    prop(times(times(tint,v),scalar('Lux',1.0)),'EMISSIVE_COLOR')
    if k in ['Add','Glass']:
        prop(times(v,scalar('Opacity',1.),src='A'),'OPACITY')
    save()

# The land, water and backdrop read their maps in linear space.
source=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
def island_map(stem):
    file=source/'Art'/'Islands'/(stem+'.png')
    path=BASE+'/T_'+stem
    # Reimport an amended atlas even after a UE edit-only build. A stale
    # road texture and a fresh collision archive can still load successfully.
    import hashlib
    digest=hashlib.sha256(file.read_bytes()).hexdigest()
    present=L.load_asset(path) if L.does_asset_exist(path) else None
    key='IslandPaintSHA256'
    if present is None or L.get_metadata_tag(present,key)!=digest or '-RebuildFields' in u.SystemLibrary.get_command_line():
        assert file.exists(),file
        task=setopts(u.AssetImportTask(),filename=str(file),destination_path=BASE,destination_name='T_'+stem,
            automated=True,save=True,replace_existing=True,replace_existing_settings=True)
        A.import_asset_tasks([task])
    tex=L.load_asset(path)
    setopts(tex,srgb=False,compression_settings=u.TextureCompressionSettings.TC_BC7,never_stream=True)
    L.set_metadata_tag(tex,key,digest)
    if stem=='Sundown':
        setopts(tex,address_y=u.TextureAddress.TA_CLAMP,lod_group=u.TextureGroup.TEXTUREGROUP_SKYBOX)
    L.save_loaded_asset(tex,False)
    return tex
def data(tex):
    return node('TextureObject',-1160,0,texture=tex,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
def program(key):
    return (source/'Tools'/'Art'/(key+'.ush')).read_text()
sky=island_map('Sundown')
sea=island_map('Swell')
tile=island_map('Meadow')
palette=island_map('Palette')

def sun_inputs():
    sun=vector('SunPath',(1.,.72,0.,0.))
    return dict(Orbit=scalar('Orbit',9.51),SunPath=calc('return float4(Rgb,A);',{'Rgb':sun,'A':(sun,'A')},4))

material('M_Sunset',shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,is_sky=True)
prop(calc(program('Sunset'),dict(sun_inputs(),Aerosol=vector('Aerosol',(0.,0.,0.,0.)),Cloud=data(sky),Eye=node('CameraVectorWS'),Sec=node('Time'),
         ZoomSky=scalar('ZoomSky',0.),Turn=scalar('Turn',0.),Blur=scalar('Blur',.0),Gain=scalar('Gain',1.03))),'EMISSIVE_COLOR')
save()

material('M_Lagoon',shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True)
prop(calc(program('Lagoon'),dict(sun_inputs(),Cloud=data(sky),Waves=data(sea),Eye=node('CameraVectorWS'),Sec=node('Time'),
    Camera=node('CameraPositionWS'),Pos=node('WorldPosition'),Shore=node('TextureCoordinate',coordinate_index=0),
    ZoomSky=scalar('ZoomSky',0.),Turn=scalar('Turn',0.),Gain=scalar('Gain',1.0))),'EMISSIVE_COLOR')
save()

# Reconstruct the biome shares from Lantern.pni. The painting contains
# only the mixed colour. Disable during a comparison with the old ground.
PATCHES=True
BIOMES=('Lantern','Beacon','Koi','Market','Sunwash','Windward','Saltglass','Moon')
# The biomes round the rim that share a channel of T_Climate lie on opposite shores.
TWINS=((1,4),(2,5),(3,6))
def climate():
    import struct,zlib
    raw=(source/'Content'/'Archipelago'/'Lantern.pni').read_bytes()
    key,n,stride,count=struct.unpack_from('<4sIII',raw)
    assert key==b'PNI2' and stride==18 and len(raw)==16+28*count+n*n*stride,'Unexpected Lantern.pni layout'
    land=raw[16+28*count:]
    side=n-1
    # The first lots are the hubs of the biomes, in their order, as NightIsland.cpp reads them.
    # Each must stand where its own biome is the strongest.
    hubs=[struct.unpack_from('<2f',raw,16+28*k) for k in range(8)]
    for k,(x,y) in enumerate(hubs):
        o=(round(y*side/384000.+side/2)*n+round(x*side/384000.+side/2))*stride
        assert max(range(8),key=lambda c:land[o+6+c])==k,'Hubs moved'
    # One texel to a corner of the terrain. The last row and column lie far out to sea and are
    # left off, which keeps the side a power of two for mips. Moon is stored as what is left of
    # white, so no texel is ever clear and no importer is tempted to repaint the colour under it.
    rows=[]
    for j in range(side):
        row=land[j*n*stride:(j*n+side)*stride]
        line=bytearray(4*side)
        for k,pair in enumerate(TWINS):
            line[k::4]=bytes(min(255,a+b) for a,b in zip(row[6+pair[0]::stride],row[6+pair[1]::stride]))
        line[3::4]=bytes(255-a for a in row[13::stride])
        rows.append(b'\0'+line)
    def chunk(tag,body):
        return struct.pack('>I',len(body))+tag+body+struct.pack('>I',zlib.crc32(tag+body))
    png=(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',side,side,8,6,0,0,0))
         +chunk(b'IDAT',zlib.compress(b''.join(rows),6))+chunk(b'IEND',b''))
    file=source/'Art'/'Islands'/'Climate.png'
    if not file.exists() or file.read_bytes()!=png:file.write_bytes(png)
    # The usual pigment of each biome, in the linear light of T_Palette: every third corner
    # that is all one biome and stands clear of the strand.
    linear=[((v/255+.055)/1.055)**2.4 for v in range(256)]
    tally=[[0.,0.,0.,0] for _ in BIOMES]
    for j in range(0,n,3):
        for o in range(j*n*stride,(j+1)*n*stride,3*stride):
            weight=land[o+6:o+14]
            if max(weight)<250 or not 500<=land[o]+256*land[o+1]<32768:continue
            sums=tally[weight.index(max(weight))]
            for c in range(3):sums[c]+=linear[land[o+14+c]]
            sums[3]+=1
    assert all(sums[3] for sums in tally),'A biome has no ground of its own'
    dyes=[tuple(c/sums[3] for c in sums[:3]) for sums in tally]
    # The line halfway between two twins: its normal, then its distance from the origin in cm.
    forks=[]
    for a,b in TWINS:
        (ax,ay),(bx,by)=hubs[a],hubs[b]
        dx,dy=bx-ax,by-ay
        apart=(dx*dx+dy*dy)**.5
        forks.append((dx/apart,dy/apart,((ax+bx)*dx+(ay+by)*dy)/(2*apart)))
    return island_map('Climate'),dyes,forks
chart,dyes,forks=climate() if PATCHES else (palette,[(1.,1.,1.)]*8,[(1.,0.,0.)]*3)

material('M_Lawn',two_sided=False)
col=node('VertexColor')
lawn=dict(Pattern=data(tile),Palette=data(palette),Pos=node('WorldPosition'),Tint=col,Trail=(col,'A'),
          Climate=data(chart),Up=node('VertexNormalWS'),Patches=const(1. if PATCHES else 0.))
lawn.update({name:vector(name,(*dye,1.)) for name,dye in zip(BIOMES,dyes)})
lawn.update({name:vector(name,(*fork,1.)) for name,fork in zip((BIOMES[a]+BIOMES[b] for a,b in TWINS),forks)})
v=calc(program('Lawn'),lawn)
prop(v,'BASE_COLOR')
prop(times(v,scalar('Scatter',.059)),'EMISSIVE_COLOR')
prop(const(.89),'ROUGHNESS')
prop(const(.19),'SPECULAR')
save()

material('M_Wind',two_sided=True,used_with_instanced_static_meshes=True)
col=node('VertexColor')
leaf=calc("""
float3 meadow=Texture2DSampleLevel(Site,SiteSampler,Pos.xy/384000.+.5,.6).rgb;
float far=smoothstep(1380.,5080.,length(Camera.xyz-Pos.xyz));
float tip=saturate(Blade.y*.78);
float weight=.24+.53*far+.12*(1.-tip);
float richness=dot(Color,float3(.26,.62,.12));
float luma=dot(meadow,float3(.26,.62,.12));
float3 target=meadow*clamp(richness/max(luma,.08),.67,1.49);
float3 root=Color*(.76+.24*tip);
float3 hue=lerp(root,target,weight);
return lerp(hue,meadow,.52*far);
""",dict(Site=data(palette),Pos=node('WorldPosition'),Camera=node('CameraPositionWS'),Color=col,Blade=node('TextureCoordinate')))
prop(leaf,'BASE_COLOR')
prop(const(.81),'ROUGHNESS')
prop(const(.155),'SPECULAR')
prop(calc('return float3(0.,0.,Side);',{'Side':node('TwoSidedSign')}),'NORMAL')
prop(calc('return Color*(.086+Glow*.62);',dict(Color=leaf,Glow=(col,'A'))),'EMISSIVE_COLOR')
prop(calc("""
float s=sin(Sec*1.44+Pos.x*.0082+Pos.y*.0038);
float w=s+.63*sin(2.61*Sec+Pos.y*.016+.54*s+Pos.x*.019);
float ripple=sin(2.57*Sec+Pos.x*.022-.43*w);
float edge=1.+sin(Pos.x*.0021+Pos.y*.0027)*.073+.044*cos(Pos.y*.0046);
float hide=smoothstep(2190.,5790.,distance(Camera.xyz,Pos.xyz)/edge);
hide=hide*hide;
float2 axis=Foot.xy-Trail.xy;
float along=saturate(dot(Pos.xy-Trail.xy,axis)/max(dot(axis,axis),1.));
float3 offset=Pos-lerp(Trail,Foot,along);
float part=(1.-smoothstep(Radius*.27,Radius,length(offset.xy)))*(1.-smoothstep(60.,128.,abs(offset.z)));
part*=.24+.76*smoothstep(0.,.6,along);
float3 bow=float3(offset.xy/max(length(offset.xy),12.)*18.,-16.)*part;
float3 breeze=float3(4.1*w,1.75*ripple+w,-.81*w*w)*(.83+.62*Gust);
return (bow+breeze)*(1.-hide)*Blade.y+float3(0.,0.,-Blade.x*hide);
""",dict(Pos=node('WorldPosition'),Camera=node('CameraPositionWS'),Sec=node('Time'),
         Foot=vector('Foot',(0.,0.,-99999.,0.)),Trail=vector('Trail',(0.,0.,-99999.,0.)),
         Radius=scalar('Radius',66.),Gust=scalar('Gust',.3),
         Blade=node('TextureCoordinate',coordinate_index=0))),'WORLD_POSITION_OFFSET')
save()

material('M_Mist',shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True)
c=node('VertexColor')
prop(calc("""
float d=distance(Vantage,Pos);
float3 p=Color;
float haze=smoothstep(17600.,73100.,d);
float warmth=pow(saturate(dot(-Sight.xy,float2(.777146,-.62932))*.5+.5),3.8);
float3 sky=lerp(float3(.313,.237,.46),float3(1.,.46,.26),warmth);
float strength=.17+.60*haze+.18*smoothstep(0.,6500.,-Sight.z*d+1400.);
return lerp(p,sky,strength);
""",dict(Color=c,Vantage=node('CameraPositionWS'),Pos=node('WorldPosition'),Sight=node('CameraVectorWS'))),'EMISSIVE_COLOR')
save()

material('M_Breeze',two_sided=True)
c=node('VertexColor')
prop(c,'BASE_COLOR')
prop(calc('return Color*(.063+Glow*4.);',dict(Color=c,Glow=(c,'A'))),'EMISSIVE_COLOR')
prop(const(.71),'ROUGHNESS')
prop(const(.22),'SPECULAR')
prop(calc("""
float a=Pos.x*.0062+Pos.y*.003;
float w=sin(1.57*Sec+a)+.55*cos(2.11*Sec+2.13*a);
float ripple=sin(Sec*2.3-Pos.y*.018+Pos.z*.0031);
return float3(6.*w+7.*ripple,4.*w+4.*ripple,-5.*ripple+10.*w)*Width.x;
""",dict(Pos=node('WorldPosition'),Sec=node('Time'),Width=node('TextureCoordinate'))),'WORLD_POSITION_OFFSET')
save()

material('M_Lacquer',two_sided=True,used_with_instanced_static_meshes=True)
dye=node('VertexColor')
finish=node('TextureCoordinate')
shade=calc("""
float3 n=abs(Normal);
float2 coord=Pos.xy;
if(n.z<.68)
{
    coord.x=(n.x>n.y)?Pos.y:Pos.x;
    coord.y=Pos.z;
}
float4 small=Texture2DSample(Paint,PaintSampler,coord/631.);
float4 ways=Texture2DSample(Paint,PaintSampler,coord*float2(.00075,.008)+.53*small.r*.026);
float brush=.28*(small.r-.5)+.09*(small.a-.5)+.21*(ways.r-.5);
float raised=.08*(small.b-.48)+.083*(ways.a-.5);
float sheen=.05*smoothstep(.17,.72,small.g);
return Color*(1.+(brush+raised+sheen)*smoothstep(.25,.86,Finish.x));
""",dict(Color=dye,Normal=node('PixelNormalWS'),Paint=data(tile),Pos=node('WorldPosition'),Finish=finish))
prop(shade,'BASE_COLOR')
prop(calc('return saturate(Coat.x);',dict(Coat=finish),1),'ROUGHNESS')
prop(calc('return saturate(Coat.y);',dict(Coat=finish),1),'METALLIC')
prop(calc('return C*(.069+Glow*4.);',{'C':shade,'Glow':(dye,'A')}),'EMISSIVE_COLOR')
save()

material('M_Tide',two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT,
         blend_mode=u.BlendMode.BLEND_TRANSLUCENT)
surf=calc(program('Tide'),dict(Pos=node('WorldPosition'),Camera=node('CameraPositionWS'),
    Sight=node('CameraVectorWS'),Normal=node('PixelNormalWS'),
    Chart=node('TextureCoordinate'),Sec=node('Time'),Circumference=scalar('Perimeter',71500.)),4)
prop(calc('return Surf.rgb;',{'Surf':surf}),'EMISSIVE_COLOR')
prop(calc('return Surf.a;',{'Surf':surf},1),'OPACITY')
save()

# False-color inspection in Motion Lab. UV1 carries exactly the head weight
# interpolated in the authoritative triangle query and the area estimator.
material('M_Zones',used_with_skeletal_mesh=True,two_sided=True,
         shading_model=u.MaterialShadingModel.MSM_UNLIT)
prop(calc("""
float3 n=normalize(Normal);
float3 tint=(Weights.x>.5)?float3(.68,1.,.037):float3(.092,.785,.942);
float key=abs(dot(n,normalize(float3(.45,.46,.83))));
float edge=1.-saturate(abs(dot(n,Eye)));
float depth=.26+.48*key+.13*abs(n.z)+.15*abs(dot(n,Eye));
float accent=pow(edge,2.2);
return tint*depth+accent*(.49*tint+.125);
""",dict(Weights=node('TextureCoordinate',coordinate_index=1),Normal=node('PixelNormalWS'),
         Eye=node('CameraVectorWS'))),'EMISSIVE_COLOR')
save()
