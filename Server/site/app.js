'use strict'
const $ = (q, root=document) => root.querySelector(q)
const main = $('#main'), dialog=$('#dialog'), statusText=$('#notice')
const esc = val => String(val??'').replace(/[&<>"']/g, c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))
const icon = (id,cls='') => `<svg aria-hidden="true" class="ico ${cls}"><use href="#${id}"/></svg>`
const samples=[
 ['sol','Sol','A knight in shining steel with a crimson plume and a royal blue sash.'],
 ['sumi','Sumi','A curious tangerine octopus with teal goggles and an adventurous grin.'],
 ['dash','Dash','A daring corgi pilot in a leather harness and vintage flying goggles.'],
 ['kiko','Kiko','A fearless island explorer in a sunny yellow jacket and bright sneakers.'],
 ['kite','Kite','An electric blue manta ray with yellow markings and wide sweeping fins.'],
 ['guest_fox','Frost Pouch','A small arctic fox mail carrier with a dark teal satchel and brass stamp.'],
 ['guest_bulk','Anchor Ace','A towering orange harbor rescue robot with a tiny cobalt blue head.'],
 ['guest_pea','Pea Pilot','A little pea-headed space explorer with leaf ears and a silvery flight suit.']
]
const title={leaderboard:'Leaderboard',studio:'Skin studio',signup:'Create account',login:'Log in',stats:'Player stats',link:'Link your game',checkout:'Checkout'}
const here = () => playerPath.test(location.pathname)?'profile':location.pathname.slice(1)
const draft={prompt:'',lane:'free',ref:'',name:'',preview:'',key:'',sample:0}
const userState={user:null,social:null,skins:null,stats:null,queue:null,link:'',joined:false,active:false}
let alertTimer, target='', tick=0, task=false, serial=0, pollBusy=false
const busyStates=new Set(['queued','working','checkout'])
const currentJob=()=>userState.skins?.find(s=>busyStates.has(s.state))
// A game deep link carries only an optional draft, never a session key.
if(location.pathname==='/studio' && location.hash.startsWith('#from-game=')){
 const q=new URLSearchParams(location.hash.slice(1))
 draft.prompt=(q.get('from-game')||'').slice(0,240)
 history.replaceState({},'',location.pathname)
}
const clipLink=()=>location.hash.slice(1).toLowerCase().replaceAll('-','')
const pageURL=()=>location.pathname+location.search+location.hash
function notify(msg){
 statusText.textContent=msg
 statusText.hidden=!msg
 clearTimeout(alertTimer)
 alertTimer=setTimeout(()=>statusText.hidden=true,5000)
}
function problem(e,form){
 const el=form && $('.error',form)
 if(el){el.textContent=e.message;el.hidden=false}
 else notify(e.message)
}
async function api(path,input) {
 const init={credentials:'same-origin',cache:'no-store',signal:AbortSignal.timeout(input?.reference?90000:19000)}
 if(input!==undefined)Object.assign(init,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(input)})
 let res, data
 try {res=await fetch('/v1/'+path,init); data=await res.json()}
 catch {throw Error('The island is out of reach. Check your connection and try again.')}
 if(!res.ok){ const e=Error(data.error||'Please try again in a moment.');e.code=res.status;throw e }
 return data
}
function minutes(value){
 if(value<=60)return 'about 1 min'
 let m=Math.ceil(value/60)
 return (m>=60?Math.floor(m/60)+' hr ':'')+(m%60?m%60+' min':'')
}
const dateText=stamp=>new Intl.DateTimeFormat(undefined,{dateStyle:'medium',timeStyle:'short'}).format(new Date(stamp*1000))
const avatar=(i,cls='')=>`<span class="avatar tone${i} ${cls}"><img src="/assets/${samples[i][0]}.webp" alt="${samples[i][1]}"></span>`
const playerIcon=name=>avatar([...name].reduce((a,c)=>a+c.charCodeAt(0),0)%samples.length)
const heroImage=`<picture class="harbor" aria-hidden="true"><img fetchpriority="high" sizes="(max-width:680px) 140vw,100vw" srcset="/assets/harbor-1170.webp 1170w,/assets/harbor-1952.webp 1952w,/assets/harbor-2880.webp 2880w" src="/assets/harbor-1952.webp" alt=""></picture>`
const wordmark='<img class="mark" src="/assets/wordmark.webp" width="1666" height="869" alt="PromptKnight">'
const sparkle=icon('spark','star')
const closeIcon=`<button class="close" type="button" aria-label="Close" data-action="close">${icon('close')}</button>`
const promptTip='A pirate penguin in a captain’s hat…'
const baseError='<p class="error" role="alert" hidden></p>'
const comp=icon('compass','rose')
function nav(){
 const user=userState.user
 const link=(key,name)=>`<a href="/${key}"${here()===key?' aria-current="page"':here()==='profile'&&key==='leaderboard'?' aria-current="true"':''}>${name}</a>`
 $('#navbar').innerHTML=`<a class="brand" href="/"><img src="/assets/Brand.png" alt="" width="60" height="60">${wordmark}</a>
 <nav aria-label="Main">${link('','Game')}${link('studio','Skin studio')}${link('leaderboard','Leaderboard')}${link('stats','Stats')}${user?.admin?link('admin','Admin'):''}</nav>
 <div class="auth">${user?`<a href="/stats" class="btn quiet player">${avatar(0)}<span>${esc(user.username)}</span></a><button class="out" data-action="logout">Log out</button>`:`<a class="btn quiet" href="/login">Log in</a><a class="btn lime" href="/signup">Sign up</a>`}</div>`
}
function home(){
 return `<div class="front">
 <section class="hero">
 ${heroImage}
 <div class="heroCopy">
 <h1>${wordmark}</h1>
 <h2>Win the match. Keep the skin.</h2>
 <p>Describe your character. Drop into battle.<br>One match decides who keeps it.</p>
 <div class="actions">
 <button class="btn lime primary" data-action="download">${icon('save')}Download game ${icon('arrow')}</button>
 <a href="/studio" class="btn glass primary">${icon('wand')}Create a skin ${icon('arrow')}</a>
 </div>
 </div>
 </section>
 <section class="jumbo panel">
 <div class="jumboInner">
 <div class="jumboTitle"><h2>Create your skin ${sparkle}</h2><p>Describe it. Play it. Win to keep it.</p></div>
 <form id="promptbar">
 <label class="promptfield">${icon('wand')}<input type="text" name="prompt" aria-label="Describe your skin" placeholder="${promptTip}" value="${esc(draft.prompt)}" maxlength="240" autocomplete="off"><button type="submit" class="go" aria-label="Take this prompt to the studio">${icon('arrow')}</button></label>
 </form>
 <div class="teaser portraits" aria-label="Try a character prompt">${portraits()}</div>
 <span class="youridea" aria-hidden="true"><svg viewBox="0 0 84 42"><path d="M82 40Q68 0 4 12M15 1 3 12 17 19"/></svg>Your<br>idea<br>here</span>
 </div>${comp}
 </section>
 </div>
 <section class="stories wrap" aria-label="How to play">
 <article><div class="shot"><video src="/assets/cricket.mp4" poster="/assets/cricket.jpg" muted playsinline loop controls preload="none" aria-label="Flicker Fiddle, a six-legged cricket, in the Unreal motion lab"></video></div>
 <div><span class="tag">${icon('wand')} From prompt to player</span><h2>Six legs. One <em>battle cry.</em></h2><p>Meet Flicker Fiddle, a cricket in a red neckerchief. Its back-mounted hammer pivots around its antennae, leaving all six feet free to sprint.</p><button class="textlink" data-action="cricket">Try the cricket prompt ${icon('arrow')}</button></div></article>
 <article><div class="shot"><img src="/assets/island.webp" loading="lazy" alt="In-game view of the island and combat HUD"></div>
 <div><span class="tag">${icon('globe')} Battle royale</span><h2>One island. <em>One winner.</em></h2><p>Play solo or bring up to three friends. Mark a landing spot, find a chest and outrun the storm. Get a random skin or try your own creation. Win to unlock it in the lobby. Lose a trial and the Blender can deal that skin to another player. Trials with imperfect animations are deleted on a loss.</p><button class="textlink" data-action="download">Get the game ${icon('arrow')}</button></div></article>
 </section>`
}
function portraits(){
 return samples.map(([key,name],i)=>`<button type="button" class="example" title="Try ${name}’s prompt" aria-label="Use ${name}’s prompt" aria-pressed="${i===draft.sample}" data-action="sample" data-n="${i}">${avatar(i)}</button>`).join('')
}
function popup(body,cls='',heading=''){
 if(heading)dialog.setAttribute('aria-labelledby',heading)
 else dialog.removeAttribute('aria-labelledby')
 dialog.className='panel '+cls
 dialog.innerHTML=closeIcon+body
 if(!dialog.open)dialog.showModal()
 dialog.scrollTop=0
}
const downloads={
 mac:{title:'macOS',hardware:'Mac with Apple silicon',icon:'apple',file:'ZIP'},
 windows:{title:'Windows',hardware:'Windows · x86-64',icon:'desktop',file:'ZIP'},
 linux:{title:'Linux',hardware:'Linux · x86-64 · Vulkan',icon:'desktop',file:'tar.gz'}
}
function selectBuild(info,target){
 const record=info[target], os=downloads[target]
 const [major,minor,patch]=record.version.split('.').map(Number)
 const signedWindows=major>0||minor>8||(minor===8&&patch>=6)
 const updates=major>0||minor>=7
 for(const el of dialog.querySelectorAll('[data-target]')) el.setAttribute('aria-pressed',String(target===el.dataset.target))
 const note=target==='windows'?
   (signedWindows?'Extract the ZIP and open <strong>PromptKnight.exe</strong> beside the Game folder. Signed by Diffui, Inc.':
   'Extract the entire ZIP, then open PromptKnight.exe. This Windows build is unsigned.'):
   target==='linux'?
   'Extract the archive and run PromptKnight.sh from the PromptKnight folder.':
   record.notarized?'Open the ZIP and drag PromptKnight into Applications.':'This preview is locally signed. Apple hasn’t notarized it, so macOS may block it from opening.'
 $('#buildInfo',dialog).innerHTML=`<p class="gameRelease">${os.hardware} <span>v${esc(record.version)} &nbsp;·&nbsp; ${(record.bytes/1e9).toFixed(2)}&nbsp;GB</span></p>
 <p class="note">${note}</p>
 <a class="btn primary lime" download href="/download/${target}">${icon('save')}Download ${os.file}</a>
 ${updates?'<p class="patchNote">Future updates download in the lobby. Select <strong>Restart</strong> to install them.</p>':''}
 ${target==='windows'&&signedWindows?'<p class="patchNote">SmartScreen may flag a new release. Select <strong>More info</strong> and check for <strong>Diffui, Inc.</strong> The game also starts PromptsNight.exe. If the publisher is missing or different, stop.</p>':''}
 <details><summary>Verify the download</summary><p>SHA-256</p><code>${esc(record.sha256)}</code><a class="textlink" href="/download/${target}.sha256" download>Save checksum ${icon('save')}</a></details>`
 const verify=$('#buildInfo details',dialog)
 verify.addEventListener('toggle',()=>{
  if(verify.open&&dialog.open)verify.scrollIntoView({block:'nearest'})
 })
}
async function download(){
 const info=await api('release')
 const targets=Object.keys(downloads).filter(key=>info[key])
 const preferred=/Windows NT/i.test(navigator.userAgent)?'windows':/Linux/i.test(navigator.userAgent)&&!/Android/i.test(navigator.userAgent)?'linux':'mac'
 const selected=targets.includes(preferred)?preferred:targets[0]
 const bar=targets.length>1?`<div class="platforms" role="group" aria-label="Operating system">${targets.map(t=>
  `<button type="button" data-target="${t}" aria-controls="buildInfo">${icon(downloads[t].icon)}${downloads[t].title}</button>`).join('')}</div>`:''
 popup(`<img class="badge" src="/assets/Brand.png" alt=""><h2>Play <em>PromptKnight</em></h2>
 ${selected?bar+'<div id="buildInfo" aria-live="polite"></div>':`<p>The next build is in testing. You can create a character in the meantime.</p><a class="btn lime" href="/studio">Open skin studio ${icon('arrow')}</a>`}`,'installer')
 if(selected){
  selectBuild(info,selected)
  for(const el of dialog.querySelectorAll('[data-target]'))el.addEventListener('click',()=>selectBuild(info,el.dataset.target))
 }
}
function privacy(){
 popup(`<h2>Player <em>privacy</em></h2><p>PromptKnight stores your username, email, password hash, friends, match results, per-weapon combat totals and creations. A session cookie keeps you signed in. Public profiles and leaderboards show usernames, match stats and portraits of skins won or in the Blender. Your email, prompts, reference images and unfinished trials stay private.</p><p>Use references you have permission to share. Images are resized, stripped of metadata and sent to our generation machine. For troubleshooting, the game administrator can compare the prompt and generated sketch with a private reference thumbnail. Reference thumbnails expire after three newer results of the same kind (completed or failed) and are removed if you cancel. Rapid sends your prompt, resized reference if provided and generated views to fal for sketches and animation. Stripe hosts payment details.</p><p>Your skin appears to other players during a match. If you lose on its trial run, the skin goes into the Blender for other players to use. Avoid personal details in prompts and images.</p><button data-action="close" class="btn lime">Got it</button>`)
}

function authPage(register){
 const field=(type,id,name,symbol,desc,extra)=>{
   const hint=register?`<span id="${id}Hint" class="fieldHint" aria-live="polite" aria-atomic="true"></span>`:''
   const aria=register?`aria-labelledby="${id}Label" aria-describedby="${id}Hint"`:''
   return `<label class="field">${icon(symbol)}<span>
    <span class="fieldHead"><span id="${id}Label">${name}</span>${hint}</span>
    <input type="${type}" name="${id}" placeholder="${desc}" ${aria} ${extra} required>
   </span></label>`
 }
 const alt=register?'Log in':'Create an account'
 return `<section class="authPage">
 ${heroImage}
 <div class="authArt">${wordmark}<h2>Win the match. Keep the skin.</h2></div>
 <div class="authBox panel">
 ${comp}
 <h1>${register?'Create your<br><em>account</em>':'Welcome <em>back</em>'}</h1>
 <p>${target.startsWith('/link')?'Sign in to connect this game to your account.':register?'One account for your skins, friends and match history.':'Your locker and squad are waiting.'}</p>
 <form id="authForm" ${register?'novalidate':''}>
 ${field('text','username','Username','person',register?'Choose a unique name':'Enter your username',(register?'':'maxlength="18" ')+'minlength="3" pattern="[a-zA-Z0-9_]{3,18}" title="Use letters, numbers or underscores." autocomplete="username" autocapitalize="none" spellcheck="false"')}
 ${register?field('email','email','Email','mail','you@example.com','autocomplete="email"'):''}
 ${field('password','password','Password','lock',register?'At least 6 characters':'Enter your password',(register?'':'maxlength="256" ')+'minlength="6" pattern=".{6,}" title="Use at least 6 characters." autocomplete="'+(register?'new-password':'current-password')+'"')}
 ${baseError}
 <button class="btn lime primary" type="submit">${icon(register?'person':'arrow')}${register?'Create account':'Log in'} ${icon('arrow')}</button>
 </form>
 <div class="divider">or</div>
 <a class="btn outline wide" href="/${register?'login':'signup'}">${alt} ${icon('arrow')}</a>
 <button class="privacy" data-action="privacy">How we use your info</button>
 </div>
 </section>`
}
function linkPage(){
 const code=clipLink()
 const value=/^[0-9a-f]{10}$/.test(code)?code.slice(0,5)+'-'+code.slice(5):''
 return `<section class="authPage">${heroImage}<div class="panel authBox">${comp}
 <img class="badge" src="/assets/Brand.png" alt="">
 <h1>${userState.joined?'Game <em>linked</em>':'Link <em>your game</em>'}</h1>
 ${userState.joined?`<p>Return to PromptKnight to play as <strong>${esc(userState.user.username)}</strong>.</p><a class="btn lime" href="/stats">View player stats</a>`:`<p>Only continue if you started this request in your own game and the codes match.</p>
 <form id="pair">
 <label class="field">${icon('lock')}<span>Game code<input type="text" name="code" class="pairCode" value="${esc(value)}" pattern="[0-9a-fA-F]{5}-?[0-9a-fA-F]{5}" maxlength="11" placeholder="ABCDE-12345" autocomplete="off" spellcheck="false" required></span></label>
 ${baseError}
 <button class="btn primary lime" type="submit">Link as ${esc(userState.user.username)} ${icon('arrow')}</button>
 </form><button data-action="logout" class="privacy">Use a different account</button>`}
 </div></section>`
}
function durations(lane){
 const t=userState.queue?.[lane]
 if(!t)return 'Checking times…'
 if(lane==='rapid'&&!userState.queue.canPay)return userState.queue.test?'Private test':'Unavailable'
 if(!t.online)return 'Worker offline'
 return (t.delayed?'Delayed':'Est. '+minutes(t.seconds))+(t.waiting?' · '+t.waiting+' ahead':'')
}
function rapidPrice(){
 const cents=userState.queue?.price
 return Number.isSafeInteger(cents)&&cents>0?'$'+(cents/100).toFixed(cents%100?2:0):''
}
// One paired-view video per take. Keep this in sync with the rapid 480p
// recipe in Tools/Art/fal_takes.py and the two full runs in Docs/Production.md.
const typicalVideoCost = '$'+(42 * 5.17 * .025).toFixed(2)
function queueInfo(){
 popup(`<div class="queueCopy panel">
   <h2 id="queueTitle">Why is the free queue so slow and why does the <em>rapid tier cost so much?</em></h2>
   <figure><img src="/assets/jacobs-gpu.jpg" width="1024" height="1365" alt="Jacob pointing to the wood-fronted computer that runs the free queue in his office.">${icon('spark')}</figure>
   <p>The free queue runs on <strong>Jacob's GPU in his office.</strong> It's literally this one right here he's pointing at, and it keeps his office warm in the winter.</p>
   <p>The paid queue uses <strong>H3 Max Turbo</strong> to render videos for the motion work, which, while fast, costs an average of <strong class="videoCost">${typicalVideoCost}</strong> in API costs. Getting all of the animations for literally <strong>ANY</strong> type of character requires a lot of reference videos.</p>
   <p>Jacob is subsidizing these slightly, so <em>you're welcome.</em></p>
 </div>`,'queueStory','queueTitle')
}
function lanes(){
 const q=userState.queue
 const ready=q?.canPay&&q.offer&&rapidPrice()
 if(!ready)draft.lane='free'
 return ['free','rapid'].map((l,i)=>`<label class="lane ${i&&!ready?'unavailable':''}">
 <input name="lane" data-offer="${i?esc(q?.offer||''):''}" value="${l}" type="radio" ${draft.lane===l?'checked':''} ${i&&!ready?'disabled':''}>
 ${icon(i?'bolt':'time')}<span><b>${i?'Rapid'+(rapidPrice()?' · '+rapidPrice():''):'Free queue'}</b><small>${durations(l)}</small></span></label>`).join('')
}
function fieldImage(){
 if(draft.preview)return `<img class="refIcon" src="${esc(draft.preview)}" alt=""><span>${esc(draft.name)}</span><button type="button" aria-label="Remove reference" data-action="clearImage" class="mini">${icon('close')}</button>`
 return `<label for="ref">${icon('image')}<span>Attach a reference <small>JPG, PNG or WebP · 6 MB max</small></span>${icon('plus')}</label>`
}
function priceButton(){
 const fast=draft.lane==='rapid'
 if(!userState.user)return 'Sign up to create'
 return fast?(userState.queue?.test?'Test checkout · '+rapidPrice():'Continue to '+rapidPrice()+' checkout'):'Join the free queue'
}
function creator(){
 return `<form id="forge" class="panel">
 <label class="tag" for="prompt">${icon('spark')} Your prompt</label>
 <textarea id="prompt" aria-describedby="bodyHint" rows="4" maxlength="240" name="prompt" placeholder="${promptTip}">${esc(draft.prompt)}</textarea>
 <div class="formline"><span id="bodyHint">Body type is detected automatically.</span><small id="letters">${draft.prompt.length}/240</small></div>
 <div class="file"><input class="sr" id="ref" type="file" accept="image/jpeg,image/png,image/webp"><div id="fileView">${fieldImage()}</div></div>
 <div class="queuePicker">
   <div id="lanes" role="group" aria-label="Generation speed">${lanes()}</div>
   <button type="button" class="queueInfo" data-action="queueInfo" aria-label="About free queue times and Rapid pricing" aria-haspopup="dialog" aria-controls="dialog" title="About free queue times and Rapid pricing">${icon('info')}</button>
 </div>
 <p id="terms">${terms()}</p>${baseError}
 <button type="submit" class="btn primary lime" id="order">${priceButton()} ${icon('arrow')}</button>
 </form>`
}
function terms(){
 const trial='Win to keep your skin. Lose and it goes to the Blender, unless it has an imperfect animation. Those skins are deleted on a loss.'
 if(draft.lane!=='rapid')return trial
 const payment=userState.queue?.test?'Stripe test checkout. No real charge.':
   'One '+rapidPrice()+' USD payment, tax included. Stripe shows your local total at checkout. If generation fails, you get a full refund.'
 return payment+' Rapid sends your prompt, any resized reference and generated views to fal for sketches and animation. '+trial+'\n'
}
const visibleStates = {working:'Creating',ready:'Ready',refunded:'Refunded',failed:'Failed',checkout:'Awaiting payment',queued:'In queue',trial:'Trial',kept:'Kept',blended:'Blender'}
function jobDetail(j){
 const checkout=j.state==='checkout',pending=checkout&&j.processing
 return `<div class="panel job">
 <div class="tag">${icon(j.lane==='rapid'?'bolt':'time')} ${j.lane==='rapid'?'Rapid':'Free queue'}</div>
 <h2>${pending?'Confirming payment':visibleStates[j.state]} ${j.state==='queued'?`<em>#${j.position}</em>`:sparkle}</h2>
 <p class="description">“${esc(j.prompt)}”</p>
 ${pending?`<p>Stripe is processing your payment. Your skin will join the rapid queue automatically once it clears.</p>`:checkout?`<p>Complete checkout to start generation. ${userState.queue?.test?'Test mode is active.':''}</p>`:
 `<progress value="${j.progress}" max="1" aria-label="Skin progress"></progress>
 <div class="formline"><strong>${esc(j.message||'Waiting for the studio')}</strong><span>${Math.floor(j.progress*100)}%</span></div>
 <div class="eta">${icon('time')}<div>${!j.online?'The worker is offline. Your place is saved.':j.delayed?(j.state==='queued'?'A skin ahead of you is taking longer than usual. Your place is saved.':'Your skin is taking longer than usual. We’ll update the estimate when work progresses.'):`<strong>${minutes(j.seconds)} left</strong><small>Estimated finish · ${dateText(j.eta)}</small>`}</div></div>`}
 <div class="stack">
 ${checkout&&!pending?`<button class="btn primary lime" data-action="checkout" data-key="${j.id}">Return to checkout ${icon('arrow')}</button>`:''}
 ${(checkout&&!pending)||j.lane==='free'&&['queued','working'].includes(j.state)?`<button class="btn outline" data-action="cancelJob" data-key="${j.id}">Cancel request</button>`:''}
 </div></div>`
}
function inProgress(j){
 const steps=['Queue','Sketch','Model','Film','Motion','Polish']
 const phase={queue:0,concept:1,mesh:2,rig:2,reader:3,samples:3,video:3,track:4,finish:5,export:5}
 const step=phase[j.step]??[.01,.075,.18,.79,.916].filter(t=>j.progress>=t).length
 const visible=['concept','bind'].includes(j.art)&&/^[a-f0-9]{64}$/.test(j.preview||'')
 const heading=visible?j.art==='concept'?'First sketch':'Model preview':j.state==='queued'?'In the queue':'Sketch in progress'
 const message=visible?j.art==='concept'?'This is the drawing your model is built from.':'Your character is being fitted for the island.':
   'Your first sketch will appear here as soon as it’s ready.'
 return `<section class="exampleView workshop" aria-label="Your character in progress">
 <span class="tag">${icon('wand')} Your character</span>
 ${visible?`<img class="subject ref" src="/v1/skins/${esc(j.id)}/preview?v=${esc(j.preview)}" alt="${heading} of your character">`:
   `<div class="waitingStar" aria-hidden="true">${sparkle}</div>`}
 <div class="caption"><h2>${heading}</h2><p>${message}</p></div>
 <ol aria-label="Production stages" class="phases">${steps.map((x,i)=>`<li ${i===step?'aria-current="step"':i<step?'class="done"':''}>${x}</li>`).join('')}</ol>
 </section>`
}
function showcase(){
 const job=currentJob()
 if(job&&job.state!=='checkout')return inProgress(job)
 const sample=samples[draft.sample]
 return `<div class="exampleView">
 <span class="tag">${icon('wand')} ${draft.preview?'Your reference':'From the island'}</span>
 <img class="subject ${draft.preview?'ref':''}" src="${esc(draft.preview||'/assets/'+sample[0]+'.webp')}" alt="${draft.preview?'Your image':sample[1]}">
 <div class="caption"><h2>${draft.preview?'Your reference':sample[1]}</h2>
 <p>${draft.preview?'The studio uses your image as a guide.':currentJob()?'Meet one of the island’s characters.':'Choose a character to borrow its prompt.'}</p></div>
 <div class="portraits">${portraits()}</div>
 </div>`
}
function skinVerdict(j){
 if(j.state!=='ready')return esc(j.message)
 if(j.ownership==='blended')return 'Returned to the Blender'
 if(j.ownership==='kept')return 'Unlocked in your locker'
 return j.grade==='imperfect'?'Win to keep it. Lose and this skin is deleted.':'Assigned automatically for a trial. Win to keep it.'
}
function skinGrade(j){
 if(j.state!=='ready'||!j.grade)return ''
 if(j.grade==='normal')return '<small class="motionGrade">Normal</small>'
 const names=(j.affectedAnimations||[]).map(x=>x==='swing'?'hammer swing':x.replaceAll('_',' '))
 return `<small class="motionGrade imperfect">Imperfect · ${esc(names.join(', '))}</small>`
}
function archive(){
 if(!userState.user)return ''
 const jobs=userState.skins?.filter(s=>!busyStates.has(s.state))||[]
 return `<section class="gallery panel">
 <div class="formline"><h2>My skins ${sparkle}</h2><a href="/stats" class="textlink">My stats ${icon('arrow')}</a></div>
 ${jobs.length?`<div class="grid">${jobs.map(j=>`<div class="skinTile">
 ${j.state==='ready'?`<img loading="lazy" alt="${esc(j.title)}" src="/v1/skins/${j.id}/portrait">`:''}
 <small class="flag ${j.ownership}">${visibleStates[j.state==='ready'?j.ownership:j.state]}</small>
 <h3>${esc(j.title||'Skin request')}</h3>
 ${skinGrade(j)}
 <p>${esc(j.prompt)}</p>
 <small>${skinVerdict(j)}</small>
 <button class="textlink" data-action="reuse" data-key="${j.id}">Use prompt ${icon('arrow')}</button>
 </div>`).join('')}</div>`:`<p class="subtle">Your completed characters will appear here. Link the game to use them in a match.</p>`}
 </section>`
}
function studio(){
 const active=currentJob()
 const query=new URLSearchParams(location.search)
 const returned=here()==='checkout' && active?.id===query.get('skin') && active?.lane==='rapid'
 const status=!returned?'':active.state!=='checkout'?'Payment confirmed. You can leave this page while your skin is being made.':
    query.get('cancel')&&!active.processing?'You left checkout. Resume or cancel your pending request.':'Checking payment status with Stripe.'
 return `<section class="inside studio wrap"><div class="studioColumns">
 <div><div class="intro"><h1>Skin <em>studio</em> ${sparkle}</h1>
 <p>${status||'Describe your character, add an image, or try both.'}</p></div>
 <div id="studioLeft">${active?jobDetail(active):creator()}</div></div>
 <div class="showcase" id="showcase">${showcase()}</div>
 </div>
 <div id="archive">${archive()}</div></section>`
}


const playerPath=/^\/players\/([a-z0-9_]{3,18})$/i
const playerLink=name=>'/players/'+encodeURIComponent(name)
const fmt=n=>Number(n).toLocaleString()
const winRate=s=>s?.matches?Number((s.wins*100/s.matches).toFixed(1))+'%':'—'
const avgPlace=s=>s?.matches?'#'+s.averagePlace.toFixed(1):'—'
const portrait=(s,lazy=true)=>s.image?`<img src="${esc(s.image)}" alt=""${lazy?' loading="lazy"':''}>`:icon('person')
const skinCount=n=>fmt(n)+(n===1?' skin':' skins')
const perMatch=s=>s?.matches?(s.eliminations/s.matches).toFixed(1):'—'

function playerShowcase({player:p,skins,records}){
 const best=skins[0]
 const stats=[
  ['crown','Wins',fmt(p.wins)],['bars','Matches',fmt(p.matches)],['bolt','Win rate',winRate(p)],
  ['target','Eliminations',fmt(p.eliminations)],['compass','Avg. place',avgPlace(p)]
 ]
 const collection=skins.map((s,i)=>`<button class="collector" data-owned="${i}" aria-haspopup="dialog">
  <span class="skinArt">${portrait(s)}<span>${icon('crown')}${fmt(s.wins)}</span></span>
  <strong>${esc(s.title)}</strong>
  <span class="skinNums"><b>${winRate(s)} wins</b>${fmt(s.matches)} ${s.matches===1?'match':'matches'}</span>
 </button>`).join('')
 const modes=[['solo','Solo'],['party','Multiplayer'],['recent','Last '+records.recent.matches+' '+(records.recent.matches===1?'match':'matches')]]
 return `<div class="profileTools">
  <a class="textlink" href="/leaderboard">${icon('arrow')} Leaderboard</a>
  <button class="textlink" id="copyPlayer"><svg class="ico" viewBox="0 0 24 24" aria-hidden="true"><path d="M10 13a5 5 0 0 0 7 .3l3-3a5 5 0 1 0-7-7l-2 2m3 6a5 5 0 0 0-7-.3l-3 3a5 5 0 1 0 7 7l2-2"/></svg>Copy profile link</button>
 </div>
 <section class="showcaseHero">
  <div class="playerIntro"><span class="globalRank">${icon('crown')} Global rank #${fmt(p.rank)}</span>
   <h1>${esc(p.username)}</h1><a href="#collection">${skinCount(skins.length)} won ${icon('arrow')}</a>
  </div>
  ${best?`<button class="signatureSkin" data-owned="0" aria-haspopup="dialog">${portrait(best,false)}<span>${esc(best.title)}</span></button>`:''}
 </section>
 <div class="scoreBand">${stats.map(([key,label,value])=>`<div><strong>${value}</strong><span>${icon(key)} ${label}</span></div>`).join('')}</div>
 <section id="collection"><h2>Skin collection ${sparkle}</h2>
 ${skins.length?`<div class="collectionGrid">${collection}</div>`:`<p class="boardEmpty">${esc(p.username)} hasn’t won a skin yet.</p>`}</section>
 <section class="recordSection"><h2>Match breakdown ${sparkle}</h2>
 <div class="recordGrid">${modes.map(([key,label])=>{
   const m=records[key]
   return `<section class="panel"><h3>${label}</h3>${m?`<strong>${winRate(m)} <span>win rate</span></strong>
    <dl><dt>Wins / matches</dt><dd>${fmt(m.wins)} / ${fmt(m.matches)}</dd>
    <dt>Top 10</dt><dd>${fmt(m.topTen)}</dd><dt>Elims per match</dt><dd>${perMatch(m)}</dd>
    <dt>Average place</dt><dd>${avgPlace(m)}</dd></dl>`:'<p>No matches yet.</p>'}</section>`
 }).join('')}</div></section>`
}

async function openPlayer(root,username){
 root.setAttribute('aria-busy','true')
 try{
  const data=await api('players/'+encodeURIComponent(username))
  if(!root.isConnected)return
  const name=data.player.username
  document.title=name+' · PromptKnight'
  root.innerHTML=playerShowcase(data)
  $('#copyPlayer',root).addEventListener('click',async()=>{
    const url=location.origin+playerLink(name)
    try{await navigator.clipboard.writeText(url);notify('Profile link copied.')}
    catch{popup(`<h2>Profile link</h2><input readonly aria-label="Profile link" value="${esc(url)}">`);$('input',dialog).select()}
  })
  root.addEventListener('click',e=>{
    const trigger=e.target.closest('[data-owned]')
    if(!trigger)return
    const s=data.skins[Number(trigger.dataset.owned)]
    popup(`<div class="fullPortrait">${portrait(s,false)}</div>
     <h2 id="skinName">${esc(s.title)}</h2><p>${esc(name)} · ${winRate(s)} win rate</p>
     <dl><dt>Wins / matches</dt><dd>${fmt(s.wins)} / ${fmt(s.matches)}</dd>
      <dt>Eliminations</dt><dd>${fmt(s.eliminations)}</dd><dt>Top 10</dt><dd>${fmt(s.topTen)}</dd>
      <dt>Average place</dt><dd>${avgPlace(s)}</dd></dl>`,'trophy','skinName')
  })
 }catch(e){
  if(!root.isConnected)return
  root.innerHTML=`<section class="boardEmpty"><h1>${e.code===404?'Player not found':'Couldn’t load profile'}</h1>
   <a class="textlink" href="/leaderboard">View leaderboard</a>
   ${e.code===404?'':'<button class="textlink" data-action="retry">Try again</button>'}</section>`
 }finally{root.removeAttribute('aria-busy')}
}

function leaderboard(){
 const filters=[['','All modes'],['solo','Solo'],['party','Multiplayer']]
 const url=new URLSearchParams(location.search)
 const mode=filters.find(([k])=>k===url.get('mode'))?.[0]||''
 const skins=url.get('view')==='skins'
 const subject=skins?'skin':'player'
 return `<section class="inside wrap leaderboard${skins?' bySkin':''}">
 <header class="boardTitle"><h1>Leader<em>board</em> ${sparkle}</h1>
 <p>${skins?'Ranked by win rate, then matches played. Each player counts once per match.':'Ranked by wins, then eliminations.'}</p></header>
 <div class="boardSwitch">
 <div class="boardViews"><a href="/leaderboard" data-view="players"${!skins?' aria-current="page"':''}>${icon('friends')} Players</a>
 <a href="/leaderboard?view=skins" data-view="skins"${skins?' aria-current="page"':''}>${icon('wand')} Skins</a></div>
 ${skins?`<label class="boardSample"><input id="boardMin" type="checkbox"${url.get('min')==='5'?' checked':''}> 5+ matches</label>`:''}
 </div>
 <div class="boardBar">
 <div class="boardModes" role="group" aria-label="Match type">${filters.map(([key,label])=>`<button type="button" data-mode="${key}" aria-pressed="${key===mode}">${label}</button>`).join('')}</div>
 <select id="boardPeriod" aria-label="Time period"><option value="">All time</option><option value="week"${url.get('period')==='week'?' selected':''}>Last 7 days</option></select>
 <label class="boardFind"><svg class="ico" aria-hidden="true" viewBox="0 0 24 24"><circle cx="10" cy="10" r="7"/><path d="m15 15 6 6"/></svg>
 <input type="search" id="boardSearch" maxlength="${skins?32:18}" autocomplete="off" autocorrect="off" spellcheck="false" aria-label="Find a ${subject}" placeholder="Find a ${subject}"></label>
 </div>
 <div id="boardData" aria-busy="true"><p class="boardEmpty">Loading standings…</p></div>
 <p id="boardStatus" class="sr" role="status"></p>
 </section>`
}

function standings(data,search){
 const prev=data.page>1, next=data.page*data.size<data.total
 const skins=!!data.skins
 const rows=skins?data.skins.map(s=>`<tr class="place${s.rank<=3?s.rank:'Rest'}">
  <td><span class="standing">${fmt(s.rank)}</span></td>
  <th scope="row"><div class="skinRow">${portrait(s)}<div><span class="boardPlayer">${esc(s.title)}</span>
   <span class="miniRecord">${fmt(s.wins)} wins · ${fmt(s.eliminations)} elims</span></div></div></th>
  <td class="victories">${winRate(s)}</td><td>${fmt(s.matches)}</td><td>${fmt(s.wins)}</td>
  <td>${fmt(s.players)}</td><td>${avgPlace(s)}</td></tr>`).join(''):data.players.map(p=>{
   const you=p.username===userState.user?.username
   const rate=winRate(p),place=avgPlace(p)
   return `<tr class="place${p.rank<=3?p.rank:'Rest'}${you?' mine':''}">
    <td><span class="standing">${fmt(p.rank)}</span></td>
    <th scope="row"><a class="boardPlayer" href="${playerLink(p.username)}">${esc(p.username)}${you?'<b>You</b>':''}${icon('arrow')}</a>
    <span class="miniRecord">${fmt(p.matches)} ${p.matches===1?'match':'matches'} · ${rate} wins · Avg&nbsp;${place}</span></th>
    <td class="victories">${fmt(p.wins)}</td><td>${fmt(p.eliminations)}</td>
    <td>${fmt(p.matches)}</td><td>${rate}</td><td>${place}</td></tr>`
 }).join('')
 const headers=skins?['Rank','Skin','Win rate','Matches','Wins','Players','Avg. place']:
   ['Rank','Player',icon('crown')+' Wins','<span>Elim<span class="longLabel">ination</span>s</span>','Matches','Win rate','Avg. place']
 const plural=skins?'skins':'players'
 const table=rows?`<table aria-label="${skins?'Skin':'Player'} standings"><thead><tr>
 ${headers.map(h=>`<th scope="col">${h}</th>`).join('')}</tr></thead><tbody>${rows}</tbody></table>`:
 `<p class="boardEmpty">${search?`No ${plural} found.`:prev?`No more ${plural}.`:skins?'No skins match these filters.':'No matches yet.'}</p>`
 const pager=prev||next?`<div class="boardPages"><button data-page="${data.page-1}" ${prev?'':'disabled'}>Previous</button>
 ${rows?`<span>${data.page} of ${Math.ceil(data.total/data.size)}</span>`:''}
 <button data-page="${data.page+1}" ${next?'':'disabled'}>Next</button></div>`:''
 return table+pager
}

let refreshStandings=null
function bindLeaderboard(){
 const root=$('.leaderboard'), data=$('#boardData'), status=$('#boardStatus')
 const field=$('#boardSearch'), period=$('#boardPeriod'), modes=[...root.querySelectorAll('[data-mode]')]
 const minimum=$('#boardMin'), skins=!!minimum
 const group=skins?'skins':'players'
 let timer, request=0, page=1, last=''
 async function load(quiet=false){
   clearTimeout(timer)
   const current=++request
   const mode=modes.find(b=>b.getAttribute('aria-pressed')==='true').dataset.mode
   const q=field.value.trim()
   const params=new URLSearchParams()
   if(mode)params.set('mode',mode)
   if(period.value)params.set('period',period.value)
   const boardURL=view=>{
      const link=new URLSearchParams(params)
      if(view==='skins'){
        link.set('view','skins')
        if(minimum?.checked)link.set('min','5')
      }
      return '/leaderboard'+(link.size?'?'+link:'')
   }
   for(const link of root.querySelectorAll('[data-view]'))link.href=boardURL(link.dataset.view)
   const path=boardURL(group)
   if(minimum?.checked)params.set('min','5')
   if(here()==='leaderboard'&&location.pathname+location.search!==path)history.replaceState({},'',path)
   if(q)params.set('q',q)
   if(page>1)params.set('page',page)
   if(!quiet)data.setAttribute('aria-busy','true')
   try{
     const result=!skins&&q&&!/^[a-zA-Z0-9_]+$/.test(q)?{players:[],total:0,size:25,page:1}:
       await api((skins?'leaderboard/skins?':'leaderboard?')+params)
     if(!root.isConnected||current!==request)return
     if(page>1&&!result[group].length){
       page=Math.max(1,Math.ceil(result.total/result.size))
       return load()
     }
     const html=standings(result,q)
     if(html!==last){
       const focused=data.contains(document.activeElement)?document.activeElement.dataset.page:null
       last=data.innerHTML=html
       if(focused)data.querySelector('.boardPages button:not(:disabled)')?.focus({preventScroll:true})
     }
     status.textContent=`${result.total} ranked ${result.total===1?group.slice(0,-1):group}`
   }catch(e){
     if(!root.isConnected||current!==request)return
     if(quiet&&last){status.textContent='Couldn’t refresh standings.';return}
     last=''
     data.innerHTML='<div class="boardEmpty">Couldn’t load standings. <button class="textlink" data-page="'+page+'">Try again</button></div>'
   }finally{
     if(current===request)data.setAttribute('aria-busy','false')
   }
 }
 function reset(){page=1;tick=0;load()}
 modes.forEach(button=>button.addEventListener('click',()=>{
   modes.forEach(b=>b.setAttribute('aria-pressed',String(b===button)))
   reset()
 }))
 period.addEventListener('change',reset)
 minimum?.addEventListener('change',reset)
 field.addEventListener('input',()=>{
   ++request;tick=0;clearTimeout(timer)
   timer=setTimeout(reset,200)
 })
 data.addEventListener('click',e=>{
   const btn=e.target.closest('button[data-page]')
   if(!btn)return
   page=Number(btn.dataset.page)
   load().then(()=>{if(root.isConnected)root.querySelector('.boardBar').scrollIntoView({block:'nearest'})})
 })
 refreshStandings=()=>{if(root.isConnected&&data.getAttribute('aria-busy')!=='true')load(true)}
 load()
}

function profiles(){
 const p=userState.user, s=userState.stats
 const stat=(id,v,name)=>`<div>${icon(id)}<strong>${v}</strong><span>${name}</span></div>`
 const owned=s.owned??(userState.skins||[]).filter(x=>x.state==='ready'&&x.ownership==='kept').length
 return `<section class="inside wrap stats">
 <section class="profile panel">
 <div class="profileCover"></div><div class="name">${avatar(0)}<div><h1>${esc(p.username)}</h1><span>${owned} skin${owned===1?'':'s'} unlocked</span></div></div>
 ${s.matches?`<a class="btn quiet publicLink" href="${playerLink(p.username)}">${icon('globe')} Public profile ${icon('arrow')}</a>`:''}
 <a class="btn lime" href="/studio">${icon('wand')} Create a skin ${icon('arrow')}</a>
 <a class="btn outline" href="/link">Link game ${icon('arrow')}</a>
 <button class="textlink" data-action="download">${icon('save')} Download game</button>
 <button class="subtle disconnect" data-action="disconnect">Sign out all games</button>
 </section>
 <div class="overview">
 <section class="panel"><div class="formline"><h2>Player stats ${sparkle}</h2><small>All time</small></div>
 <div class="numbers">
 ${stat('crown',s.wins,'Wins')}${stat('bars',s.matches,'Matches')}${stat('target',s.eliminations,'Eliminations')}${stat('spark',s.averagePlace>0?'#'+Number(s.averagePlace.toFixed(1)):'—','Average place')}
 </div></section>
 <section class="panel history"><h2>Recent matches ${sparkle}</h2>
 ${s.history.length?`<table><thead><tr><th>Place</th><th>Mode</th><th>Elims</th><th>Played</th></tr></thead><tbody>
 ${s.history.map(r=>`<tr><td><strong class="rank ${r.rank===1?'victory':''}">#${r.rank}</strong></td><td>${r.mode==='solo'?'Solo':'Party'}</td><td>${r.eliminations}</td><td>${dateText(r.at)}</td></tr>`).join('')}
 </tbody></table>`:`<div class="empty"><img src="/assets/lobby.webp" alt="The in-game lobby" loading="lazy"><p>Your first match is still ahead. Link your account in the game to start tracking wins and eliminations.</p></div>`}</section></div>
 <section class="panel friends">
 <div id="social">${friends()}</div>
 <form id="addFriend">
 <label for="friend">Add a friend</label>
 <div class="inline"><input id="friend" name="username" minlength="3" maxlength="18" required placeholder="Enter username" autocapitalize="none" autocomplete="off" spellcheck="false"><button class="lime mini" aria-label="Send friend request">${icon('plus')}</button></div>
 ${baseError}
 </form>
 </section>
 </section>`
}
const socialButton=(kind,op,n,text,mode='',squad=0)=>`<button class="smallBtn" data-action="social" data-kind="${kind}" data-op="${op}" data-name="${esc(n)}" data-mode="${mode}" data-squad="${squad}">${text}</button>`
function partyBadge(f){
 const host=f.role==='host'
 if(!host&&f.role!=='moderator'){
   const label=f.observer?'Observer':'Player'
   const outline=f.observer?'M1 12Q12 -3 23 12Q12 27 1 12Z':'M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0'
   return `<svg class="partyBadge" role="img" aria-label="${label}" viewBox="0 0 24 24"><title>${label}</title><path d="${outline}" fill="none" stroke="currentColor" stroke-width="2"/><circle cx="12" cy="12" r="4" fill="currentColor"/></svg>`
 }
 const label=host?'Party host':'Moderator'
 const path=host?'M2 5l5 5 5-8 5 8 5-5-2 12H4zM5 19h14v2H5z':'M12 2l9 4v5q0 7-9 11Q3 18 3 11V6z'
 return `<svg class="partyBadge" role="img" aria-label="${label}" viewBox="0 0 24 24" fill="${host?'#ffc865':'#70eaff'}"><title>${label}</title><path d="${path}"/></svg>`
}
function partyMark(f){
 const n=Number(f.squad)||0, label=n?'Squad '+n:'No squad'
 const watching=f.observer&&(f.role==='host'||f.role==='moderator')?`<span class="watching">${partyBadge({observer:true})}</span>`:''
 return `<span class="partyMark">${partyBadge(f)}<span class="squadFrame" data-color="${(n-1)%7}" role="img" aria-label="${label}" title="${label}">${n?String(n).padStart(2,'0'):'–'}${playerIcon(f.username)}</span>${watching}</span>`
}
function partyMenu(id){
 const s=userState.social, f=s.party.find(p=>p.id===id)
 if(!f||f.id===s.user.id)return
 const relation=s.friends.find(p=>p.id===id)?.relation
 const button=(verb,title)=>socialButton('party',verb,f.username,title)
 const friend=relation==='friend'?'Friends':relation==='sent'?'Request sent':relation==='received'?
   socialButton('friends','accept',f.username,'Accept request'):socialButton('friends','add',f.username,'Add friend')
 const role=f.canPromote?button('promote','Make moderator'):f.canDemote?button('demote','Remove moderator'):''
 let move=''
 if(f.canMove){
   const playing=s.party.filter(p=>!p.observer), max=s.partyLimit-s.observerLimit
   const sizes=Array(max+1).fill(0)
   playing.forEach(p=>sizes[p.squad]++)
   const next=sizes.indexOf(0,1)
   if(!f.observer||playing.length<max){
     sizes.forEach((size,i)=>{
       if(!i||(!f.observer&&f.squad===i)||size>=s.squadLimit||(!size&&i!==next))return
       move+=socialButton('party','assign',f.username,size?'Squad '+i:'New squad','',i)
     })
   }
   if(f.observer||s.party.length-playing.length<s.observerLimit){
     sizes.forEach((size,i)=>{
       if(size&&!(i===f.squad&&(f.observer||size===1)))move+=socialButton('party','bench',f.username,'Watch squad '+i,'',i)
     })
   }
 }
 popup(`<h2 id="partyName">${esc(f.username)}${partyBadge(f)}</h2><p>${!f.squad?'No squad':(f.observer?'Watching squad ':'Squad ')+Number(f.squad)}</p>
   <div class="partyActions">${friend}
   ${move?`<details><summary>Move to squad</summary><div>${move}</div></details>`:''}
   ${role}${f.canKick?button('kick','Kick from party'):''}</div>`,'partyMenu','partyName')
}
function friends(){
 const s=userState.social
 const act=socialButton
 const people=s.friends.filter(f=>f.relation==='friend')
 const grants=s.permissions||{}
 const capacity=s.partyLimit||4
 const manage=grants.policy?act('party','policy','',s.teamPolicy==='managed'?'Open squads':'Lock squads',s.teamPolicy==='managed'?'open':'managed'):''
 const screening=grants.screening?act('party','screening','',s.screening?'Disable screening':'Allow screening',s.screening?'off':'on'):''
 const arrange=grants.arrange?['auto','shuffle','balance'].map((mode,i)=>act('party','arrange','',['Auto group','Shuffle','Balance skill'][i],mode)).join(''):''
 function member(f){
   const me=f.id===s.user.id
   const state=f.inMatch?'In match':f.ready?'Ready':s.queued?'Queued':f.available&&f.role!=='host'?'Not ready':'In lobby'
   const buttons=me?(f.inMatch?'':act('party','leave','','Leave')):
    `<button type="button" class="smallBtn partyMore" data-action="partyMenu" data-name="${esc(f.username)}" data-key="${esc(f.id)}" aria-haspopup="dialog" aria-label="Actions for ${esc(f.username)}">•••</button>`
   return row(f,state,buttons,partyMark(f))
 }
 const mine=s.party.find(f=>f.id===s.user.id)
 const volunteer=grants.autoSub&&mine?.observer?act('party','autosub','',mine.autoSub?'Auto sub on':'Auto sub off',mine.autoSub?'off':'on',mine.squad):''
 const ordered=s.party.slice().sort((a,b)=>(a.squad||Infinity)-(b.squad||Infinity))
 const row=(f,status,buttons,badge='')=>`<div class="friend">${badge||playerIcon(f.username)}<div><b>${esc(f.username)}</b><small class="${f.online?'online':''}">${status}</small></div><div class="links">${buttons}</div></div>`
 return `<h2>Friends <em>${people.length}</em></h2>
 ${s.invites.map(f=>row(f,'Party invite',act('party','accept',f.username,'Join')+act('party','decline',f.username,'Decline'))).join('')}
 ${s.party.length>1?`<h3>Your party · ${s.party.length}/${capacity}</h3><p>${s.teamPolicy==='managed'?'Squads locked':'Open squads'} · Start in game</p>
 ${s.party.some(p=>p.inMatch)?'':`<p class="subtle">${s.screening?'Screening on · Watch party rivals before a wipe next match.':'Watch squadmates until your squad is out.'}</p>`}
 ${manage||arrange||screening||volunteer?`<div class="teamTools">${volunteer}${manage}${arrange}${screening}</div>`:''}${ordered.map(member).join('')}`:''}
 ${s.friends.length?s.friends.map(f=>{
 const kind=f.relation, joined=s.party.some(x=>x.id===f.id)
 if(kind==='received')return row(f,'Friend request',act('friends','accept',f.username,'Accept')+act('friends','decline',f.username,'Decline'))
 if(kind==='sent')return row(f,'Request sent',act('friends','remove',f.username,'Cancel'))
 return row(f,f.online?'Online':'Offline',(!joined&&grants.invite?(f.invited?'<span class="subtle">Sent</span>':act('party','invite',f.username,'Invite')):'')+act('friends','remove',f.username,'Remove'))
 }).join(''):'<p class="subtle">Add friends by username to invite them to your party.</p>'}`
}
async function loadPlayer(page){
 if(!userState.user)return
 const all=[api('skins')]
 if(page==='stats') all.push(api('social'),api('stats'))
 const uid=userState.user.id, [data,social,stats]=await Promise.all(all)
 if(uid!==userState.user?.id)return
 userState.skins=data.skins;userState.queue=data.queue
 if(social)Object.assign(userState,{social,stats})
}
function show(){
 const page=here()
 document.body.dataset.page=page||'game'
 document.title='PromptKnight · '+(title[page]||'Win the match. Keep the skin.')
 nav()
 refreshStandings=null
 if(page==='leaderboard'){main.innerHTML=leaderboard();bindLeaderboard();return}
 if(page==='profile'){
   document.title='Player profile · PromptKnight'
   main.innerHTML='<section class="inside wrap publicPlayer"><p class="boardEmpty">Loading profile…</p></section>'
   openPlayer($('.publicPlayer',main),location.pathname.match(playerPath)[1])
   return
 }
 main.innerHTML=page==='login'||page==='signup'?authPage(page==='signup'):page==='stats'?profiles():page==='link'?linkPage():page==='studio'||page==='checkout'?studio():home()
}
function signOut(){
 Object.assign(userState,{user:null,social:null,skins:null,stats:null,joined:false,queue:null})
 resetDraft()
}
function resetDraft(){
 if(draft.preview)URL.revokeObjectURL(draft.preview)
 Object.assign(draft,{prompt:'',sample:0,preview:'',name:'',ref:'',lane:'free',key:''})
}
function go(href,replace=false){
 if(dialog.open)dialog.close()
 history[replace?'replaceState':'pushState']({},'',href)
 return route()
}
const returnToAdmin=()=>here()==='login' && new URLSearchParams(location.search).get('next')==='admin' && userState.user?.admin
async function route(){
 if(returnToAdmin()){location.replace('/admin');return}
 const count=++serial, page=here()
 if(!['signup','login'].includes(page))target=''
 if(['stats','checkout','link'].includes(page)&&!userState.user){
    target=pageURL();return go('/login',true)
 }
 if((page==='signup'||page==='login')&&userState.user)return go('/stats',true)
 if(page==='link'&&userState.link!==clipLink()){
   userState.link=clipLink();userState.joined=false
 }
 tick=0
 try{
    if(['stats','studio','checkout'].includes(page)){
        if(userState.user){
          await loadPlayer(page)
          // A redirect identifies the order only. The API checks Stripe independently.
          const order=currentJob(), params=new URLSearchParams(location.search)
          if(count===serial && page==='checkout' && !params.has('cancel') &&
             order?.state==='checkout' && order.id===params.get('skin') && !order.processing){
             try{ await api('skins/'+order.id+'/checkout',{});await loadPlayer(page) }
             catch{ /* The signed webhook and polling can finish this order. */ }
          }
        }
        else userState.queue=await api('queue')
    }
    if(count!==serial)return
    show()
    window.scrollTo(0,0)
    main.focus({preventScroll:true})
 } catch(e){
    if(count!==serial)return
    if(e.code===401){signOut();return route()}
    nav()
    main.innerHTML=`<div class="inside wrap"><div class="panel job"><h2>Connection interrupted</h2><p>${esc(e.message)}</p><button data-action="retry" class="btn lime">Try again</button></div></div>`
 }
}
function updateFields(){
 const order=$('#order')
 if(!order)return
 $('#lanes').innerHTML=lanes()
 $('#terms').textContent=terms()
 order.innerHTML=priceButton()+' '+icon('arrow')
}
function refocusView(){
 if($('#showcase'))$('#showcase').innerHTML=showcase()
 if($('#fileView'))$('#fileView').innerHTML=fieldImage()
}
function sample(i){
 const [,name,prompt]=samples[i]
 draft.sample=i;draft.key=''
 if(!currentJob()){
   Object.assign(draft,{prompt})
   const bar=$('#promptbar input'),field=$('#prompt')
   if(bar){ bar.value=prompt;bar.focus();bar.select() }
   if(field){ field.value=prompt;$('#letters').textContent=prompt.length+'/240' }
 }
 refocusView()
 document.querySelectorAll('.example').forEach(e=>e.setAttribute('aria-pressed',String(Number(e.dataset.n)===i)))
}
function goStripe(v){
 if(!v.url)return route()
 const link=new URL(v.url)
 if(link.origin!=='https://checkout.stripe.com'||link.username||link.password)throw Error('Couldn’t verify the payment page.')
 location.assign(link.href)
}
async function progress(){
 const page=here()
 if(page==='leaderboard'){
   if(!document.hidden&&!dialog.open&&++tick>=30){tick=0;refreshStandings?.()}
   return
 }
 if(!userState.user||!['studio','stats','checkout'].includes(page)||pollBusy||task||document.hidden||dialog.open)return
 if(++tick<(currentJob()?4:12))return
 tick=0
 const token=serial, last=currentJob(),before=userState.stats?.matches
 const gallery=$('#archive'),previous=gallery&&archive()
 pollBusy=true
 try{
   await loadPlayer(page)
   if(token!==serial||task)return
   if(page==='stats'){
     if($('#social'))$('#social').innerHTML=friends()
     if(before!==userState.stats.matches&&!$('#friend')?.value)show()
   }else{
     const next=currentJob()
     if(next?.id!==last?.id||next?.state!==last?.state||next?.processing!==last?.processing){
        if(last&&userState.skins.find(j=>j.id===last.id)?.state==='ready')notify('Your new skin is ready.')
        show()
     }else{
       // A retry can go from failed to ready between two polls, or while
       // another request is active. Leave the draft and focus intact.
       if(gallery?.isConnected){
         const updated=archive()
         if(updated!==previous)gallery.innerHTML=updated
       }
       if(next&&$('#studioLeft')){
         $('#studioLeft').innerHTML=jobDetail(next)
         if(next.preview!==last.preview||next.art!==last.art||next.step!==last.step)refocusView()
       }else if(!$('#lanes')?.contains(document.activeElement))updateFields()
     }
   }
 }catch(e){if(e.code===401){signOut();route()}}
 finally{pollBusy=false}
}


// Keep format checks local. Only a valid form submission reaches registration.
function signupIssue(input){
 const value=input.value
 switch(input.name){
   case 'username':
     if(!value)return 'Choose a username.'
     if(/\s/.test(value))return 'No spaces allowed.'
     if(/[^a-zA-Z0-9_]/.test(value))return 'Use A–Z, a–z, 0–9 or _'
     if(value.length<3)return 'Use at least 3 characters.'
     if(value.length>18)return 'Use at most 18 characters.'
     break
   case 'email':
     if(!value)return 'Enter your email.'
     if(new TextEncoder().encode(value).length>254)return 'Email is too long.'
     if(input.validity.typeMismatch || !/^[^@]+@[^@]+\.[^@]+$/.test(value) || /^\.|\.\.|\.@/.test(value))
       return 'Use name@example.com.'
     break
   case 'password':
     if(value.length>256 || new TextEncoder().encode(value).length>256)return 'Too long. Limit is 256 bytes.'
     if([...value].length<6)return 'Use at least 6 characters.'
     break
 }
 return ''
}
function checkSignup(input){
 const issue=signupIssue(input)
 const hint=document.getElementById(input.name+'Hint')
 if(hint.textContent!==issue)hint.textContent=issue
 input.setCustomValidity(issue)
 if(issue)input.setAttribute('aria-invalid','true')
 else input.removeAttribute('aria-invalid')
 input.closest('.field').classList.toggle('invalid',!!issue)
 return !issue
}
function editSignup(e){
 const input=e.target
 if(e.isComposing || input.form?.id!=='authForm' || !input.form.noValidate || !input.matches('input'))return
 $('.error',input.form).hidden=true
 checkSignup(input)
}
document.addEventListener('input',editSignup)
document.addEventListener('change',editSignup)
document.addEventListener('compositionend',editSignup)

document.addEventListener('input',e=>{
 const el=e.target
 if(el.name==='prompt'){
   draft.prompt=el.value;draft.key=''
   if($('#letters'))$('#letters').textContent=draft.prompt.length+'/240'
 }
})
document.addEventListener('change',async e=>{
 const el=e.target
 if(el.name==='lane'){ draft.lane=el.value;draft.key='';updateFields() }
 if(el.id!=='ref')return
 const f=el.files[0]
 if(!f)return
 const view=$('#order')
 view.disabled=true
 const order=serial
 try{
   if(!['image/jpeg','image/png','image/webp'].includes(f.type)||f.size>6*1024**2)throw Error('Choose a JPG, PNG or WebP file under 6 MB.')
   const src=await new Promise((ok,fail)=>{
      const reader=new FileReader()
      reader.onerror=()=>fail(Error('Couldn’t read this image.'))
      reader.onload=()=>ok(reader.result)
      reader.readAsDataURL(f)
   })
   if(order!==serial)return
   if(draft.preview)URL.revokeObjectURL(draft.preview)
   Object.assign(draft,{preview:URL.createObjectURL(f),name:f.name,ref:src.split(',')[1],key:''})
   refocusView()
 }catch(error){ el.value='';problem(error,el.form) }
 finally{view.disabled=false}
})
async function submit(form){
 const fd=new FormData(form), fields=Object.fromEntries(fd)
 if(form.id==='promptbar'){
   draft.prompt=fields.prompt.trim()
   draft.key=''
   return go('/studio')
 }
 if(form.id==='authForm'){
   const res=await api(here()==='login'?'login':'register',fields)
   userState.user=res
   if(returnToAdmin()){location.replace('/admin');return}
   const dest=target||((draft.prompt||draft.ref)?'/studio':'/stats')
   target=''
   return go(dest,true)
 }
 if(form.id==='pair'){
    await api('link/allow',fields)
    userState.joined=true
    show()
 }else if(form.id==='addFriend'){
    await socialAction('friends','add',fields.username.trim())
    form.reset()
 }else if(form.id==='forge'){
    if(!draft.ref&&draft.prompt.trim().length<3)throw Error('Tell us about your character or attach a reference image.')
    if(!userState.user){target='/studio';return go('/signup')}
    draft.key ||= crypto.randomUUID().replaceAll('-','')
    let data
    try{
       data=await api('skins',{request:draft.key,prompt:draft.prompt,lane:draft.lane,reference:draft.ref,offer:form.querySelector('input[name=lane]:checked')?.dataset.offer||''})
    }catch(e){
       if(e.code===503||e.code===409||!e.code){
          try{
             await loadPlayer('studio')
             if(currentJob()){resetDraft();show();return}
             updateFields()
          }catch{}
       }
       throw e
    }
    resetDraft()
    if(data.url)return goStripe(data)
    await route()
    notify('Your request is in the queue.')
 }
}
async function socialAction(kind,action,username,mode,squad){
 await api(kind,{action,username,...(mode?{mode}:{}),...(Number(squad)?{squad:Number(squad)}:{})})
 userState.social=await api('social')
 if($('#social'))$('#social').innerHTML=friends()
 const notices={screening:'Screening updated. Ready checks cleared.',promote:'Moderator appointed.',demote:'Moderator removed.',kick:'Member removed from party.',assign:'Squad changed.',bench:'Moved to observers.',add:'Friend request sent.',invite:'Party invitation sent.',remove:'Removed.',leave:'You left the party.',accept:'Accepted.'}
 if(notices[action])notify(notices[action])
}
async function action(el){
 const {action:op,n,key,name,kind,op:verb}=el.dataset
 if(op==='close'){dialog.close();return}
 if(op==='retry')return route()
 if(op==='download')return download()
 if(op==='privacy')return privacy()
 if(op==='sample')return sample(Number(n))
 if(op==='clearImage'){
    URL.revokeObjectURL(draft.preview);Object.assign(draft,{preview:'',ref:'',name:'',key:''})
    $('#ref').value=''
    refocusView()
 }
 if(op==='logout'){
   await api('logout',{})
   const path=here()==='link'?pageURL():'/'
   signOut()
   return go(path,true)
 }
 if(op==='disconnect')return popup(`<h2>Sign out your games?</h2><p>All linked games will need a fresh code. This browser stays signed in.</p><button class="btn lime" data-action="disconnectAll">Sign out all games</button>`)
 if(op==='disconnectAll'){await api('game/signout',{});dialog.close();notify('Linked games signed out.')}
 if(op==='cricket'){
   resetDraft()
   Object.assign(draft,{prompt:'An emerald field cricket with six jointed legs, springy hind legs, long black-tipped antennae, glossy eyes, a red silk neckerchief, folded teal wings and brass shell trim.'})
   return go('/studio')
 }
 if(op==='reuse'){
   const j=userState.skins.find(j=>j.id===key)
   if(currentJob()){notify('Finish your current skin before starting another.');return}
   resetDraft();Object.assign(draft,{prompt:j.prompt});show()
   $('#prompt').focus()
 }
 if(op==='checkout')return goStripe(await api('skins/'+key+'/checkout',{}))
 if(op==='cancelJob')return popup(`<h2>Cancel this request?</h2><p>${currentJob()?.state==='working'?'The studio will stop creating this skin. You’ll lose the work so far.':'You’ll give up your place.'} Any reference will be removed from the queue.</p><button data-action="confirmCancel" data-key="${key}" class="btn lime">Cancel request</button>`)
 if(op==='confirmCancel'){ await api('skins/'+key+'/cancel',{});return go('/studio',true) }
 if(op==='partyMenu')return partyMenu(key)
 if(op==='social'){
    if(['kick','remove'].includes(verb)){
       popup(`<h2>Remove ${esc(name)}?</h2><p>${kind==='party'?'They will leave your party.':'This removes your friend connection or pending request.'}</p><button data-action="confirmed" data-kind="${kind}" data-op="${verb}" data-name="${esc(name)}" class="btn lime">Remove</button>`)
       return
    }
    const inDialog=dialog.contains(el)
    await socialAction(kind,verb,name,el.dataset.mode,el.dataset.squad)
    if(inDialog&&dialog.contains(el))dialog.close()
 }
 if(op==='confirmed'){await socialAction(kind,verb,name);dialog.close()}
}
async function run(el,cb,form){
 if(task)return
 const btn=el||$('button[type=submit]',form)
 if(btn?.disabled)return
 task=true
 if(btn)btn.disabled=true
 const label=form&&$('.error',form)
 if(label)label.hidden=true
 try{await cb()}
 catch(e){
    if(e.code===401&&userState.user){signOut();await route()}
    else if(dialog.open){
       let err=$('.error',dialog)
       if(!err){dialog.insertAdjacentHTML('beforeend',baseError);err=$('.error',dialog)}
       err.hidden=false;err.textContent=e.message
    }
    else problem(e,form)
 }finally{task=false;if(btn)btn.disabled=false}
}
document.addEventListener('submit',e=>{
 e.preventDefault()
 const form=e.target
 if(form.id==='authForm' && form.noValidate){
    $('.error',form).hidden=true
    const invalid=[...form.querySelectorAll('input')].filter(input=>!checkSignup(input))
    if(invalid.length){invalid[0].focus();return}
 }
 run(e.submitter,()=>submit(form),form)
})
document.addEventListener('click',e=>{
 const a=e.target.closest('a[href]')
 if(a && a.origin===location.origin && (a.pathname==='/'||title[a.pathname.slice(1)]||playerPath.test(a.pathname)) && !a.hasAttribute('download') && !a.getAttribute('href').startsWith('#') && !e.metaKey&&!e.ctrlKey&&!e.shiftKey&&e.button===0){
   e.preventDefault()
   if(!task)go(a.pathname+a.search+a.hash)
   return
 }
 const el=e.target.closest('button[data-action]')
 // Keep the trigger enabled so native dialog dismissal restores keyboard focus.
 if(el?.dataset.action==='queueInfo'){if(!task)queueInfo();return}
 if(el){e.preventDefault();run(el,()=>action(el))}
})
dialog.addEventListener('click',e=>{
 if(e.target!==dialog)return
 const box=dialog.getBoundingClientRect()
 if(e.clientX<box.left||e.clientX>box.right||e.clientY<box.top||e.clientY>box.bottom)dialog.close()
})
window.addEventListener('popstate',()=>{if(dialog.open)dialog.close();route()})
window.addEventListener('pageshow',e=>{if(e.persisted)location.reload()})
async function boot(){
 const stay=serial
 if(!here())show()
 try{userState.user=await api('me')}catch(e){if(e.code!==401)notify(e.message)}
 if(stay===serial){
    if(!here())nav()
    else await route()
 }else if(userState.user)await route()
 setInterval(progress,1000)
}
boot()

