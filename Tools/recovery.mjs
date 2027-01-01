// node Tools/recovery.mjs > recovery.csv
// Each policy gets the same missing HP and interruption time. One full slot,
// no restock, 12s horizon. Model a continuous commitment until full or interrupted.
import assert from 'node:assert/strict';
const profiles=[
    ['fruit pair',2,25,0,.28],
    ['current pair',2,55,2.05,0],
    ['single dose',1,55,2.05,0],
    ['small pair',2,40,2.05,0],
    ['slower pair',2,55,3.25,0],
    ['full at 4',1,100,4,0],
    ['full at 6',1,100,6,0],
    ['full pair at 6',2,100,6,0],
    ['full at 8',1,100,8,0],
    ['gradual full',1,100,6,0,true],
];
function apply([,count,gain,seconds,gap,gradual],missing,until,bag=null){
    let recovered=0,time=0;
    for(let i=0,stock=bag?bag.left:count;i<stock && recovered<missing;i++){
        const start=time+(i?gap:0);
        if(start>until)break;
        time=Math.min(start+seconds,until);
        if(bag && (gradual || time>=start+seconds))bag.left--;
        if(gradual){
            // Five pulses at 1.2s intervals, stop once the meter is full.
            const pulses=Math.ceil((missing-recovered)/20);
            time=Math.min(time,start+1.2*pulses);
            recovered+=20*Math.floor((time-start+1e-9)/1.2);
        }else if(time>=start+seconds)recovered+=gain;
        else break;
    }
    return [Math.min(recovered,missing),time];
}
assert.deepEqual(apply(profiles[1],80,2.05),[55,2.05]);
assert.equal(apply(profiles[1],80,4.1)[0],80);
assert.equal(apply(profiles[6],80,5.99)[0],0);
assert.equal(apply(profiles[9],80,2.4)[0],40);
assert.equal(apply(profiles[0],80,.1)[0],25);
let seed=8179;
const random=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)+.5)/4294967296;
const N=100000;
const twice=process.argv.includes('--twice');
if(twice){
    console.log('meanSafeSeconds,profile,hpTwoBreaks,fullBothPct,noGainBothPct,committedSeconds');
    for(const mean of [2.5,6,12]){
        const times=Array.from({length:N},()=>[0,1].map(()=>Math.min(12,-mean*Math.log(random()))));
        for(const profile of profiles){
            let hp=0,both=0,zero=0,duration=0;
            for(const [a,b] of times){
                const bag={left:profile[1]};
                const [first,x]=apply(profile,80,a,bag);
                const [second,y]=apply(profile,80,b,bag);
                assert(bag.left>=0);
                hp+=first+second;
                both+=first+second===160;
                zero+=first+second===0;
                duration+=x+y;
            }
            console.log([mean,profile[0],...[hp,both*100,zero*100,duration].map(x=>(x/N).toFixed(2))].join(','));
        }
    }
}else{
console.log('meanSafeSeconds,missingHP,profile,hp,fullPct,zeroPct,committedSeconds');
for(const mean of [2.5,6,12]){
    const limits=Array.from({length:N},()=>Math.min(12,-mean*Math.log(random())));
    for(const deficit of [80,45,20])
        for(const profile of profiles){
            let hp=0,full=0,zero=0,duration=0;
            for(const limit of limits){
                const [gain,seconds]=apply(profile,deficit,limit);
                hp+=gain;full+=gain===deficit;zero+=gain===0;duration+=seconds;
            }
            console.log([mean,deficit,profile[0],...[hp,100*full,100*zero,duration].map(x=>(x/N).toFixed(2))].join(','));
        }
}
}
