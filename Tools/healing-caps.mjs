// Run from game root with node Tools/healing-caps.mjs > healing-caps.csv
import assert from 'node:assert/strict';

const trials=50000;
let seed=1324;
const roll=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
const pick=n=>Math.floor(roll()*n);

// At most one stack of each family. A mixed fruit stack has six units of space.
// A green fruit costs 6/greenCap and a blue fruit costs 6/blueCap.
function pack(bottles,fruit,[nectarCap,greenCap,blueCap]){
    let space=6,green=0,blue=0;
    for(const shield of fruit){
        const cost=6/(shield?blueCap:greenCap);
        if(cost>space)continue;
        space-=cost;
        if(shield)blue++;
        else green++;
    }
    assert(green+blue<=3);
    return [Math.min(bottles,nectarCap),green,blue];
}

// Reserve one bottle stack, then take fruit in encounter order. A second
// effect needs a second fruit slot. Keep the live three-fruit hard cap.
function separate(bottles,fruit,cap,fruitSlots){
    const count=[Math.min(cap,bottles),0,0];
    for(const blue of fruit){
        const i=blue?2:1;
        if(count[1]+count[2]>=3)break;
        if(count[i]<2 && (fruitSlots===2 || !count[3-i]))count[i]++;
    }
    return count;
}
assert.deepEqual(separate(3,[false,true,false],2,1),[2,2,0]);
assert.deepEqual(separate(3,[true,false,true],1,1),[1,0,2]);
assert.deepEqual(separate(3,[true,false,true,false],2,2),[2,1,2]);

// Greedy presses in slot order. Check the intended meter before looking at
// positions. No knowledge of future fights or time to rearrange mid-break.
function recover([n,g,b],windows,fruitFirst,fallback){
    let health=0,shield=0,blocked=0;
    for(let [hp,sp,time] of windows){
        while(time>=28){
            if(hp && g && (fruitFirst || !n)){
                const amount=Math.min(hp,25);
                health+=amount;
                hp-=amount;
                g--;
                time-=28;
            }else if(hp && n){
                if(time<205){
                    if(g)blocked++;
                    break;
                }
                const amount=Math.min(hp,55);
                health+=amount;
                hp-=amount;
                n--;
                time-=205;
            }else if((!hp || fallback) && sp && b){
                const amount=Math.min(sp,25);
                shield+=amount;
                sp-=amount;
                b--;
                time-=28;
            }else break;
        }
    }
    return [health,shield,blocked];
}

assert.deepEqual(pack(3,[false,true,false],[1,3,2]),[1,1,1]);
assert.deepEqual(pack(3,[false,false,true,false],[1,3,2]),[1,3,0]);
assert.deepEqual(pack(3,[true,true,true],[2,3,2]),[2,0,2]);
assert.deepEqual(recover([1,1,1],[[25,50,100]],true,false),[25,25,0]);
assert.deepEqual(recover([1,1,1],[[25,50,100]],false,false),[0,0,1]);
assert.deepEqual(recover([1,0,1],[[0,15,28],[55,0,205]],false,false),[55,15,0]);
assert.deepEqual(recover([0,0,1],[[1,25,100]],true,false),[0,0,0]);
assert.deepEqual(recover([0,0,1],[[1,25,100]],true,true),[0,25,0]);

const caps=[[2,2,2],[1,2,2],[1,3,2],[1,2,3],[1,3,3],[2,3,2],[2,2,3],[2,3,3]];
for(const bottleCap of [1,2])
    for(const fruitSlots of [1,2])caps.push([bottleCap,2,2,fruitSlots]);
const average=(sum,count)=> (sum/count).toFixed(2);
console.log('chests,caps,first,shieldRule,meanSlots,stock,hp,shield,total,pairedDelta,paired95HalfWidth,blockedBreakPct,oneSecondFirstBreak');
for(const chests of [6,12,24]){
    const rows=[];
    for(const limits of caps)
        for(const fruitFirst of [true,false])
            for(const fallback of [false,true])
                rows.push({limits,fruitFirst,fallback,slots:0,stock:0,hp:0,sp:0,delta:0,sq:0,blocked:0,fast:0});
    let shortCount=0;
    for(let trial=0;trial<trials;trial++){
        const fruit=[];
        let bottles=0;
        for(let i=0;i<chests;i++){
            if(roll()<.78/3)bottles++;
            if(roll()<.25)fruit.push(roll()<.5);
        }
        const windows=Array.from({length:3},()=>[roll()<1/3?0:10+pick(81),pick(101),[100,250,500][pick(3)]]);
        const short=windows[0][2]===100;
        if(short)shortCount++;
        const controls=[];
        for(const row of rows){
            const {limits,fruitFirst,fallback}=row;
            const bag=limits[3]?separate(bottles,fruit,limits[0],limits[3]):pack(bottles,fruit,limits);
            const [n,g,b]=bag;
            row.slots+=Number(n>0)+(limits[3]?Number(g>0)+Number(b>0):Number(g+b>0));
            row.stock+=55*n+25*(g+b);
            const [hp,sp,blocked]=recover(bag,windows,fruitFirst,fallback);
            row.hp+=hp;
            row.sp+=sp;
            row.blocked+=blocked;
            const id=2*Number(fruitFirst)+Number(fallback);
            if(limits===caps[0])controls[id]=hp+sp;
            const delta=hp+sp-controls[id];
            row.delta+=delta;
            row.sq+=delta*delta;
            assert(hp+sp<=55*n+25*(g+b));
            if(short){
                const [h,s]=recover(bag,[windows[0]],fruitFirst,fallback);
                row.fast+=h+s;
            }
        }
    }
    for(const r of rows){
        const width=1.96*Math.sqrt(Math.max(0,r.sq-r.delta*r.delta/trials)/(trials*(trials-1)));
        console.log([chests,r.limits[3]?'split-'+r.limits[0]+'b-'+r.limits[3]+'f':r.limits.join('/'),r.fruitFirst?'fruit':'nectar',r.fallback?'fallback':'fullHP',
            ...[r.slots,r.stock,r.hp,r.sp,r.hp+r.sp,r.delta].map(x=>average(x,trials)),
            width.toFixed(2),average(100*r.blocked,3*trials),average(r.fast,shortCount)].join(','));
    }
}
