// A small offline player for the two published skinned meshes.
// All transforms come from independently decoded, parent-relative GLB keys.
(() => {
  'use strict'
  const VERT = `#version 300 es
    precision highp float;
    layout(location=0) in vec3 position;
    layout(location=1) in vec3 normal;
    layout(location=2) in vec2 uv;
    layout(location=3) in vec4 joint;
    layout(location=4) in vec4 weights;
    layout(location=5) in float heat;
    uniform mat4 bones[32];
    uniform mat3 view;
    uniform vec3 center;
    uniform vec2 scale;
    out vec2 surface;
    out vec3 norm;
    out vec3 world;
    out float strain;
    void main() {
      mat4 skin=weights.x*bones[int(joint.x)]+weights.y*bones[int(joint.y)]
        +weights.z*bones[int(joint.z)]+weights.w*bones[int(joint.w)];
      world=(skin*vec4(position,1.)).xyz;
      vec3 p=view*(world-center);
      gl_Position=vec4(p.xy*scale,-p.z*.22,1.);
      surface=uv;
      norm=view*mat3(skin)*normal;
      strain=heat;
    }`
  const FRAG = `#version 300 es
    precision highp float;
    uniform sampler2D albedo;
    uniform int mode;
    uniform int grounded;
    in vec2 surface;
    in vec3 norm;
    in vec3 world;
    in float strain;
    out vec4 outputColor;
    void main() {
      vec3 n=normalize(norm);
      vec3 base=texture(albedo,surface).rgb;
      float key=max(dot(n,normalize(vec3(-.57,.76,.7))),0.);
      float rim=pow(max(0.,1.-abs(n.z)),2.);
      vec3 light=vec3(.76,.78,.87)+vec3(.41,.38,.28)*key;
      light+=vec3(.09,.09,.16)*max(n.x,0.);
      vec3 lit=base*light+vec3(.10,.13,.14)*key*key*.22;
      lit+=rim*(vec3(.1,.51,.62)*max(0.,n.x)+vec3(1.,.68,.22)*max(0.,-n.x))*.66;
      if(grounded==1)lit*=mix(.66,1.,smoothstep(.0,.19,world.y));
      if(mode==1)lit=mix(lit,vec3(.035,.125,.265),.55);
      if(mode==2){
        float q=smoothstep(.06,.36,strain);
        vec3 heat=mix(vec3(.09,.18,.35),vec3(.05,.83,.92),q);
        heat=mix(heat,vec3(1.,.87,.18),smoothstep(.36,.55,strain));
        heat=mix(heat,vec3(1.,.15,.21),smoothstep(.55,.81,strain));
        lit=heat*light;
      }
      outputColor=vec4(lit,1.);
    }`

  const clamp = (n,low,high) => Math.max(low,Math.min(high,n))
  const radians = v => v*Math.PI/180
  async function unpack(str, Type, dim=1) {
    const string=atob(str)
    const input=Uint8Array.from(string,c=>c.charCodeAt(0))
    const pipe=new Blob([input]).stream().pipeThrough(new DecompressionStream('gzip'))
    const bytes=new Type(await new Response(pipe).arrayBuffer())
    if(dim===1)return bytes
    const result=new Type(bytes.length), count=result.length/dim
    for(let k=0;k<dim;k++)for(let i=0;i<count;i++)result[i*dim+k]=bytes[k*count+i]
    return result
  }

  function button(b,active) { b.setAttribute('aria-pressed', String(active)) }
  function compile(gl) {
    const program=gl.createProgram()
    for (const [type,source] of [[gl.VERTEX_SHADER,VERT],[gl.FRAGMENT_SHADER,FRAG]]) {
      const shader=gl.createShader(type)
      gl.shaderSource(shader,source)
      gl.compileShader(shader)
      if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw new Error(gl.getShaderInfoLog(shader))
      gl.attachShader(program,shader)
      gl.deleteShader(shader)
    }
    gl.linkProgram(program)
    if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw new Error(gl.getProgramInfoLog(program))
    gl.useProgram(program)
    return (name)=>gl.getUniformLocation(program,name)
  }

  async function setup(scene,root) {
    const $=k=>root.querySelector(k)
    const all=k=>[...root.querySelectorAll(k)]
    const stage=$('.stage'), canvas=$('.figure'), overlay=$('.bones')
    const pen=overlay.getContext('2d')
    const manta=scene.name==='manta'
    const movie=manta?document.getElementById('pair'):null
    const image=new Image()
    image.src='data:image/webp;base64,'+scene.texture
    const [pos,norm,uv,tris,motion,variants]=await Promise.all([
      unpack(scene.positions,Uint16Array,3),unpack(scene.normal,Int8Array,3),
      unpack(scene.uv,Uint16Array,2),unpack(scene.triangles,Uint32Array),
      unpack(scene.motion,Float32Array),
      Promise.all(scene.variants.map(async variant=>({
        ...variant,joint:await unpack(variant.joint,Uint8Array,4),
        weight:await unpack(variant.weight,Float32Array,4),heat:await unpack(variant.heat,Uint8Array)
      }))),image.decode()
    ])
    // Acquire the context only after asynchronous texture and array work.
    // Chrome may revoke an idle context while the second actor is decoding.
    // A second large canvas can exhaust the multisample allocation,
    // especially while another app is using the GPU. Retry without MSAA
    // before switching this viewer to the offline movie.
    let gl=canvas.getContext('webgl2',{alpha:true,antialias:true,depth:true})
    if(!gl){
      await new Promise(resolve=>setTimeout(resolve,180))
      gl=canvas.getContext('webgl2',{alpha:true,antialias:false,depth:true})
    }
    if(!gl||gl.isContextLost())throw new Error('WebGL 2 is unavailable')
    const loc=compile(gl)
    const uniforms=Object.fromEntries(['view','scale','center','bones[0]','mode','grounded'].map(n=>[n,loc(n)]))
    const points=Float32Array.from(pos,(v,i)=>scene.origin[i%3]+v/65535*scene.sizes[i%3])
    gl.bindTexture(gl.TEXTURE_2D,gl.createTexture())
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,image)
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR)
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR)
    gl.generateMipmap(gl.TEXTURE_2D)
    gl.enable(gl.DEPTH_TEST)
    function upload(data,element=false) {
      const attr=gl.createBuffer(), kind=element?gl.ELEMENT_ARRAY_BUFFER:gl.ARRAY_BUFFER
      gl.bindBuffer(kind,attr)
      gl.bufferData(kind,data,gl.STATIC_DRAW)
      return attr
    }
    function use(i,buffer,size,type,normalize=false) {
      gl.bindBuffer(gl.ARRAY_BUFFER,buffer)
      gl.enableVertexAttribArray(i)
      gl.vertexAttribPointer(i,size,type,normalize,0,0)
    }
    upload(tris,true)
    use(0,upload(points),3,gl.FLOAT)
    use(1,upload(norm),3,gl.BYTE,true)
    use(2,upload(uv),2,gl.UNSIGNED_SHORT,true)
    for(const v of variants)v.buffers=[upload(v.joint),upload(v.weight),upload(v.heat)]
    const start=manta?[30,23]:[-33,7]
    let [angle,tilt]=start
    let active=0, mode=0, seek=0, pending=true, visible=false, last=0, raf=0
    let running=!matchMedia('(prefers-reduced-motion: reduce)').matches
    const range=$('input[type=range]'), play=$('.transport'), frame=$('.frame')
    const count=scene.frames, joints=scene.bind.length
    const end=scene.times[count-1], matrices=new Float32Array(16*joints)
    // The mobility film has 37 distinct poses. Blend its last sample back
    // into the first over one frame. The linked movie owns its own clock.
    const cycle=end+end/(count-1)
    const steps=['Surface','Rig','Stretch']
    range.max=String(count-1)
    const projection=(v,m)=>[0,1,2].map(i=>v[0]*m[i]+v[1]*m[i+3]+v[2]*m[i+6])
    function draw() {
      pending=false
      if(gl.isContextLost()){fail(root);return}
      const w=canvas.width,h=canvas.height
      const yaw=radians(angle), pitch=radians(tilt)
      const ca=Math.cos(yaw), sa=Math.sin(yaw), ce=Math.cos(pitch), se=Math.sin(pitch)
      const view=[ca,sa*se,-sa*ce, 0,ce,se, sa,-ca*se,ca*ce]
      const center=manta?[0,.31,-.28]:[0,.895,-.055]
      const scale=manta?Math.min(w/3.24,h/2.48):Math.min(w/2.62,h/2.2)
      const slice=Math.max(0,seek/end*(count-1))
      const low=Math.floor(slice), high=(low+1)%count, frac=slice-low
      for(let k=0;k<matrices.length;k++)matrices[k]=motion[low*matrices.length+k]*(1-frac)+motion[high*matrices.length+k]*frac
      gl.viewport(0,0,w,h)
      gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT)
      gl.uniformMatrix3fv(uniforms.view,false,view)
      gl.uniformMatrix4fv(uniforms['bones[0]'],false,matrices)
      gl.uniform3fv(uniforms.center,center)
      gl.uniform2f(uniforms.scale,2*scale/w,2*scale/h)
      gl.uniform1i(uniforms.mode,mode)
      gl.uniform1i(uniforms.grounded,manta?0:1)
      gl.drawElements(gl.TRIANGLES,tris.length,gl.UNSIGNED_INT,0)
      pen.clearRect(0,0,w,h)
      const variant=variants[active]
      if(mode===1) {
        const screen=scene.bind.slice(0,variant.joints).map(([x,y,z],i)=>{
          const q=[0,1,2].map(k=>{
            const j=i*16+k
            return matrices[j]*x+matrices[j+4]*y+matrices[j+8]*z+matrices[j+12]-center[k]
          })
          const p=projection(q,view)
          return [w/2+p[0]*scale,h/2-p[1]*scale,p[2]]
        })
        const r=Math.min(w,h)/114
        const order=screen.map((_,i)=>i).sort((a,b)=>screen[a][2]-screen[b][2])
        pen.lineCap='round'
        for(const i of order) {
          const [x,y,z]=screen[i],base=scene.parents[i]
          if(base<0)continue
          const [x0,y0]=screen[base]
          pen.beginPath();pen.moveTo(x0,y0);pen.lineTo(x,y)
          pen.strokeStyle='#061228b3';pen.lineWidth=r*1.35;pen.stroke()
          pen.lineWidth=r*.77
          pen.strokeStyle=scene.names[i]==='brush'?'#e4ff34':z<-.08?'#18a8bd':'#71fbff';pen.stroke()
        }
        for(const i of order) {
          const [x,y]=screen[i]
          pen.beginPath();pen.arc(x,y,r,0,Math.PI*2)
          pen.fillStyle=scene.names[i]==='brush'?'#e4ff34':'#fffce4';pen.fill()
          pen.strokeStyle='#10182f';pen.lineWidth=r*.36;pen.stroke()
        }
      }
      const index=Math.round(slice)%count
      range.value=String(index)
      range.style.setProperty('--at',Math.min(1,slice/(count-1))*100+'%')
      frame.textContent=String(index+1).padStart(3,'0')+' / '+String(count).padStart(3,'0')
      range.setAttribute('aria-valuetext','Frame '+(index+1)+' of '+count)
      if(!manta) $('.strain').textContent=variant.curve[index].toFixed(2)+'×'
    }
    function tick(now) {
      raf=0
      if(!visible||document.hidden||root.dataset.state==='fallback')return
      if(running){
        if(movie){
          if(!movie.paused)seek=Math.min(end,movie.currentTime)
        }else if(last)seek=(seek+Math.min(now-last,80)*.00078)%cycle
        pending=true
      }
      last=now
      if(pending)draw()
      if(running)raf=requestAnimationFrame(tick)
    }
    function invalidate(){
      pending=true
      if(!raf&&visible&&!document.hidden)raf=requestAnimationFrame(tick)
    }
    function playback() {
      play.setAttribute('aria-label',running?'Pause animation':'Play animation')
      root.classList.toggle('playing',running)
      if(movie&&root.dataset.state!=='fallback') {
        if(running&&visible&&!document.hidden)movie.play().catch(e=>{if(e.name!=='AbortError'){running=false;playback()}})
        else movie.pause()
      }
      last=0;invalidate()
    }
    function select(index) {
      active=index
      const v=variants[index]
      use(3,v.buffers[0],4,gl.UNSIGNED_BYTE)
      use(4,v.buffers[1],4,gl.FLOAT)
      use(5,v.buffers[2],1,gl.UNSIGNED_BYTE,true)
      all('[data-fit]').forEach(b=>button(b,+b.dataset.fit===index))
      root.classList.toggle('original',index===1)
      $('.count').textContent=v.joints+' joints'
      invalidate()
    }
    function display(value) {
      mode=value
      all('[data-layer]').forEach(b=>button(b,+b.dataset.layer===mode))
      root.dataset.layer=String(value)
      canvas.setAttribute('aria-label',(manta?'Sky manta':'Red panda')+' in motion. '+steps[value]+' view. Drag or use arrow keys to turn.')
      invalidate()
    }
    function reset() { [angle,tilt]=start;invalidate() }
    function stepTo(index) {
      running=false;seek=scene.times[clamp(index,0,count-1)]
      if(movie)movie.currentTime=seek
      playback()
    }
    range.addEventListener('input',()=>stepTo(Number(range.value)))
    play.addEventListener('click',()=>{running=!running;playback()})
    all('[data-layer]').forEach(b=>b.addEventListener('click',()=>display(+b.dataset.layer)))
    all('[data-fit]').forEach(b=>b.addEventListener('click',()=>select(+b.dataset.fit)))
    $('.reset').addEventListener('click',reset)
    let origin=null
    canvas.addEventListener('pointerdown',e=>{
      origin=[angle,tilt,e.clientX,e.clientY];canvas.setPointerCapture(e.pointerId)
    })
    canvas.addEventListener('pointermove',e=>{
      if(!origin)return
      angle=origin[0]+(e.clientX-origin[2])*.56
      tilt=clamp(origin[1]+(e.clientY-origin[3])*.25,-15,58)
      invalidate()
    })
    canvas.addEventListener('lostpointercapture',()=>{origin=null})
    canvas.addEventListener('keydown',e=>{
      if(e.key==='ArrowLeft'||e.key==='ArrowRight')angle+=e.key==='ArrowLeft'?-12:12
      else if(e.key==='ArrowUp'||e.key==='ArrowDown')tilt=clamp(tilt+(e.key==='ArrowUp'?4:-4),-15,58)
      else if(e.key==='Home')reset()
      else return
      e.preventDefault();invalidate()
    })
    all('[data-replay]').forEach(b=>b.addEventListener('click',()=>{
      angle=-68;tilt=4;select(+b.dataset.replay);display(2);stepTo(18)
      stage.scrollIntoView({block:'center'});canvas.focus({preventScroll:true})
    }))
    new ResizeObserver(()=>{
      const dpr=Math.min(devicePixelRatio||1,2)
      const {width,height}=stage.getBoundingClientRect()
      if(width&&height){
        overlay.width=canvas.width=Math.round(width*dpr)
        overlay.height=canvas.height=Math.round(height*dpr)
        if(!visible)draw()
        invalidate()
      }
    }).observe(stage)
    new IntersectionObserver(([entry])=>{visible=entry.isIntersecting;playback()}).observe(stage)
    document.addEventListener('visibilitychange',playback)
    canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();running=false;playback();fail(root)})
    select(0);display(manta?1:0);playback()
    if(gl.isContextLost())fail(root)
    else root.dataset.state='ready'
  }

  function fail(root){
    root.dataset.state='fallback'
    const movie=root.querySelector('.alternate')
    if(movie){movie.controls=true;movie.preload='metadata'}
    if(root.id==='manta')document.getElementById('pair').controls=true
    if(root.id==='porter')for(const button of root.querySelectorAll('[data-replay]'))button.hidden=true
  }
  window.rigScene=scene=>{
    const root=document.getElementById(scene.name)
    root.dataset.started='1'
    setup(scene,root).catch(error=>{console.warn('Offline playback fallback',error);fail(root)})
  }
  window.rigMissing=id=>fail(document.getElementById(id))
})()
