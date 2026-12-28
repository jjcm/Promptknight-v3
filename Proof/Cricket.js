'use strict';
(() => {
  const base = 'Validation/Timing/';
  const shots = [['Idle',114],['Sprint',129],['Hammer slide',144],['Wall pull',144],
    ['Hammer swing',108],['Rifle aim',121],['SMG reload',87],['Glide',135],['Steering',210],['Victory',228]];
  const angles = [['Front',180],['Side',180],['Above',180]];
  const guns = ['Pistol','SMG','Rifle','Shotgun','Sniper'].map(gun => [gun,180]);
  const studies = {
    cricket: {
      name:'Flicker Fiddle', label:'Rapid queue · Native 480p', heading:'Flicker Fiddle',
      file:'Cricket/Runtime.mp4', data:'Cricket/Comparison.json',
      copy:'Follow the front and rear feet on one side. They plant together while the middle foot takes its turn on the other side.',
      stats:[['Moving skeleton','22 bones'],['Animations','51'],['42 videos in parallel','7.72 s']],
      note:'TRELLIS.2 built the body. Sabin solved the motion from 832 × 480 footage at 24 fps. The videos cost about $5.43, plus $0.13 for an unused hammer retake. The timer covers filming only.'
    },
    weapons: {
      name:'Weapons', label:'Flicker Fiddle · Motion Lab', heading:'A mount for every gun',
      file:'Cricket/Weapons.mp4', data:'Cricket/Weapons.json', cuts:guns,
      copy:'A hinged mount on the shell leaves all six legs free. Check the reload on the left, the running carry at the top right and the recoil under it.',
      stats:[['Gun classes','5'],['Gameplay tracks','15'],['Unreal views','3 per gun']],
      note:'Each panel spans three seconds. Neither cricket overlapped a gun in 6,504 stored poses. The closest measured gap was 2.78 cm on Chirp Brass. Live blending can change the gap.'
    },
    sprint: {
      name:'Sprint timing', label:'Same footage · Two tracker fits', heading:'One stride at ⅕ speed',
      file:'Cricket/Stride.mp4', data:'Cricket/Stride.json', cuts:angles,
      copy:'Compare the two middle legs across each row. The revised cut lines up the plants of all six feet before the sprint loops.',
      stats:[['Joint gap, first cut¹','14.78 cm'],['Joint gap, revised¹','1.97 cm'],['Largest gap, revised','4.02 cm']],
      note:'¹ The 95th percentile of the distance between corresponding joints across two independent fits. This measures repeatability. True joint positions are unknown.'
    },
    fit: {
      name:'Training', label:'Same sculpt · Same 42 videos', heading:'Five passes or three?',
      file:'Cricket/Training.mp4', data:'Cricket/Training.json',
      copy:'Look at the pink front leg in the source camera. At the top of the jump the shorter fit lifts it almost as high as the blue leg.',
      stats:[['95% of joint gaps','≤ 1.65 cm'],['Largest gap, victory','32.05 cm'],['Short fit training','110 s']],
      note:'The left side is in the game. The right side uses a shorter training schedule with fixed position embeddings. The clips use identical camera paths.'
    },
    antennae: {
      name:'Antennae & scarf', label:'Free queue · Mesh repair', heading:'Keeping the tips attached',
      file:'Cricket/Antennae.mp4', data:'Cricket/Antennae.json',
      copy:'Check the silhouette above the head, then step through the wall pull. The antennae now follow the head and the scarf sits against the neck.',
      stats:[['Detached pieces','10'],['Scarf gap before','6.24 cm'],['Scarf gap after','1.6 mm']],
      note:'The same blue cricket, camera and 51 animations appear on both sides. The repair adds 2,296 triangles to the mesh.'
    },
    blue: {
      name:'Chirp Brass', label:'Free queue · Image reference', heading:'Chirp Brass',
      file:'Cricket/Chirp.mp4', data:'Cricket/Antennae.json',
      copy:'A second cricket grew from a reference image on Sabin. Look for the blue shell, brass edging and the bend of the antennae during the glide.',
      stats:[['Leg pairs','3'],['Animations','51'],['Queue job time','40m 34s']],
      note:'Sabin generated this footage locally. The time includes a second sculpt and camera retake. This run tests the free workflow, so the pose timings differ from Flicker Fiddle.'
    },
    puffer: {
      name:'Pufferfish A/B', label:'Rapid queue · Native 768p and 480p', heading:'Spike Cap',
      file:'NativeDraft/Runtime.mp4', data:'NativeDraft/Comparison.json',
      copy:'Watch the fins, weapon and eyelids. Both batches used the same rig, reference plates and seeds. The video model performed each action twice.',
      stats:[['768p median fit error','2.26 px'],['480p median fit error','2.19 px'],['Saved on 42 takes','$3.26']],
      note:'The tracker used a common 1024 × 576 image grid. A lower fit error alone cannot tell us which motion looks better. Compare the two takes at quarter speed.'
    }
  };
  const el = id => document.getElementById(id);
  const video = el('reel'), seek = el('seek'), cover = el('cover');
  const fps = 60;
  let key, timeline, frame = 0, ready = false, playing = false, raf, oldChapter, buttons;
  function button(text, handler) {
    const b = document.createElement('button');
    b.textContent = text;
    b.addEventListener('click', handler);
    return b;
  }
  const films = new Map();
  for (const [slug, study] of Object.entries(studies)) {
    const b = button(study.name, () => {
      if (slug === key) return;
      history.replaceState(null, '', '#' + slug);
      select(slug);
    });
    films.set(slug, b);
    el('films').append(b);
  }
  function show(value) {
    frame = Math.max(0, Math.min(+seek.max, value));
    seek.value = frame;
    const text = (frame+1) + ' / ' + (+seek.max+1);
    el('time').textContent = text;
    seek.setAttribute('aria-valuetext', 'Frame ' + text);
    el('prev').disabled = !frame;
    el('next').disabled = frame === +seek.max;
    const idx = timeline.findIndex(cut => frame < cut.end);
    if (oldChapter !== idx) {
      oldChapter = idx;
      buttons.forEach((b,i) => b.setAttribute('aria-pressed', i === idx));
    }
  }
  function position() {
    if (ready) video.currentTime = (frame + .05) / fps;
  }
  function tick() {
    if (video.paused || !ready) return;
    if (!video.seeking) show(Math.floor(video.currentTime * fps + .0001));
    raf = requestAnimationFrame(tick);
  }
  function jump(value, stop = true) {
    if (stop) {
      playing = false;
      video.pause();
    }
    cover.hidden = true;
    show(value);
    position();
  }
  function failure() {
    if (!video.error) return;
    playing = false;
    cover.hidden = true;
    el('context').textContent = 'This browser could not load the movie. Open the video directly using the link below.';
  }
  function play() {
    playing = true;
    if (!ready) return;
    if (frame >= +seek.max) jump(0, false);
    cover.hidden = true;
    video.play().catch(err => {
      if (err.name === 'AbortError') return;
      playing = false;
      cover.hidden = false;
      failure();
    });
  }
  function toggle() {
    if (!playing) return play();
    playing = false;
    video.pause();
  }
  function select(slug) {
    const s = studies[slug];
    const sync = key && !studies[key].cuts && !s.cuts;
    const keep = sync ? frame : 0;
    const resume = playing;
    ready = false;
    video.pause();
    playing = resume;
    key = slug;
    for (const [name,b] of films) b.setAttribute('aria-pressed', name === key);
    for (const field of ['label','copy']) el(field).textContent = s[field];
    el('title').textContent = s.heading;
    el('context').textContent = s.note;
    el('file').href = base + s.file;
    el('data').href = base + s.data;
    el('gaps').hidden = key !== 'weapons';
    el('source').hidden = key !== 'fit';
    if (key === 'fit' && !el('sample').hasAttribute('src')) {
      const source=el('sample');
      source.onloadedmetadata = () => {source.currentTime = 39.05 / 24;};
      source.src=base+'Cricket/VictorySource.mp4';
      source.preload='auto';
      source.load();
    }
    el('stats').replaceChildren(...s.stats.map(([caption,value]) => {
      const stat = document.createElement('div');
      stat.className = 'stat';
      stat.append(document.createElement('span'), document.createElement('b'));
      stat.firstChild.textContent = caption;
      stat.lastChild.textContent = value;
      return stat;
    }));
    let end = 0;
    timeline = (s.cuts || shots).map(([name,length]) => {
      end += length;
      return {name, start:end-length, end};
    });
    seek.max = end - 1;
    buttons = timeline.map(c => button(c.name, () => jump(c.start, false)));
    el('chapters').replaceChildren(...buttons);
    oldChapter = -1;
    show(keep);
    cover.hidden = !!keep || playing;
    video.setAttribute('aria-label', s.heading + ' in Unreal Engine');
    video.src = base + s.file;
    video.load();
  }
  el('match').onclick = () => {
    jump(1279);
    video.scrollIntoView({block:'center'});
  };
  const loadHash = () => {
    const id = location.hash.slice(1);
    select(id === 'jump' ? 'fit' : films.has(id) ? id : 'cricket');
    if (id === 'jump') jump(1279);
  };
  video.addEventListener('loadedmetadata', () => {
    ready = true;
    video.playbackRate = Number(el('rate').value);
    position();
    if (playing) play();
  });
  video.addEventListener('play', () => {
    playing = true;
    el('toggle').textContent = 'Pause';
    cancelAnimationFrame(raf);
    tick();
  });
  video.addEventListener('pause', () => {
    cancelAnimationFrame(raf);
    el('toggle').textContent = 'Play';
    if (ready && video.paused && !video.seeking) show(Math.floor(video.currentTime*fps + .0001));
  });
  video.addEventListener('ended', () => {playing = false; show(+seek.max);});
  video.addEventListener('error', failure);
  el('rate').onchange = () => video.playbackRate = Number(el('rate').value);
  cover.onclick = el('toggle').onclick = video.onclick = toggle;
  seek.oninput = () => jump(+seek.value);
  el('next').onclick = () => jump(frame+1);
  el('prev').onclick = () => jump(frame-1);
  addEventListener('keydown', e => {
    if (e.altKey || e.metaKey || e.ctrlKey || e.target.matches('input,select')) return;
    if (e.code === 'Space' && !e.target.matches('button')) toggle();
    else if (e.key === 'ArrowLeft') jump(frame-1);
    else if (e.key === 'ArrowRight') jump(frame+1);
    else return;
    e.preventDefault();
  });
  addEventListener('hashchange', loadHash);
  loadHash();

  const count = el('count'), extra = el('extra');
  const money = n => '$' + (Math.round((n + 1e-8)*100)/100).toFixed(2);
  function estimate() {
    extra.max = 60 - Number(count.value);
    const total = Number(count.value) + Number(extra.value);
    el('countLabel').value = count.value;
    el('extraLabel').value = extra.value;
    const low = total*5.17*.025, high = total*5.17*.04;
    el('price480').textContent = el('dollars').textContent = money(low);
    el('price768').textContent = money(high);
    el('bar480').style.width = (total/60*62.5) + '%';
    el('bar768').style.width = (total/60*100) + '%';
    el('remaining').textContent = low > 2 ?
      'Video alone exceeds the $2 price by ' + money(low-2) + '.' :
      money(2-low) + ' remains from $2 for all other costs.';
    el('explain').textContent = 'A batch of ' + total + (total === 1 ? ' take saves ' : ' takes saves ') +
      money(high-low) + ' at 480p. ' + (+count.value === 42 ?
      'Add one extra take to match the green cricket trial.' :
      'This is a cost estimate. The green cricket used 42 planned takes.');
  }
  count.oninput = extra.oninput = estimate;
  el('reset').onclick = () => {count.value = 42; extra.value = 0; estimate();};
  estimate();
})();
