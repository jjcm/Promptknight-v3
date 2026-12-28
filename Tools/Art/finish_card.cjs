/** Compose a single comparison from the five identical camera passes.
 * node Tools/Art/finish_card.cjs <NightFinishes screenshot tag>
 * Uses the same @resvg/resvg-js dependency as mark.cjs.
 */
const fs = require('node:fs')
const {Resvg} = require('../../.venv/illustration/node_modules/@resvg/resvg-js')
const tag = process.argv[2]
if (!/^[a-z][a-z0-9_]*$/i.test(tag||'')) throw Error('Specify the screenshot tag')
const rules = fs.readFileSync('Source/PromptsNight/NightRules.cpp', 'utf8')
const names = Array.from(rules.match(/Names\[\]=\{([^}]+)\}/)[1].matchAll(/TEXT\("(\w+)"\)/g), m=>m[1])
const colors = rules.match(/Colors\[\]=\{([^}]+)\}/)[1].replaceAll('0x','#').split(',')
const bonus = Number(rules.match(/Stats\.Damage\*=1\.f\+([.\d]+)f\*Level/)[1])*100
if (!bonus || names.length !== 5 || names.length !== colors.length) throw Error('Weapon rules changed')
const img = (src, x, y, w, h) => '<image x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" xlink:href="data:image/png;base64,'+fs.readFileSync(src).toString('base64')+'"/>'
const text = (line,x,y,size,color,side='start',font='Barlow Condensed')=>'<text x="'+x+'" y="'+y+'" font-family="'+font+'" font-weight="800" text-anchor="'+side+'" font-size="'+size+'" fill="'+color+'">'+line+'</text>'
const star = (x,y,r,col) => '<path fill="'+col+'" transform="translate('+x+' '+y+') scale('+r+')" d="M 0 -1 Q .1 -.1 .84 0 Q .1 .12 0 1 Q -.1 .12 -.84 0 Q -.1 -.1 0 -1 Z"/>'
let svg = `<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="1832" height="832">
<defs>
  <linearGradient id="night" x2="1" y2=".4"><stop stop-color="#253362"/><stop offset="1" stop-color="#0c142e"/></linearGradient>
  <linearGradient id="shade" x2="0" y2="1"><stop stop-color="#0b142b" stop-opacity="0"/><stop offset="1" stop-color="#0b142b" stop-opacity=".92"/></linearGradient>
  <clipPath id="frame"><rect width="592" height="398" rx="18"/></clipPath>
</defs>
<rect width="1832" height="832" fill="#080f24"/>
<g transform="translate(14 14)" clip-path="url(#frame)">
<rect width="592" height="398" fill="url(#night)"/>
<path d="M500 -50H642L509 448H367Z M473 -50H482L349 448H340Z" fill="#6b94ef" opacity=".12"/>`
svg+=img('Content/Ink/Brand.png',328,40,244,244)+img('Content/Ink/Wordmark.png',27,19,235,123)
svg+=text('SUNSTREAK',33,240,69,'#fafcff')+text('RIFLE     /     5 FINISHES',36,279,28,'#72eaff')
svg+=text('Collect a matching rifle to upgrade.',35,354,25,'#f4f9ff','start','Reef')
svg+=star(317,88,14,'#fffeec')+star(293,109,7,'#a3edfa')+star(549,234,15,'#ffec94')+'</g>'
for (let tier=0;tier<names.length;tier++) {
  const x=14+606*((tier+1)%3), y=tier<2?14:420
  const hue=colors[tier]
  svg+='<g transform="translate('+x+' '+y+')" clip-path="url(#frame)"><rect width="592" height="398" fill="#121d3a"/>'
  svg+=img('Saved/Shots/'+tag+'/Finish_2_'+tier+'_34.png',-38,-31,688,387)
  svg+='<rect y="260" width="592" height="94" fill="url(#shade)"/><rect y="326" width="592" height="72" fill="#101933"/>'
  svg+='<rect y="320" width="592" height="6" fill="'+hue+'"/>'
  svg+=text(names[tier].toUpperCase(),22,377,43,hue)
  svg+=text((tier?'+'+(tier*bonus)+'%':'BASE')+' DAMAGE',568,374,28,'#f5f8ff','end')
  svg+='<path d="M438 0h154v47H426Z" fill="#080f24" fill-opacity=".84"/>'
  for(let i=0;i<5;i++)svg+=star(457+26*i,23,13,i<=tier?hue:'#55607c')
  svg+='</g>'
}
const fonts=['BarlowCondensed-ExtraBold.ttf','Reef-Bold.ttf'].map(file=>'Content/Type/'+file)
const image=new Resvg(svg+'</svg>',{font:{fontFiles:fonts,loadSystemFonts:false}}).render().asPng()
fs.mkdirSync('Proof/Combat',{recursive:true})
fs.writeFileSync('Proof/Combat/Sunstreak.png',image)
