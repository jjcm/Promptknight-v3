"""Compare different leg counts and claw heights on separate TRELLIS.2 sculpts."""
import argparse
import json
from pathlib import Path
import re
import crab_review as review
from pincers import ROOT, QA, save, read, sha

FOLDER=ROOT/'Proof/Studio/Starclaw'
REPORT=ROOT/'Proof/Validation/Starclaw.json'


def cast(cache,tag,index):
    prefix=f'Cast{index+1}_'
    stash=QA/cache/'Sabin'
    fit=read(stash/'binding.json')
    rank=read(stash/'ranked.json')
    attempt=(0,1,0,0,1)[index]
    call=rank['calls']
    assert len(call)==1 and call[0]['attempt']==fit['attempt']==attempt
    assert call[0]['index']==fit['index']==rank['original_order'][attempt]
    assert not call[0]['repair'] and (attempt==0 or rank['compare_attempt']==attempt)
    key=fit['id']
    assert key==rank['actor'] and re.fullmatch(r'p[0-9a-f]{32}',key)
    rig=read(stash/'Binds/Local'/key/'rig.json')
    limbs=rig['aux']['feet']
    assert len(limbs)==(6,8,6,10,6)[index] and len(set(limbs))==len(limbs)
    assert rig['spec']['pairs']==rig['aux']['pairs']==len(limbs)//2
    assert set(limbs).isdisjoint({'clawR','clawL'})
    assert read(stash/'tracking.json')['family']=='legs'+str(min(8,len(limbs)))
    if index in (1,3):
        assert rig['conversion']['walking_pairs']=={'drawn':3,'measured':len(limbs)//2}
    if index in (3,4):assert len(rig['aux']['claws']['stalks'])==2
    if index>=2:assert rig['aux']['claws']['raised'] and rig['aux']['claws']['sockets']
    label=('Six feet','Eight feet','High claws','Ten feet','Clear eyes')[index]
    info=review.edition(cache,tag,index,dest=FOLDER,label=label)
    assert info['joints']==10+3*len(limbs)
    profile=None
    for suffix in ('drive','stress','tool'):
        log=(review.SAVED/(cache+suffix+'.log')).read_text(errors='replace')
        pattern=rf'Shot profile {key} body ([\d.]+) critical ([\d.]+) cm2\. x([\d.]+) x([\d.]+)'
        found=re.findall(pattern,log)
        assert len(set(found))==1
        values=dict(zip(('body','critical','bodyDamage','criticalDamage'),map(float,found[0])))
        assert 0<values['body'] and 0<values['critical'] and values['bodyDamage']<values['criticalDamage']
        assert profile is None or profile==values
        profile=values
    info.update(profile=profile,prefix=prefix,checks=review.checks(info),ranked=rank,measured=rig['aux']['pairs'],
                recipe=read(stash/'spec.json')['pairs'],headline=('First sculpt','Four pairs of feet','Claws above the eyes','Five pairs of feet','A single pupil on each stalk')[index],
                note=('The system accepted the first sculpt after learning to look higher for the raised claws. The tiny beret covers one eye.',
                      'The second sculpt grew an extra pair of legs. The fitter found four pairs on the ground and trained a new tracker for all ten limbs.',
                      'The first sculpt of a new request put both claws above the eyes. The fitter found the claws from above, checked six walking feet and placed the handles inside the pincers.',
                      'A third request produced ten walking feet and a separate pair of raised claws. The fitter preserved all five pairs and expanded the pose tracker for the extra joints.',
                      'The next sculpt grew six feet and two dark lobes on each eye. The finishing pass matched the two stalks and rounded each eye before the new camera takes.')[index])
    review.thumbnails(info,tag,dest=FOLDER,prefix=prefix)
    sources={prefix+k:v for k,v in review.cameras(info,dest=FOLDER,prefix=prefix).items()}
    for sample in sources.values():assert sample['cameraSHA'] in info['films'].values()
    assert len(sources)==len({c['take'] for c in info['chapters']})
    save(QA/cache/'motion_review.json',dict(edition=info,sources=sources))
    return info,sources


def page():
    record=read(REPORT)
    word={3:'three',4:'four',5:'five'}[len(record['editions'])]
    script=json.dumps(record,separators=(',',':'),ensure_ascii=False).replace('<',r'\u003c')
    template=Path(__file__).with_name('pincers.html').read_text()
    for old,new in [
        ('Salty Crab · Motion study','Starclaw · Motion study'),
        ('Six legs, two pincers','Six to ten feet, two pincers'),
        ('Salty <span>Crab</span>','Star<span>claw</span>'),
        ('Compare the same shot in three editions','Compare '+word+' sculpts from the same prompt'),
        ('Three builds · Matching cameras',word.title()+' sculpts · Matching cameras'),
        ('Validation/Crab.json','Validation/Starclaw.json'),
        ('<p id="prompt"></p>','<p id="prompt"></p><p id="area" style="margin-top:14px"></p><a href="../Docs/Combat.md">How damage scales ↗</a> &nbsp;'),
        ('Match.html','Outing.html'),
        ('<a href="Production.html#firstfit">How the second sculpt passed ↗</a>',
         '<a href="Crab.html#7/3">Compare Salty Crab’s grips ↗</a>'),
    ]:
        assert old in template,old
        template=template.replace(old,new)
    (ROOT/'Proof/Starclaw.html').write_text(template.replace('/*CRAB*/',script))


def build(pairs,prepared):
    editions=[]
    sources={}
    FOLDER.mkdir(exist_ok=True,parents=True)
    for i,(cache,tag) in enumerate(pairs):
        if cache in prepared:
            item=read(QA/cache/'motion_review.json')
            model,media=item['edition'],item['sources']
            assert model['bundle']==sha(QA/cache/'Skins'/(model['playback']['id']+'.pns'))
            assert model['checks']==review.checks(model)
            assert model['mediaHash']['film']==sha(QA/cache/(tag+'.mp4'))
        else:model,media=cast(cache,tag,i)
        editions.append(model)
        sources.update(media)
    if len(editions)<2:return
    first,second,third=editions[:3]
    count=len(editions)
    word={3:'three',4:'four',5:'five'}[count]
    for row in zip(*(d['chapters'] for d in editions),strict=True):
        for field in ('clip','fromFrame','count'):
            assert len({x[field] for x in row})==1,field
        # A failed hammer take is refilmed independently for each body.
        # Keep the accepted source id in the viewer and in its digest.
        assert len({re.sub(r'^swing_v[1-9][0-9]*$','swing',x['take'])for x in row})==1
    for k in ('frames','prompt'):
        assert len({x[k] for x in editions})==1,k
    assert first['cueHash']==second['cueHash']
    # A new request has a distinct actor ID. Only remove that column.
    setups=[]
    for (_,tag),edition in zip(pairs,editions):
        file=review.SAVED/'Plates'/tag/'cues.txt'
        assert sha(file)==edition['cueHash']
        rows=[x.split(' ',1) for x in file.read_text().splitlines()]
        assert {x[0] for x in rows}=={edition['playback']['id']}
        setups.append([x[1] for x in rows])
    assert all(row==setups[0] for row in setups)
    assert len({x['mesh'] for x in editions})==len({x['bind'] for x in editions})==count
    assert len({x['playback']['id'] for x in editions})==min(3,count-1)
    for i,model in enumerate(editions):
        for other in editions[:i]:assert set(model['films'].values()).isdisjoint(other['films'].values())
    if count==5:
        assert editions[3]['cueHash']==editions[4]['cueHash']
        assert editions[3]['ranked']['original_order']==editions[4]['ranked']['original_order']
    assert all(set(third['films'].values()).isdisjoint(x['films'].values()) for x in (first,second))
    assert first['mesh']!=second['mesh'] and first['bind']!=second['bind']
    assert set(first['films'].values()).isdisjoint(second['films'].values())
    assert first['ranked']['original_order']==second['ranked']['original_order']
    tests=sum(item['checks'][mode]['scenarios'] for item in editions for mode in ('drive','stress'))
    blows=sum(item['checks']['tool']['metrics']['trials'] for item in editions)
    handles=sum(item['playback']['handles']['samples'] for item in editions)
    worst=max(item['playback']['handles']['maximum_error_cm'] for item in editions)*10
    save(REPORT,dict(editions=editions,sources=sources,rate=60,checks=editions[-1]['checks'],
        folder='Studio/Starclaw/',
        audit=f'The same prompt produced {word} sculpts. The first two came from one set of drawings. A fresh request produced the high claws. '+('The last two share another set of drawings. ' if count==5 else '')+'Each has 51 clips. Switch bodies to compare the same motion and inspect the corresponding films.',
        playtest=f'All {word} rigs passed {tests:,} Unreal movement tests and {blows} wall strikes in total. Blender verified {handles:,} grip samples. The largest grip export error was {worst:.3f} mm.',
        method=f'Sabin reuses {word} archived meshes. Each skin gets independent training, films and motion fits. '
               'Grip heights are relative to the moving root. The 24 Hz camera tracks and 60 Hz edited loops have different clocks.'))
    page()


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--first-only',action='store_true')
    p.add_argument('--reuse-first',action='store_true')
    p.add_argument('--count',type=int,choices=(3,4,5),default=5)
    p.add_argument('--reuse-through',type=int,default=0)
    p.add_argument('--page',action='store_true')
    a=p.parse_args()
    if a.page:page()
    else:
        pairs=[('berry','berrystudio'),('berryten','berrytenstudio'),('gold','goldshow'),
               ('fan','fanshow'),('bead','beadshow')][:1 if a.first_only else a.count]
        reuse=max(a.reuse_through,2 if a.reuse_first else 0)
        build(pairs,{cache for cache,tag in pairs[:reuse]})
