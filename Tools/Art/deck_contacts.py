"""Reconcile the Unreal floor-strike sweep with the installed character roster.

Each batch uses -NightHammers -NightFloorBlows -NightRamp -NightInReach
-NightSweepHz and one of -NightLateral=-101, 0, 101. Keep the editor's
console output with the same basename as the CSV so a flat fixture cannot
be passed off as a slope check.
"""
import argparse
import csv
import gzip
import hashlib
import itertools
import json
import math
from roster import expected_cast
from pathlib import Path
import re
import struct
import zlib
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
REPORT=ROOT/'Proof/Validation'
FREQUENCIES=(24,30,45,60,90,120)
LATERAL=(-101,0,101)
REACH=(22,36,55,72,96,118,146)
GRADES=(-24,-12,0,12,24)
SUPPORTED=('biped','radial','serpent','quadruped','crawler')


def require(ok,message):
    if not ok:
        raise ValueError(message)


def fingerprint(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def mallet_digest(wardrobe,key,receipt):
    """Check both legacy add-on packets and fitted MAL2 takes inside player skins."""
    external=wardrobe/'Swing'/(key+'.pnm')
    if external.is_file():
        digest=fingerprint(external)
    else:
        bundle=(wardrobe/(key+'.pns')).read_bytes()
        body=zlib.decompress(bundle[8:])
        require(len(body)==struct.unpack_from('<I',bundle,4)[0],key)
        # Read the channel length from its mask even on early exports
        # whose receipts predate explicit byte offsets.
        start=body.find(b'MAL2')
        require(start>=0,key+' missing mallet')
        _,bones,swings,steps,_=struct.unpack_from('<4sIIIf',body,start)
        require(1<=bones<=256 and swings in (1,2) and steps==61,key)
        pos=start+20
        for i in range(bones+1):
            pos+=4+struct.unpack_from('<I',body,pos)[0]+(8 if i else 0)
        end=pos+swings*steps*(24+8*(bones+1))
        require(end<=len(body),key)
        if 'channel' in receipt:
            # The studio receipt uses the original prompt id. A house skin
            # renames only the leading string when installed in Wardrobe.
            role=receipt['role'].encode()
            installed=body[4:4+struct.unpack_from('<I',body)[0]]
            require(installed==key.encode(),key)
            exported_start=start+len(role)-len(installed)
            require(receipt['channel']==dict(offset=exported_start,bytes=end-start),key)
        digest=hashlib.sha256(body[start:end]).hexdigest()
    require(digest==receipt['performance'],key+' changed mallet performance')
    return digest


def cases(cast):
    for key,hz,y,depth,slope,stroke in itertools.product(cast,FREQUENCIES,LATERAL,REACH,GRADES,(0,1)):
        z=depth*math.tan(math.radians(slope))
        if depth**2+y**2+(z-136)**2<=204**2:
            yield key,hz,y,depth,slope,stroke


def columns(row):
    return (row['skin'],*(float(row[k]) for k in ('hz','lateral','depth','azimuth','stroke')))


def ingest(tags,full=False):
    found={}
    sources={}
    for tag in tags:
        require(re.fullmatch('[a-z][a-z0-9_-]+',tag),'Invalid take name')
        path=SAVED/(tag+'.csv')
        sources[tag]=fingerprint(path)
        with path.with_suffix('.log').open(errors='replace') as log:
            command=next((line for line in log if 'commandline=' in line.lower()),'')
        for arg in ('-NightHammers','-NightFloorBlows','-NightInReach','-NightRamp'):
            require(arg in command,(tag,'Missing test switch',arg))
        if full:
            for flag in ('-NightSweepHz','-NightFullSurface'):
                require(flag in command,(tag,'Missing full validation switch',flag))
        count=0
        with path.open() as src:
            for row in csv.DictReader(src):
                key=columns(row)
                require(key not in found,(tag,'Duplicate swing',key))
                require(all(math.isfinite(float(v)) for k,v in row.items()
                            if k not in ('skin','joint_peak_name')),(tag,'Nonfinite measurement',key))
                require(float(row['travel_min'])>=-14.01 and float(row['travel_max'])<=288.01,
                        (tag,'Guide limit',key))
                found[key]=row
                count+=1
        with path.with_suffix('.log').open(errors='replace') as log:
            summary=next((s for s in log if 'Night hammer checks' in s),'')
        require(f'rigs {count} animated tests' in summary,(tag,'Incomplete capture',count))
    return found,sources


def summarize(rows,actors):
    def col(k,selected=rows):
        return np.array([float(r[k]) for r in selected])
    def metric(x):
        return [round(v,5) for v in np.percentile(x,[0,50,95,100]).tolist()]
    contact=np.abs(col('gap_at_hit'))
    inside=np.maximum(0.,-col('closest_cm'))
    seated=[r for r in rows if actors[r['skin']] in SUPPORTED]
    grips=[r for r in rows if actors[r['skin']] in ('biped','radial')]
    data=dict(trials=len(rows),cast=len({r['skin'] for r in rows}),gap_cm=metric(contact),
              penetration_cm=metric(inside),target_offset_cm=metric(col('projected_cm')),
              peak_joint_degrees=metric(col('joint_peak')),peak_tip_step_cm=metric(col('step_max_cm')),
              misses_over_5mm=int(np.sum(contact>.5)),through_over_5mm=int(np.sum(inside>.5)))
    if grips:
        data.update(grips=len(grips),relative_grip_error_cm=metric(col('retarget_slip_cm',grips)))
    if seated:
        lowest=col('sole_min_cm',seated)
        at=col('sole_hit_cm',seated)
        data.update(grounded=len(seated),lowest_cm=metric(lowest),stance_at_contact_cm=metric(at),
                    below_over_5mm=int(np.sum(lowest<-.5)),floating_at_contact_over_5mm=int(np.sum(at>.5)))
    return data


def build(tags,publish=False):
    refs=REPORT/'Mallet'
    actors={p.stem:json.loads(p.read_text())['rig'] for p in sorted(refs.glob('*.json'))}
    data,source=ingest(tags,publish)
    require(data,'No swings')
    all_keys=set(cases(actors))
    require(set(data)<=all_keys,('Unexpected swing',list(set(data)-all_keys)[:1]))
    rows=list(data.values())
    result=dict(quantiles=[0,50,95,100],totals=summarize(rows,actors),
                measurements=dict(gap_cm='Absolute gap from the bell surface to the ramp at the damage frame.',
                    target_offset_cm='Distance along the surface from the reticle to the projected bell center.',
                    stance_at_contact_cm='Lowest sampled sole or underside at impact, in vertical centimetres. Flying bodies are excluded.',
                    lowest_cm='Lowest sampled sole or underside across the complete swing.',
                    relative_grip_error_cm='Largest change in grip position and orientation measured at offset points on each hand or tentacle, relative to the moving handle.'),
                samples=source,rigs={},rates={})
    for kind in sorted(set(actors.values())):
        part=[r for r in rows if actors[r['skin']]==kind]
        if part:result['rigs'][kind]=summarize(part,actors)
    for hz in FREQUENCIES:
        part=[r for r in rows if float(r['hz'])==hz]
        if not part:continue
        table=result['rates'][hz]=summarize(part,actors)
        print(hz,'Hz',len(part),'trials. Over 5 mm',
              *(f'{k} {table.get(k,0)}' for k in ('misses_over_5mm','through_over_5mm','below_over_5mm','floating_at_contact_over_5mm')),
              'joint',table['peak_joint_degrees'][-1])
    if publish:
        require(set(actors)==expected_cast() and all_keys==set(data),('Incomplete sweep',len(data),len(all_keys)))
        require(len(set(actors.values()))==7,'Missing body type')
        missing=[k for k in ('misses_over_5mm','through_over_5mm') if result['totals'][k]]
        require(not missing,('Surface contact',missing))
        require(result['totals']['relative_grip_error_cm'][-1]<.05,'Grip discontinuity')
        for key in ('below_over_5mm','floating_at_contact_over_5mm'):
            require(result['totals'][key]==0,('Grounded actor issues',key,result['totals'][key]))
        wardrobe=ROOT/'Content/Wardrobe'
        result['sampling']='Every weighted vertex of grounded bodies on the ramp, every rendered step from swing start through recovery.'
        result['skins']={k:fingerprint(wardrobe/(k+'.pns')) for k in actors}
        result['mallets']={k:mallet_digest(wardrobe,k,json.loads((refs/(k+'.json')).read_text())) for k in actors}
        result['templates']={k:fingerprint(wardrobe/'Hands'/(k+'.pnh')) for k in actors if (wardrobe/'Hands'/(k+'.pnh')).is_file()}
        result['actormetrics']={k:summarize([r for r in rows if r['skin']==k],actors) for k in actors}
        import io
        output=io.StringIO()
        sheet=csv.DictWriter(output,fieldnames=rows[0],lineterminator='\n')
        sheet.writeheader()
        sheet.writerows(data[k] for k in sorted(data))
        raw=REPORT/'DeckContacts.csv.gz'
        raw.write_bytes(gzip.compress(output.getvalue().encode(),mtime=0))
        result['archive_sha256']=fingerprint(raw)
        (REPORT/'DeckContacts.json').write_text(json.dumps(result,indent=2)+'\n')
    return result


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tags',nargs='+')
    parser.add_argument('--save',action='store_true')
    args=parser.parse_args()
    build(args.tags,args.save)
