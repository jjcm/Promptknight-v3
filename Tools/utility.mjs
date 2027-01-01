// node Tools/utility.mjs from the game root. Same opportunities for every loadout.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
const weights=readFileSync('Config/DefaultGame.ini','utf8').split(/\r?\n/)
    .find(line=>line.startsWith('+Jade=Default,Any,')).split(',').slice(2).map(Number);
assert.equal(weights.length,5);
const tickets=weights.flatMap((n,i)=>Array(n).fill(i));
let seed=1324;
const roll=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
const pick=n=>Math.floor(roll()*n);
const N=50000;
function recover(n,fruit,windows){
    let total=0;
    for(let [hp,shield,time] of windows){
        while(n && hp>=25 && time>=205){
            const gain=Math.min(55,hp);
            total+=gain; hp-=gain; n--; time-=205;
        }
        while(time>=28){
            const blue=shield>hp;
            let i=fruit.indexOf(blue);
            if(i<0)i=fruit.indexOf(!blue);
            if(i<0 || !(fruit[i]?shield:hp))break;
            const gain=Math.min(25,fruit[i]?shield:hp);
            if(fruit.splice(i,1)[0])shield-=gain;
            else hp-=gain;
            total+=gain; time-=28;
        }
        if(n && hp && time>=205){total+=hp; n--;}
    }
    return total;
}
assert.equal(recover(1,[true,false],[[70,30,261]]),95);
assert.equal(recover(1,[],[[80,0,204]]),0);
console.log('chests,stack,nectarSlots,fruitSlots,meanGuns,meanClasses,meanStock,meanRecovered,fullStockPct');
for(const chests of [6,12,24]){
    const policies=[];
    for(const stack of [3,2,1]){
        for(let n=0;n<=Math.ceil(3/stack);n++)
            for(let f=0;f<=Math.ceil(3/stack) && n+f<=4;f++)
                policies.push({stack,n,f,sum:[0,0,0,0,0]});
    }
    policies.unshift({stack:0,n:0,f:0,sum:[0,0,0,0,0]});
    for(let trial=0;trial<N;trial++){
        const guns=new Set(),classes=new Set(),fruit=[];
        let bottles=0;
        for(let i=0;i<chests;i++){
            const k=roll()<.05?pick(5):tickets[pick(tickets.length)];
            classes.add(k); guns.add(3*k+pick(3));
            if(roll()<.78/3)bottles++;
            if(roll()<.25 && fruit.length<3)fruit.push(roll()<.5);
        }
        const windows=Array.from({length:3},()=>[10+pick(81),pick(101),[100,250,500][pick(3)]]);
        for(const {stack,n,f,sum} of policies){
            const count=Math.min(3,bottles,stack?n*stack:3);
            const pack=fruit.slice(0,stack?f*stack:3);
            const slots=5-(stack?Math.ceil(count/stack)+Math.ceil(pack.length/stack):0);
            assert(slots>=1);
            sum[0]+=Math.min(slots,guns.size);
            sum[1]+=Math.min(slots,classes.size);
            sum[2]+=55*count+25*pack.length;
            if(count+pack.length===6)sum[4]+=100;
            sum[3]+=recover(count,pack,windows);
        }
    }
    for(const {stack,n,f,sum} of policies)
        console.log([chests,stack,n,f,...sum.map(x=>(x/N).toFixed(2))].join(','));
}
