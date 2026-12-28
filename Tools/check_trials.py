"""Cross-check the custom-skin match results in the log and the saved locker."""
from pathlib import Path
import json,re,argparse,hashlib

def read(path):return json.loads(path.read_text())
def trial(label,game):
    state=read(Path('Saved/Locker')/(label+'.json'))
    log=(Path('Saved')/(label+'-ue.log')).read_text()
    assert not any(v in log for v in ('Fatal error','Ensure condition failed','Error:'))
    [(deploy,size)]=re.findall(r'Night deployed with (p[a-f0-9]{32}) \((\d+) in match\)',log)
    assert deploy==game and int(size) in (32,100)
    assert len(re.findall('Night champion ',log))==1 and len(re.findall('Night finish #',log))==int(size)-1
    [entry]=re.findall(r'Night result #(\d+) of (\d+), (\d+) tags. Wins (\d+) Blender (\d+)',log)
    rank,field,tags,wins,blender=map(int,entry)
    item=next(s for s in state['skins'] if s['skin']==deploy)
    match=state['results'][0]
    assert match['skin']==game and match['place']==rank and match['players']==field==int(size)
    assert match['tags']==tags and not match['left'] and match['kept']==(item['state']==1)
    assert sum(s['state']==2 for s in state['skins'])==blender
    assert state['wins']==wins==item['wins']
    assert not state['ticket'] and not state['atStake']
    return dict(place=rank,entrants=field,eliminations=tags,matches=state['games'],wins=wins,
                kept=match['kept'],selected=state['selected']==game,
                destination={1:'locker',2:'blender'}[item['state']],pool=blender),state['results']
def main():
    p=argparse.ArgumentParser()
    p.add_argument('skin',nargs='?',default='fox')
    p.add_argument('--runs',nargs=3,default=['foxtrial01','foxtrial02','foxtrial03'])
    opts=p.parse_args()
    meta=read(Path('Proof/Validation/Live')/opts.skin/'bundle.json')
    key=meta['id']
    assert hashlib.sha256((Path('Art/Live')/(key+'.pns')).read_bytes()).hexdigest()==meta['sha256']
    won,lost,retained=[trial(r,key) for r in opts.runs]
    first=won[0]
    drop=lost[0]
    next_game=retained[0]
    assert first['place']==1 and first['kept'] and first['selected'] and first['wins']==1 and not first['pool']
    assert drop['place']>1 and not drop['kept'] and not drop['selected'] and not drop['wins'] and drop['pool']==1
    assert next_game['matches']==2 and next_game['place']>1 and next_game['kept'] and not next_game['pool']
    assert next_game['selected'] and next_game['wins']==1 and retained[1][1:]==won[1]
    assert first['entrants']==drop['entrants']==next_game['entrants']
    summary=dict(skin=meta['title'],package=meta['sha256'],
                 mode=f"Accelerated Unreal matches against {first['entrants']-1} bots. Separate copies of a QA locker.",
                 fresh_win=first,fresh_loss=drop,repeat_loss_after_win=next_game)
    (Path('Proof/Validation/Live')/opts.skin/'matches.json').write_text(json.dumps(summary,indent=2)+'\n')
    for key,item in zip(['First win','First loss','Loss after a win'],(first,drop,next_game)):
        print(key,item['place'],'/',item['entrants'],item['destination'])
if __name__=='__main__':main()
