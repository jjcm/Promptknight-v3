'use strict';
// A local player for the measurements, independent of the gameplay code.
// Both panels share the bind positions and weights and differ only in the
// captured 3x4 matrices. Each new selection replaces the previous buffers.
const $=id=>document.getElementById(id),clamp=(n,a,b)=>Math.max(a,Math.min(b,n)),rad=Math.PI/180;
const earlier='#c7b5ff',current='#d8ff4b',gold='#ffec82',fog='#bbcae7';
let data,key,waiting='',move=0,frame=0,index=0,yaw=72,elevation=17,scale=1,pan=[0,0],play=false;
let stage=null,dirty=false,series=[],plotBounds=[0,1],pointer=null,loader=null,loading=false;
const pct=n=>n.toFixed(2)+'%',button=id=>$(id).getAttribute('aria-pressed')==='true';
const setButton=(id,value)=>$(id).setAttribute('aria-pressed',String(value));
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit=a=>{const q=Math.hypot(...a)||1;return a.map(x=>x/q)};
function read(encoded,type=Float32Array){
    const s=atob(encoded),bytes=new Uint8Array(s.length);
    for(let i=0;i<bytes.length;i++)bytes[i]=s.charCodeAt(i);
    return new type(bytes.buffer);
}
function prepare(raw){
    for(const k of ['p','rest'])raw[k]=read(raw[k]);
    for(const k of ['joint','weight'])raw[k]=read(raw[k],Uint8Array);
    raw.tri=read(raw.tri,Uint32Array);
    for(const row of [raw.old,raw.new]){
        if(!row)continue;
        for(const k of ['mats','rates','bands'])row[k]=read(row[k]);
        if(row.mats.length!==raw.n*raw.bones.length*12||row.bands.length!==raw.labels.length*raw.n*5)
            throw Error('Unexpected shape for this recording');
    }
    raw.tracks=[raw.old,raw.new||raw.old];
    for(const ring of raw.labels){
        ring.edge=read(ring.edge,Uint32Array);
        for(const k of ['mix','uv','arc'])ring[k]=read(ring[k]);
    }
    return raw;
}

function transform(x,y,z,m,j){
    return [x*m[j]+y*m[j+1]+z*m[j+2]+m[j+3],x*m[j+4]+y*m[j+5]+z*m[j+6]+m[j+7],x*m[j+8]+y*m[j+9]+z*m[j+10]+m[j+11]];
}
function point(i,m){
    const {p,joint,weight}=data;
    const k=i*3,x=p[k],y=p[k+1],z=p[k+2];
    let a=0,b=0,c=0;
    for(let t=i*4;t<i*4+4;t++){
        const w=weight[t]/255;
        if(!w)continue;
        const j=joint[t]*12;
        a+=w*(x*m[j]+y*m[j+1]+z*m[j+2]+m[j+3]);
        b+=w*(x*m[j+4]+y*m[j+5]+z*m[j+6]+m[j+7]);
        c+=w*(x*m[j+8]+y*m[j+9]+z*m[j+10]+m[j+11]);
    }
    return [a,b,c];
}
function joint(j,m){
    const i=3*j,p=data.rest;
    return transform(p[i],p[i+1],p[i+2],m,12*j);
}
function pose(row,f){
    const n=data.bones.length*12;
    return row.mats.subarray(f*n,(f+1)*n);
}
function arcTurn(row,f,j){
    if(f===data.cuts[move].start)return null;
    const a=pose(row,f),b=pose(row,f-1);
    let sum=0;
    for(let i=j*12;i<j*12+12;i++)if(i%4!==3)sum+=a[i]*b[i];
    return Math.acos(clamp((sum-1)/2,-1,1))/rad;
}
function section(m,r){
    if(!r)return [];
    return Array.from(r.mix,(t,i)=>{
        const a=point(r.edge[2*i],m),b=point(r.edge[2*i+1],m);
        return a.map((x,k)=>x+(b[k]-x)*t);
    });
}

// Compute each triangle's singular stretches in the fragment shader.
// Differentiate interpolated rest and displayed coordinates in the same
// screen basis. The generalized eigenvalues give the two squared lengths.
const vertex=['#version 300 es',
'precision highp float;',
'in vec3 bind;',
'in vec4 joints,weights;',
'uniform highp sampler2D matrices;',
'uniform mat3 view;',
'uniform vec3 center;',
'uniform vec2 scaling,offset;',
'out vec3 rest,world;',
'void main(){',
'  vec4 src=vec4(bind,1.0);',
'  vec3 q=vec3(0);',
'  for(int t=0;t<4;t++){',
'    if(weights[t]==0.0)continue;',
'    int j=int(joints[t]);',
'    vec4 a=texelFetch(matrices,ivec2(0,j),0);',
'    vec4 b=texelFetch(matrices,ivec2(1,j),0);',
'    vec4 c=texelFetch(matrices,ivec2(2,j),0);',
'    q+=weights[t]*vec3(dot(a,src),dot(b,src),dot(c,src));',
'  }',
'  rest=bind;',
'  world=view*(q-center);',
'  gl_Position=vec4(world.xy*scaling+offset,-world.z/900.0,1.0);',
'}'].join('\n');
const fragment=['#version 300 es',
'precision highp float;',
'uniform bool heat;',
'in vec3 rest,world;',
'out vec4 color;',
'void main(){',
'  vec3 a=dFdx(rest), b=dFdy(rest), c=dFdx(world), d=dFdy(world);',
'  vec3 normal=cross(c,d);',
'  vec3 n=normalize(normal);',
'  if(n.z<0.0)n=-n;',
'  vec3 albedo=vec3(.70,.787,.91);',
'  float shine=0.0;',
'  if(heat){',
'    vec3 surface=cross(a,b);',
'    float det=max(1e-19,dot(surface,surface));',
'    float trace=(dot(a,a)*dot(d,d)+dot(b,b)*dot(c,c)-2.0*dot(a,b)*dot(c,d))/det;',
'    float product=dot(normal,normal)/det;',
'    float large=.5*(trace+sqrt(max(0.0,trace*trace-4.0*product)));',
'    float small=product/max(1e-10,large);',
'    bool narrow=small<.25, pulled=large>4.0;',
'    if(narrow||pulled){',
'      albedo=narrow?(pulled?vec3(.75,.54,.99):vec3(.26,.87,.94)):vec3(1.0,.58,.25);',
'      shine=.69;',
'    }',
'  }',
'  float key=dot(n,normalize(vec3(-.65,.82,.61)));',
'  float soft=.43+.50*max(0.0,key)+.11*n.y;',
'  vec3 rim=vec3(.25,.45,.57)*pow(1.0-max(0.0,n.z),3.1);',
'  vec3 lit=albedo*mix(soft,1.0,shine)+rim*(1.0-shine);',
'  color=vec4(lit,1);',
'}'].join('\n');
function renderer(canvas){
    const g=canvas.getContext('webgl2',{alpha:true,antialias:true,depth:true,premultipliedAlpha:true});
    if(!g)return null;
    const program=g.createProgram();
    for(const [type,text]of [[g.VERTEX_SHADER,vertex],[g.FRAGMENT_SHADER,fragment]]){
        const shader=g.createShader(type);
        g.shaderSource(shader,text);g.compileShader(shader);
        if(!g.getShaderParameter(shader,g.COMPILE_STATUS))throw Error(g.getShaderInfoLog(shader));
        g.attachShader(program,shader);
        g.deleteShader(shader);
    }
    g.linkProgram(program);
    if(!g.getProgramParameter(program,g.LINK_STATUS))throw Error(g.getProgramInfoLog(program));
    g.useProgram(program);g.enable(g.DEPTH_TEST);
    g.depthFunc(g.LEQUAL);g.clearColor(0,0,0,0);
    const pos=g.createBuffer(),links=g.createBuffer(),values=g.createBuffer(),tris=g.createBuffer();
    const texture=g.createTexture();
    g.bindTexture(g.TEXTURE_2D,texture);
    for(const k of [g.TEXTURE_MIN_FILTER,g.TEXTURE_MAG_FILTER])g.texParameteri(g.TEXTURE_2D,k,g.NEAREST);
    for(const k of [g.TEXTURE_WRAP_S,g.TEXTURE_WRAP_T])g.texParameteri(g.TEXTURE_2D,k,g.CLAMP_TO_EDGE);
    const at=k=>g.getUniformLocation(program,k);
    const view=at('view'),center=at('center'),scaling=at('scaling'),offset=at('offset'),heat=at('heat');
    const fill=(id,src,name,size,type,norm)=>{
        g.bindBuffer(g.ARRAY_BUFFER,id);
        g.bufferData(g.ARRAY_BUFFER,src,g.STATIC_DRAW);
        const loc=g.getAttribLocation(program,name);
        g.enableVertexAttribArray(loc);g.vertexAttribPointer(loc,size,type,norm,0,0);
    };
    return {
        upload(){
            fill(pos,data.p,'bind',3,g.FLOAT,false);
            fill(links,data.joint,'joints',4,g.UNSIGNED_BYTE,false);
            fill(values,data.weight,'weights',4,g.UNSIGNED_BYTE,true);
            g.bindBuffer(g.ELEMENT_ARRAY_BUFFER,tris);g.bufferData(g.ELEMENT_ARRAY_BUFFER,data.tri,g.STATIC_DRAW);
            g.texImage2D(g.TEXTURE_2D,0,g.RGBA32F,3,data.bones.length,0,g.RGBA,g.FLOAT,null);
        },
        start(basis){
            g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT);
            g.uniformMatrix3fv(view,false,[0,1,2].flatMap(i=>basis.map(t=>t[i])));
            g.uniform1i(heat,button('heat')?1:0);
        },
        draw(side,m,p,k,w,h){
            const span=canvas.width/2;
            g.viewport(side*span,0,span,canvas.height);
            g.uniform3fv(center,p);
            g.uniform2f(scaling,2*k/w,2*k/h);
            g.uniform2f(offset,2*pan[0]/w,-2*pan[1]/h);
            g.texSubImage2D(g.TEXTURE_2D,0,0,0,3,data.bones.length,g.RGBA,g.FLOAT,m);
            g.drawElements(g.TRIANGLES,data.tri.length,g.UNSIGNED_INT,0);
        }
    };
}

function canvasSize(canvas){
    const w=canvas.clientWidth,h=canvas.clientHeight,d=Math.min(2,window.devicePixelRatio||1);
    const width=2*Math.round(w*d/2),height=Math.round(h*d);
    if(canvas.width!==width)canvas.width=width;
    if(canvas.height!==height)canvas.height=height;
    return {w,h,d};
}
function drawing(id){
    const canvas=$(id),s=canvasSize(canvas),ctx=canvas.getContext('2d');
    ctx.setTransform(s.d,0,0,s.d,0,0);
    ctx.clearRect(0,0,s.w+1,s.h+1);
    ctx.lineJoin='round';ctx.lineCap='round';
    return {...s,ctx};
}
function stroke(ctx,points,color,width=1,closed=false){
    ctx.beginPath();
    points.forEach((p,i)=>i?ctx.lineTo(p[0],p[1]):ctx.moveTo(p[0],p[1]));
    if(closed)ctx.closePath();
    ctx.strokeStyle=color;ctx.lineWidth=width;ctx.stroke();
}
function circle(ctx,x,y,size,color){
    ctx.beginPath();ctx.arc(x,y,size,0,2*Math.PI);
    ctx.fillStyle=color;ctx.fill();
}
function fitted(m,basis,ring){
    const focus=button('focusMode')&&ring.length;
    const low=[Infinity,Infinity,Infinity],high=[-Infinity,-Infinity,-Infinity];
    function add(p){
        for(let k=0;k<3;k++){
            const q=dot(p,basis[k]);
            low[k]=Math.min(low[k],q);high[k]=Math.max(high[k],q);
        }
    }
    if(focus)ring.forEach(add);
    else{
        const count=data.p.length/3,skip=Math.max(1,Math.floor(count/5800));
        for(let i=0;i<count;i+=skip)add(point(i,m));
    }
    const center=[0,1,2].map(k=>(high[k]+low[k])*.5);
    const at=[0,1,2].map(k=>dot(center,basis.map(b=>b[k])));
    const d=sub(high,low),extent=Math.max(10,...d)*2.4;
    return {at,width:focus?extent:d[0],height:focus?extent:d[1]};
}

function poses(){
    if(!data||loading)return;
    const f=data.cuts[move].start+frame,r=data.labels[index];
    canvasSize($('render'));
    const {ctx,w:width,h}=drawing('lines'),w=width/2;
    const a=yaw*rad,e=elevation*rad,C=Math.cos(a),S=Math.sin(a),ce=Math.cos(e),se=Math.sin(e);
    const basis=[[-S,C,0],[-C*se,-S*se,ce],[C*ce,S*ce,se]];
    const frames=data.tracks.map(row=>{
        const m=pose(row,f),ring=section(m,r);
        return {m,ring,box:fitted(m,basis,ring)};
    });
    const k=scale*Math.min(.9*w/Math.max(1,...frames.map(x=>x.box.width)),
        (h-(w<290?76:100))/Math.max(1,...frames.map(x=>x.box.height)));
    if(stage)stage.start(basis);
    frames.forEach(({m,ring,box},side)=>{
        const row=data.tracks[side],at=box.at;
        if(stage)stage.draw(side,m,at,k,w,h);
        const project=p=>{
            const q=sub(p,at);
            return [(side+.5)*w+dot(basis[0],q)*k+pan[0],h/2-dot(basis[1],q)*k+pan[1]];
        };
        ctx.save();
        ctx.beginPath();ctx.rect(side*w,0,w,h);ctx.clip();
        if(!stage){
            ctx.fillStyle='#bfcbde80';
            const step=Math.max(1,Math.floor(data.p.length/50000));
            for(let i=0;i<data.p.length/3;i+=step){
                const pt=project(point(i,m));ctx.fillRect(pt[0],pt[1],1.6,1.6);
            }
        }
        if(button('bones')){
            const pos=data.bones.map((b,j)=>project(joint(j,m)));
            for(let j=1;j<pos.length;j++){
                const p=data.parent[j];
                if(p<0)continue;
                const active=r&&r.j===j;
                stroke(ctx,[pos[j],pos[p]],'#09152bc9',active?6:3.5);
                stroke(ctx,[pos[j],pos[p]],active?gold:'#e0f8ff',active?3:1.35);
            }
            for(let j=0;j<pos.length;j++){
                circle(ctx,...pos[j],2.3,'#112540');
                circle(ctx,...pos[j],1.35,'#d7feff');
            }
        }
        if(ring.length){
            const points=ring.map(project);
            stroke(ctx,points,'#17213cc9',4.5,true);stroke(ctx,points,gold,2.2,true);
            if(button('focusMode'))points.forEach(p=>circle(ctx,...p,1.6,'#fff7c2'));
        }
        ctx.restore();
        $('c'+side).textContent=pct(row.rates[3*f])+' compressed';
        $('t'+side).textContent=pct(row.rates[3*f+1])+' stretched';
        $('s'+side).textContent=pct(row.rates[3*f+2]);
    });
    rings(frames,f,r);
}

// Flatten the material trace for reading, then align around the measured
// area normal using correlation with the original edge positions. This
// preserves shear, folds and scale rather than fitting an ellipse.
function profile(r,ring){
    const mid=ring.reduce((p,q,i)=>{
        const weight=(r.arc[i]+r.arc[(i+ring.length-1)%ring.length])/2;
        return [p[0]+q[0]*weight,p[1]+q[1]*weight,p[2]+q[2]*weight,p[3]+weight];
    },[0,0,0,0]);
    const pts=ring.map(p=>sub(p,mid.map(v=>v/mid[3])));
    const normal=unit(pts.reduce((p,q,i)=>{
        const v=cross(q,pts[(i+1)%pts.length]);
        return p.map((x,j)=>x+v[j]);
    },[0,0,0]));
    const u=unit(cross(normal,Math.abs(normal[1])>.85?[1,0,0]:[0,1,0])),v=cross(normal,u);
    const points=pts.map(q=>[dot(q,u),dot(q,v)]);
    let x=0,y=0,orientation=0;
    points.forEach(([a,b],i)=>{
        const j=(i+1)%pts.length;
        orientation+=r.uv[2*i]*r.uv[2*j+1]-r.uv[2*i+1]*r.uv[2*j];
    });
    const sign=orientation<0?-1:1;
    points.forEach(([a,b],i)=>{
        x+=r.uv[2*i]*a+r.uv[2*i+1]*b*sign;
        y+=r.uv[2*i+1]*a-r.uv[2*i]*b*sign;
    });
    const [c,s]=unit([x,y]);
    return points.map(([a,b])=>[a*c-b*s*sign,a*s+b*c*sign]);
}
function rings(frames,f,r){
    if(!r)return;
    const {ctx,w,h}=drawing('loop');
    const bind=Array.from(r.mix,(_,i)=>[r.uv[i*2],r.uv[i*2+1]]);
    const points=frames.map(x=>profile(r,x.ring));
    const extent=Math.max(1,...[bind,...points].flatMap(poly=>poly.map(([x,y])=>Math.hypot(x,y))));
    const radius=Math.min((h-26)/2,w*.198),scale=radius/extent;
    ctx.font='bold 13px Reef, sans-serif';ctx.textAlign='center';
    let folded=false;
    points.forEach((curve,side)=>{
        const x=w*(side?.75:.25),y=(h-21)*.5;
        const map=p=>[x+p[0]*scale,y-p[1]*scale];
        const ink=side?current:earlier;
        stroke(ctx,[[x-radius-5,y],[x+radius+5,y]],'#425880');
        stroke(ctx,[[x,y-radius],[x,y+radius]],'#425880');
        ctx.setLineDash([3,3]);stroke(ctx,bind.map(map),'#d3e3ffa1',1.5,true);ctx.setLineDash([]);
        stroke(ctx,curve.map(map),ink,2,true);
        ctx.fillStyle=ink+'26';ctx.fill();
        const slot=5*(index*data.n+f),band=data.tracks[side].bands;
        const fold=band[slot+4]>.5;
        folded=folded||fold;
        ctx.fillStyle=ink;
        ctx.fillText((100*band[slot]).toFixed(1)+'%'+(fold?' · Fold':'') ,x,h-4);
    });
    $('ringCaption').textContent=folded?'A fold can reduce the measured area. Inspect the gold outline in 3D.':
        'Area relative to rest. Dashed line shows the original '+r.area_cm2.toFixed(1)+' cm².';
}

function schedule(){
    if(dirty)return;
    dirty=true;
    requestAnimationFrame(()=>{dirty=false;poses();plot()});
}
function caption(){
    const row=series.map(a=>a[frame]),mode=$('mode').value;
    const units=mode==='turn'?'°':'%';
    const value=v=>v===null?'—':v.toFixed(mode==='stress'?2:1)+units;
    const wording=mode==='stress'?'Surface outside range':mode==='turn'?'Joint turn since last frame':'Area relative to rest';
    $('traceCaption').textContent=wording+' · '+value(row[0])+' → '+value(row[1]);
}
function computeSeries(){
    const r=data.labels[index],cut=data.cuts[move],mode=$('mode').value;
    series=data.tracks.map(row=>Array.from({length:cut.frames},(_,i)=>{
        const f=cut.start+i;
        if(mode==='turn'&&r)return arcTurn(row,f,data.parent[r.j]);
        if(mode==='area'&&r)return row.bands[5*(index*data.n+f)]*100;
        return row.rates[3*f+2];
    }));
    $('peak').textContent=mode==='area'?'Minimum':'Peak';
}
function plot(){
    if(!series.length||loading)return;
    const {ctx,w,h}=drawing('plot');
    const unit=$('mode').value==='turn'?'°':'%';
    const main=Math.max(1,...series.flat().filter(x=>x!==null));
    const interval=main<10?2:main<30?5:main<85?10:20;
    const top=Math.ceil(main/interval)*interval;
    const x0=36,x1=w-9,y0=13,y1=h-21,n=series[0].length;
    const x=i=>x0+i*(x1-x0)/(n-1),y=v=>y1-(y1-y0)*v/top;
    plotBounds=[x0,x1];
    ctx.font='12px Reef, sans-serif';ctx.textAlign='right';ctx.fillStyle=fog;
    for(let i of [0,.5,1]){
        stroke(ctx,[[x0,y(i*top)],[x1,y(i*top)]],'#425373');
        ctx.fillText((i*top)+unit,x0-6,y(i*top)+4);
    }
    ctx.textAlign='left';ctx.fillText('1',x0,h-2);ctx.textAlign='right';ctx.fillText(n+' frames',x1,h-2);
    const line=(row,color,wide)=>{
        const curve=row.map((v,i)=>v===null?null:[x(i),y(v)]).filter(Boolean);
        stroke(ctx,curve,color,wide);
    };
    line(series[0],earlier,2.4);
    line(series[1],current,2);
    stroke(ctx,[[x(frame),5],[x(frame),y1+4]],'#f6fbffb8',1.25);
    for(let i=0;i<2;i++){
        const v=series[i][frame];if(v===null)continue;
        circle(ctx,x(frame),y(v),5,'#101a33');
        circle(ctx,x(frame),y(v),3.5,i?current:earlier);
    }
    caption();
}

function seek(i,persist=true){
    if(!data||loading)return;
    const n=data.cuts[move].frames;
    frame=clamp(i,0,n-1);
    $('at').textContent=(frame+1)+' / '+n;
    $('frame').value=frame;
    if(persist)store();
    schedule();
}
function store(){
    if(!data||loading)return;
    const hash=[key,move,frame,index,$('mode').value].join('/');
    if(location.hash!=='#'+hash)history.replaceState(null,'','#'+hash);
}
let last=0;
function animate(ms){
    if(!play)return;
    const elapsed=1000/(30*Number($('rate').value));
    if(!last)last=ms;
    if(ms-last>=elapsed){
        const steps=Math.max(1,Math.floor((ms-last)/elapsed));
        last+=steps*elapsed;
        seek((frame+steps)%data.cuts[move].frames,false);
    }
    requestAnimationFrame(animate);
}
function playing(next){
    if(next===play)return;
    play=next;
    $('playIcon').setAttribute('d',next?'M5 3h5v18H5zm9 0h5v18h-5z':'M5 2l16 10L5 22z');
    if(next){last=0;requestAnimationFrame(animate)}
    else store();
}
function resetView(){
    $('view').value='free';
    yaw=70;elevation=17;scale=1;pan=[0,0];
    setButton('focusMode',false);
    schedule();
}
function bestRing(){
    // Use the most compressed earlier ring in this action as a starting
    // location. Newer and earlier values are always sampled at the same cut.
    let low=Infinity,best=0;
    const cut=data.cuts[move];
    data.labels.forEach((r,i)=>{
        for(let t=0;t<cut.frames;t++){
            const ratio=data.old.bands[5*(i*data.n+cut.start+t)];
            if(ratio<low){low=ratio;best=i}
        }
    });
    return best;
}
function worst(row,minimize){
    let value=minimize?Infinity:-Infinity,at=0;
    row.forEach((v,i)=>{
        if(v!==null&&(minimize?v<value:v>value)){value=v;at=i}
    });
    return at;
}
function clip(id,j=null,cut=null,mode=null){
    playing(false);
    move=clamp(Math.trunc(Number(id)||0),0,actions.length-1);
    $('actions').value=move;
    const has=data.labels.length>0;
    $('frame').max=data.cuts[move].frames-1;
    $('mode').value=has&&['area','turn','stress'].includes(mode)?mode:'stress';
    index=has&&Number.isInteger(cut)&&data.labels[cut]?cut:bestRing();
    $('ring').value=index;
    computeSeries();
    const i=j!==null&&Number.isInteger(j)?j:worst(series[0],$('mode').value==='area');
    seek(i);
}
function label(name){
    let match=/^t(\d+)_(\d+)$/.exec(name);
    if(match)return 'Arm '+(Number(match[1])+1)+' · Link '+match[2];
    match=/^([A-Za-z]+)([LR])$/.exec(name);
    if(match){
        const nice={carpal:'Carpus',front:'Forepaw',back:'Hind paw',palm:'Palm',clawElbow:'Pincer'};
        const n=nice[match[1]]||match[1][0].toUpperCase()+match[1].slice(1);
        return n+' · '+(match[2]==='R'?'Right':'Left');
    }
    return name;
}
function refresh(){
    const record=actors[key],has=data.labels.length>0;
    $('actors').value=key;
    $('model').textContent=record.source+' · '+record.shape+' · '+record.bones+' joints';
    $('portrait').src='../Content/Ink/'+key+'.png';
    $('person').textContent=record.name+' / '+record.role;
    $('same').hidden=!record.same;
    $('trip').href='Travel.html#'+key+'/'+(key==='sumi'?'dash':'sumi')+'/0';
    $('ring').replaceChildren(...data.labels.map((r,i)=>new Option(label(r.end)+' · '+(100*r.fraction)+'%',i)));
    for(const id of ['ring','loop','ringCaption','ringKey'])$(id).hidden=!has;
    $('noLoops').hidden=has;
    $('noLoops').textContent='No reliable closed section was found on the tracked joints for this skin. Use the surface view to check compression and stretch.';
    $('focusMode').disabled=!has;
    for(let i=1;i<=2;i++)$('mode').options[i].disabled=!has;
    resetView();
}
function fail(msg){
    playing(false);loading=true;
    $('load').hidden=false;
    $('load').textContent=msg;
}
let desired;
window.receiveSkin=raw=>{
    if(raw.key!==waiting)return;
    try{
        data=prepare(raw);
        key=raw.key;
        if(stage)stage.upload();
        refresh();
        loading=false;
        $('load').hidden=true;
        clip(...desired);
    }catch(e){fail('Could not read this pose. '+e.message);throw e}
};
function choose(actor,id,j=null,cut=null,mode=null){
    if(!actors[actor]||!Object.hasOwn(actors,actor))return;
    playing(false);
    desired=[id,j,cut,mode];
    waiting=actor;
    if(actor===key&&data){
        loading=false;
        $('load').hidden=true;refresh();clip(...desired);
        return;
    }
    loading=true;
    $('load').hidden=false;
    $('load').textContent='Loading '+actors[actor].name+'…';
    if(loader)loader.remove();
    loader=document.createElement('script');
    loader.src='Sections/'+actor+'.js';
    loader.onerror=()=>{if(waiting===actor)fail('Missing pose data. Open this page alongside its Sections folder.')};
    document.body.append(loader);
}
function route(){
    const [actor,id,i,j,mode]=location.hash.slice(1).split('/');
    const valid=Object.hasOwn(actors,actor);
    const fallback=actors.dash?'dash':Object.keys(actors)[0];
    const k=valid?actor:fallback;
    const trial=Number.isInteger(Number(id))?Number(id):k==='sumi'?9:0;
    choose(k,trial,i===undefined?null:Number(i),j===undefined?null:Number(j),mode||(trial>=6?'area':'stress'));
}
function changeCut(){
    if(!data||loading)return;
    index=Number($('ring').value)||0;
    computeSeries();
    store();schedule();
}
function nudge(step){
    if(!data||loading)return;
    playing(false);
    const n=data.cuts[move].frames;
    seek((n+frame+step)%n);
}
function toggle(id){
    if($(id).disabled)return;
    setButton(id,!button(id));
    if(id==='focusMode'){pan=[0,0];scale=1}
    schedule();
}
function zoom(amount){
    scale=clamp(scale*amount,.24,12);
    schedule();
}
function events(){
    for(const [k,r]of Object.entries(actors))$('actors').add(new Option(r.name+' · '+r.source,k));
    actions.forEach((label,j)=>$('actions').add(new Option(label,j)));
    $('actors').onchange=e=>choose(e.target.value,move,frame,null,$('mode').value);
    $('actions').onchange=e=>{if(!loading&&data)clip(Number(e.target.value),null,null,$('mode').value)};
    $('ring').onchange=()=>{if($('mode').value==='stress')$('mode').value='area';changeCut()};$('mode').onchange=changeCut;
    $('peak').onclick=()=>{
        if(loading||!data)return;
        playing(false);seek(worst(series[1],$('mode').value==='area'));
    };
    $('peak').title='Jump to the current build’s extreme frame';
    $('play').onclick=()=>{if(!loading&&data)playing(!play)};
    $('frame').oninput=e=>{playing(false);seek(Number(e.target.value))};
    $('prev').onclick=()=>nudge(-1);$('next').onclick=()=>nudge(1);
    $('rate').onchange=()=>{last=0};
    for(const name of ['heat','bones','focusMode'])$(name).onclick=()=>toggle(name);
    $('reset').onclick=resetView;
    $('view').onchange=e=>{
        [yaw,elevation]=({free:[70,17],top:[90,90],side:[90,0],front:[0,0],back:[180,0],low:[52,-42]})[e.target.value];
        pan=[0,0];schedule();
    };
    const cv=$('render');
    cv.onpointerdown=e=>{
        if(pointer!==null)return;
        pointer={id:e.pointerId,x:e.clientX,y:e.clientY,panning:e.shiftKey||e.button===1};
        cv.setPointerCapture(e.pointerId);
    };
    cv.onlostpointercapture=()=>{pointer=null};
    cv.onpointermove=e=>{
        if(!pointer||pointer.id!==e.pointerId)return;
        const dx=e.clientX-pointer.x,dy=e.clientY-pointer.y;
        if(pointer.panning){pan[0]+=dx;pan[1]+=dy}
        else{yaw-=.53*dx;elevation=clamp(elevation+.52*dy,-90,90);$('view').value='free'}
        pointer.x=e.clientX;pointer.y=e.clientY;
        schedule();
    };
    cv.addEventListener('wheel',e=>{e.preventDefault();zoom(Math.exp(-clamp(e.deltaY,-250,250)*.0018))},{passive:false});
    const graph=$('plot');
    function fromMouse(e){
        const x=e.clientX-graph.getBoundingClientRect().x;
        seek(Math.round((x-plotBounds[0])/(plotBounds[1]-plotBounds[0])*Number($('frame').max)));
    }
    graph.onpointerdown=e=>{playing(false);graph.setPointerCapture(e.pointerId);fromMouse(e)};
    graph.onpointermove=e=>{if(graph.hasPointerCapture(e.pointerId))fromMouse(e)};
    document.addEventListener('keydown',e=>{
        if(e.altKey||e.metaKey||e.ctrlKey||loading||!data||['INPUT','SELECT'].includes(e.target.tagName))return;
        if(e.key==='ArrowLeft'||e.key==='ArrowRight')nudge(e.key==='ArrowRight'?1:-1);
        else if(e.key===' '&&e.target.tagName!=='BUTTON')playing(!play);
        else if(e.key==='+'||e.key==='=')zoom(1.17);
        else if(e.key==='-')zoom(1/1.17);
        else if(e.key.toLowerCase()==='r')resetView();
        else return;
        e.preventDefault();
    });
    window.addEventListener('resize',schedule);
    new ResizeObserver(schedule).observe($('views'));
    document.addEventListener('visibilitychange',()=>{if(document.hidden)playing(false)});
    document.fonts.ready.then(schedule);
    window.addEventListener('hashchange',route);
    cv.addEventListener('webglcontextlost',e=>{e.preventDefault();stage=null;playing(false);schedule()});
    cv.addEventListener('webglcontextrestored',()=>{stage=renderer(cv);if(data&&stage)stage.upload();schedule()});
}
events();
try{stage=renderer($('render'))}catch(e){console.warn(e)}
if(!stage){
    $('heat').disabled=true;setButton('heat',false);setButton('bones',true);
    document.querySelector('.terms').textContent='Point view · Enable WebGL 2 to see triangle colors.';
}
route();
