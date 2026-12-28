// Sol's helmet on the twilight blue of Lantern Shoals.
const fs=require('node:fs')
const {Resvg}=require('../../.venv/illustration/node_modules/@resvg/resvg-js')
const base='Build/Mac/Resources/Assets.xcassets', out=base+'/AppIcon.appiconset'
fs.mkdirSync(out,{recursive:true})
const art='<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">'+
'<defs>'+
'<linearGradient id="navy" x1="0" y1="0" x2=".26" y2="1"><stop stop-color="#4865bf"/><stop offset=".33" stop-color="#313770"/><stop offset="1" stop-color="#0b0e2e"/></linearGradient>'+
'<path id="tile" d="M420 98H604C777 98 810 105 863 161C919 214 926 247 926 420V604C926 777 919 810 863 863C810 919 777 926 604 926H420C247 926 214 919 161 863C105 810 98 777 98 604V420C98 247 105 214 161 161C214 105 247 98 420 98Z"/>'+
'<filter id="soft" x="-.2" y="-.2" width="1.4" height="1.4"><feGaussianBlur stdDeviation="12"/></filter></defs>'+
'<use href="#tile" transform="translate(0 19)" fill="#05051d" opacity=".36" filter="url(#soft)"/>'+
'<use href="#tile" fill="url(#navy)" stroke="#8abae7" stroke-width="5"/>'+
'<use href="#tile" transform="translate(6 6) scale(.988)" fill="none" stroke="#0e1237" stroke-opacity=".52" stroke-width="9"/>'+
'<circle cx="522" cy="521" r="360" fill="#a1bacd" opacity=".08"/>'
const sol=require('./sol.cjs')
const icon=small=>art+'<g transform="translate(103 111) scale(.81)">'+sol(small)+'</g></svg>'
const info={author:'xcode',version:1},images=[]
for(let n of [16,32,128,256,512]) for(let scale of [1,2]){
  const size=n+'x'+n,filename='icon_'+size+(scale>1?'@2x':'')+'.png'
  const render=new Resvg(icon(n*scale<=48),{fitTo:{mode:'width',value:n*scale}}).render()
  fs.writeFileSync(out+'/'+filename,render.asPng())
  images.push({idiom:'mac',size,scale:scale+'x',filename})
}
fs.writeFileSync(base+'/Contents.json',JSON.stringify({info},null,2))
fs.writeFileSync(out+'/Contents.json',JSON.stringify({images,info},null,2))
