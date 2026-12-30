"""Offline tests for the short character casting response.

Run with the local artist's Python and model files. Exercises descriptions
only. No customer data, textures, GPU inference, network calls or movies.
"""
import os
import json
from pathlib import Path
import sys

CASES=(
    ('helmet','A short knight in polished silver armor with a red plume and a cobalt scarf.','biped'),
    ('mantle','A small coral octopus with eight violet tentacles and big black eyes.','radial'),
    ('corgi','A brown and white corgi on four short legs with green goggles.','quadruped'),
    ('courier','An upright bicycle courier in a teal jacket, a silver helmet and black shoes.','biped'),
    ('spider','A low jumping spider with eight bent legs and purple spots.','crawler'),
    ('kite','A flying orange butterfly with black rings on its yellow wings.','ray'),
    ('eel','An eel with a long narrow body, a blue stripe and red eyes.','serpent'),
    ('buoy','A floating orange buoy with a gold star and two blue eyes. No arms or legs.','hover'),
    ('cricket','A small green field cricket with six legs and a gold bell.','crawler'),
    ('puffer','A round white pufferfish with yellow fins and black spikes.','hover'),
    ('manta','A blue manta ray with silver dots and a long tail.','ray'),
    ('chef','A fully clothed chef in a giant orange carrot costume. Two arms and two legs.','biped'),
    ('clock','A floating brass alarm clock with a white face and red hands, without arms or legs.','hover'),
    ('pencil','A levitating red pencil with a tiny pink eraser, a silver band and two eyes.','hover'),
    ('case','An upright green refrigerator mascot with two arms and two short legs.','biped'),
    ('school','A fully clothed school kid in a yellow raincoat, green boots and a navy cap.','biped'),
)


def run(brief,agent,form='compact',cases=CASES):
    for key,prompt,expected in cases:
        job=dict(id='p'+'a'*32,prompt=prompt)
        try:result=brief.choose(agent,job,form=form)
        except brief.FormatError as error:
            yield dict(key=key,format=error.code)
            continue
        if result is None:
            yield dict(key=key,format='declined')
            continue
        words=brief.features(prompt)
        missing=words-brief.features(result['prompt'])
        yield dict(key=key,format='ok',anatomy=result['rig']==expected,
                   rig=result['rig'],attributes=len(words),missing=sorted(missing))


def summarize(rows):
    ok=[r for r in rows if r['format']=='ok']
    return dict(cases=len(rows),valid=len(ok),anatomy_matches=sum(int(r['anatomy']) for r in ok),
                details_total=sum(r['attributes'] for r in ok),
                details_kept=sum(r['attributes']-len(r['missing']) for r in ok))


FORMS=('standard','compact','split')


def report(brief,records):
    """Check the same cases in each form. Denominators include declines."""
    if set(records)!=set(FORMS):raise ValueError('Expected one result per form')
    rows=[]
    meta={}
    for form in FORMS:
        src=records[form]
        if [r['key'] for r in src]!=[k for k,_,_ in CASES]:
            raise ValueError('Missing, reordered or extra cases')
        for (_,prompt,expected),r in zip(CASES,src):
            if r['format']=='ok':
                terms=brief.features(prompt)
                if (r['attributes']!=len(terms) or r['anatomy']!=(expected==r['rig'])
                        or sorted(set(r['missing'])&terms)!=r['missing']):
                    raise ValueError('Inconsistent case result')
        meta[form]=summarize(src)
        meta[form]['details_total']=sum(len(brief.features(p)) for _,p,_ in CASES)
    for i,(key,prompt,expected) in enumerate(CASES):
        results={}
        for form in FORMS:
            r=records[form][i]
            results[form]=dict(rig=r['rig'],missing=r['missing']) if r['format']=='ok' else dict(format=r['format'])
        rows.append(dict(case=key,expected=expected,terms=sorted(brief.features(prompt)),results=results))
    return dict(method='Local CPU, 16 synthetic descriptions, seven skeleton classes. '
                'One run per form. Count only exact colour and proportion words after casting. '
                'The two split calls count as one result. No art or motion inference.',
                totals=meta,cases=rows)


if __name__=='__main__':
    os.environ.update(CUDA_VISIBLE_DEVICES='-1',HF_HUB_OFFLINE='1',TRANSFORMERS_OFFLINE='1')
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Forge'))
    import argparse,brief
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--form',choices=(*FORMS,'all'),default='compact')
    form=parser.parse_args().form
    artist=brief.language('cpu')
    if form=='all':
        result=report(brief,{f:list(run(brief,artist,f)) for f in FORMS})
        print(json.dumps(result,indent=2,allow_nan=False))
    else:
        rows=[]
        for row in run(brief,artist,form):
            rows.append(row)
            print(json.dumps(row),flush=True)
        print(json.dumps(summarize(rows)))
