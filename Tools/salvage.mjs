// From the project root, node Tools/salvage.mjs > salvage.csv
// Paired encounter streams, independent of the live upgrade implementation.
import {readFileSync} from 'node:fs';
import assert from 'node:assert/strict';
const jade = readFileSync('Config/DefaultGame.ini','utf8').split(/\r?\n/)
    .find(line => line.startsWith('+Jade=Default,Any,')).split(',').slice(2).map(Number);
assert.equal(jade.length,5);
const tickets=jade.flatMap((count,k)=>Array(count).fill(k));
let seed=1324;
const random=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
function roll(prize=false){
    const gold=prize || random()<.05;
    const kind=gold?Math.floor(random()*5):tickets[Math.floor(random()*tickets.length)];
    return {id:3*kind+Math.floor(random()*3),tier:gold?(random()<.25?4:3):(random()<.30?1:0)};
}
const policies=[
    ['combine',null,0,0],
    ['tight',[1,2,3,4],4,2,true,true],
    ['marked',[1,2,3,4],5,2,true,true],
    ['bounty',[1,2,3,4],5,2,true,true,true],
    ['ranked',[1,2,3,4],5,2,false,true],
    ['light',[1,1,2,3],3,2],
    ['stepped',[1,2,3,4],4,2],
    ['roomy',[1,2,3,4],8,5],
    ['focused',[1,2,3,4],4,1],
    ['commit',[2,2,3,4],4,2],
    ['selective',[1,2,3,4],4,2,true],
];
function trial(policy,stream,prior){
    // Carry weapon tiers and unspent tokens through encounters.
    const [,cost,cap,projects,selective,ranked,bounty]=policy;
    const rack=prior?.rack??new Map(), wallet=prior?.wallet??new Map();
    let used=prior?.used??0, blocked=0, left=0, crafted=0,upgrades=0;
    for(const {id,tier,won} of stream){
        const old=rack.get(id);
        if(old===undefined){
            if(rack.size===5){
                let worst;
                for(const [k,t] of rack)if(worst===undefined || t<rack.get(worst))worst=k;
                left++; // pass, or leave the displaced weapon
                if(tier<=rack.get(worst))continue;
                rack.delete(worst);
                used-=wallet.get(worst)||0;
                wallet.delete(worst);
            }
            rack.set(id,tier);
            continue;
        }
        if(old===4){left++;continue;} // no ammo-only consumption in this model
        if(!cost){
            const next=Math.min(4,Math.max(old,tier)+1);
            rack.set(id,next);
            crafted+=Number(next===4 && tier!==4);
            upgrades++;
            continue;
        }
        if(tier>old){
            // A better ground gun can be equipped directly; leave the old one.
            rack.set(id,tier);
            left++;
            if(tier===4){used-=wallet.get(id)||0;wallet.delete(id);}
            continue;
        }
        if(selective && ![...rack.keys()].slice(0,2).includes(id)){left++;continue;}
        if(used===cap || (!wallet.has(id) && wallet.size===projects)){
            blocked++;left++;continue;
        }
        // At most one upgrade per sacrifice. Excess credit is discarded.
        const before=wallet.get(id)||0;
        const credit=(ranked?tier+1:1)+(bounty && won?2:0);
        const take=Math.min(credit,cost[old]-before,cap-used);
        const balance=before+take;
        used+=take;
        if(balance===cost[old]){
            used-=balance;
            wallet.delete(id);
            rack.set(id,old+1);
            crafted+=Number(old===3);
            upgrades++;
        }else wallet.set(id,balance);
        assert(used>=0 && used<=cap && wallet.size<=projects);
    }
    const top=Math.max(...rack.values());
    return {rack,wallet,used,stats:[Number(top>=2),Number(top>=3),Number(top===4),Number(crafted>0),left/stream.length,Number(blocked>0),upgrades,used]};
}
assert.equal(trial(policies[3],Array(10).fill({id:0,tier:0})).stats[2],0);
assert.equal(trial(policies[3],Array(11).fill({id:0,tier:0})).stats[2],1);
assert.equal(trial(policies[3],[{id:0,tier:3},{id:1,tier:3}]).stats[2],0);
if(process.argv.includes('--lobbies')){
    // Create each event schedule once. All variants get the same chests,
    // eliminations and recovery opportunities. Combat outcomes are exogenous.
    const groups=new Map();
    function sample(name,player){
        if(!groups.has(name))groups.set(name,[0,0,0,0,0,0]);
        const row=groups.get(name),tiers=[...player.rack.values()];
        row[0]++;
        row[1]+=Number(tiers.includes(4));
        row[2]+=Number(Math.max(...tiers)>=3);
        row[3]+=tiers.filter(t=>t===4).length;
        row[4]+=player.used;
        row[5]+=player.kills;
    }
    for(let i=0;i<2000;i++){
        const starts=Array.from({length:100},()=>Array.from({length:4},()=>roll()));
        const living=starts.map((_,j)=>j),events=[];
        for(const target of [50,25,10]){
            while(living.length>target){
                const [out]=living.splice(Math.floor(random()*living.length),1);
                const win=living[Math.floor(random()*living.length)];
                events.push({out,win,recover:random()});
            }
            for(const id of living)events.push({id,loot:[roll(),roll()]});
        }
        for(const policy of policies.slice(0,5))for(const rate of [.5,1]){
            const players=starts.map(items=>({...trial(policy,items),kills:0}));
            const apply=(id,items)=>Object.assign(players[id],trial(policy,items,players[id]));
            for(const e of events){
                if(e.loot){apply(e.id,e.loot);continue;}
                players[e.win].kills++;
                if(e.recover<rate)apply(e.win,[...players[e.out].rack].map(([id,tier])=>({id,tier,won:true})));
            }
            for(const id of living){
                const key=policy[0]+','+rate+',';
                const player=players[id];
                sample(key+'all',player);
                sample(key+(player.kills===0?'zero':player.kills<=2?'1-2':'3+'),player);
            }
        }
    }
    console.log('policy,recovery,eliminations,players,legendary_pct,epic_plus_pct,mean_legendaries,mean_tokens,mean_eliminations');
    for(const [k,[n,...s]] of groups)console.log([k,n,...s.map((x,j)=>(x*(j<2?100:1)/n).toFixed(3))].join(','));
    process.exit(0);
}
const n=50000;
const totals=new Map();
function observe(policy,scenario,stream){
    const key=policy[0]+','+scenario;
    const stats=trial(policy,stream).stats;
    if(!totals.has(key))totals.set(key,stats.map(()=>0));
    const sum=totals.get(key);
    stats.forEach((x,i)=>sum[i]+=x);
}
for(let i=0;i<n;i++){
    const loot=Array.from({length:24},()=>roll());
    const rivals=Array.from({length:2},()=>Array.from({length:7},()=>roll()));
    const early=loot.slice(0,6),quiet=loot.slice(0,12),prize=[...quiet,roll(true)];
    for(const p of policies){
        const drops=rivals.flatMap(items=>[...trial(p,items).rack].map(([id,tier])=>({id,tier,won:true})));
        observe(p,'early6',early);
        observe(p,'quiet12',quiet);
        observe(p,'long24',loot);
        observe(p,'ordinary13',loot.slice(0,13));
        observe(p,'prize',prize);
        observe(p,'wins2',[...quiet,...drops]);
    }
}
console.log('policy,scenario,rare_plus_pct,epic_plus_pct,legendary_pct,crafted_legendary_pct,guns_left_pct,blocked_pct,mean_upgrades,mean_unspent');
for(const [key,sum] of totals)console.log([key,...sum.map((x,i)=>(x*(i<6?100:1)/n).toFixed(3))].join(','));
