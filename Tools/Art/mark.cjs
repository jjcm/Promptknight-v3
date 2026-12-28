/** Draw the title from a small set of purpose-built lettering outlines.
 * Rebuild from the project root with node Tools/Art/mark.cjs.
 * Dev dependency: npm install --no-save --prefix .venv/illustration @resvg/resvg-js@2.6.2
 */
const fs=require('node:fs'), path=require('node:path')
const {Resvg}=require('../../.venv/illustration/node_modules/@resvg/resvg-js')
const out='Content/Ink'
fs.mkdirSync(out,{recursive:true})
function draw(file,w,h,v,width) {
 const svg='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 '+w+' '+h+'" width="'+w+'" height="'+h+'">'+v+'</svg>'
 fs.writeFileSync('Tools/Art/'+file+'.svg',svg)
 const png=new Resvg(svg,{fitTo:{mode:'width',value:width||Math.round(w*2)}}).render().asPng()
 fs.writeFileSync(out+'/'+file+'.png',png)
}
module.exports={draw}
const a={
 P:[80,'M0 0H44Q80 0 80 34Q80 70 44 70H31V100H0Z M31 23V47H39Q50 47 50 34Q50 23 39 23Z'],
 R:[86,'M0 0H45Q82 0 82 34Q82 56 65 63L87 100H51L34 69H31V100H0Z M31 23V47H40Q51 47 51 34Q51 23 40 23Z'],
 O:[91,'M0 50Q0 -2 45 -2Q91 -2 91 50Q91 102 45 102Q0 102 0 50Z M32 50Q32 77 45 77Q59 77 59 50Q59 23 45 23Q32 23 32 50Z'],
 M:[110,'M0 0H39L55 47L71 0H110V100H80L82 46L65 100H45L28 46L30 100H0Z'],
 T:[84,'M-1 0H85V27H58V100H26V27H-1Z'],
 S:[78,'M2 92L9 69Q23 78 39 78Q49 78 49 72Q49 67 32 63Q0 56 0 31Q0 -2 42 -2Q62 -2 77 7L69 30Q55 22 41 22Q31 22 31 28Q31 33 49 37Q80 44 80 68Q80 102 38 102Q16 102 2 92Z'],
 K:[98,'M0 0H32V39L60 0H98L61 45L98 100H60L39 65L32 73V100H0Z'],
 N:[95,'M0 0H37L65 52L62 0H95V100H60L30 45L33 100H0Z'],
 I:[35,'M0 0H35V100H0Z'],
 G:[91,'M0 53Q0 -2 54 -2Q74 -2 88 6L81 32Q70 25 56 25Q34 25 34 52Q34 78 54 78L61 77V64H47V42H91V93Q75 102 51 102Q0 102 0 53Z'],
 H:[96,'M0 0H34V36H62V0H96V100H62V64H34V100H0Z']
}
function lettering(word,x,y,w,h,spacing) {
 const list=[...word],width=list.reduce((s,c)=>s+a[c][0]+spacing,0)-spacing
 let offset=0
 return '<g transform="translate('+x+' '+y+') scale('+(w/width)+' '+(h/100)+')">'+list.map((c,i)=>{
  const [wid,d]=a[c]
  let v='<path fill-rule="evenodd" transform="translate('+offset+')" d="'+d+'"/>'
  offset+=wid+spacing
  return v
 }).join('')+'</g>'
}
function star(x,y,r,color,stroke,w) {
 return '<path fill="'+color+'" stroke="'+stroke+'" stroke-width="'+w+'" stroke-linejoin="round" transform="translate('+x+' '+y+') scale('+r/100+')" d="M0 -100Q10 -24 78 0Q13 11 0 100Q-8 21 -78 0Q-10 -13 0 -100Z"/>'
}
if(require.main===module) {
 const top=lettering('PROMPT',43,6,580,95,5)
 const big=lettering('KNIGHT',47,112,572,140,6)
 const ink='#101033'
 let v='<defs><linearGradient id="lime" x1="0" x2="0.14" y1="0" y2="1"><stop stop-color="#e9ff82"/><stop offset=".3" stop-color="#d7ff42"/><stop offset="1" stop-color="#afd927"/></linearGradient></defs>'
 v+='<g transform="translate(42 73) rotate(-5) skewX(-12)">'
 v+='<g fill="'+ink+'" stroke="'+ink+'" stroke-width="21" stroke-linejoin="round"><g transform="translate(0 10)">'+top+big+'</g>'+top+big+'</g>'
 v+='<g fill="#8b8ec0" transform="translate(0 5)">'+top+'</g><g fill="#598537" transform="translate(0 7)">'+big+'</g>'
 v+='<g fill="#fffef1">'+top+'</g><g fill="url(#lime)">'+big+'</g>'
 v+='<path d="M17 267Q185 262 316 262Q138 273 17 284Z" fill="#82edff"/><path d="M20 283Q438 274 561 238L607 250Q411 290 20 283Z" fill="'+ink+'"/>'
 v+='<path d="M61 282Q393 274 609 225Q566 271 61 282Z" fill="#fffef1"/>'
 v+=star(593,229,65,'#fffef1',ink,15)+star(593,229,29,'#8cedff','none',0)
 v+=star(45,116,37,'#fffef1',ink,17)+star(15,164,14,'#9ceeff','none',0)
 v+='</g>'
 draw('Wordmark',694,362,v,1666)
 draw('Brand',1000,1000,require('./sol.cjs')(),480)
}
