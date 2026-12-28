"""Publish the recorded movement course as one self-contained offline player.
Run with Tools/Art/travel_reel.py first. All timing comes from the same Unreal
frame trace as the matching video. The page has no runtime fetch dependency.
"""
import argparse, hashlib, json, math, subprocess
from pathlib import Path
from practice_reel import roster
from gallery import PROOF, INK, TINT
from roster import expected_cast


def inspect(directory=PROOF/'Travel', media=True):
    films=roster()
    assert set(films)==expected_cast()
    first=None
    for actor, info in films.items():
        data=json.loads((directory/(actor+'.json')).read_text())
        name=data.pop('actor')
        assert name==actor,name
        n=data.pop('frames')
        rate=data.pop('fps')
        events=data.pop('events')
        assert list(events)==['skid','pull','drive']
        assert 0<events['skid'][0]<events['skid'][1]<events['pull'][0]<events['pull'][1]<events['drive'][0]<events['drive'][1]<n
        common=dict(frames=n,rate=rate,events=events)
        if first is None:first=common
        assert first==common,actor
        path=directory/(actor+'.mp4')
        assert (directory/(actor+'.jpg')).is_file() and (INK/(actor+'.png')).is_file()
        revision=data.pop('revision',1)
        assert revision in (1,2),actor
        if revision>=2:
            assert data.pop('width')==1152,actor
        assert data.pop('media_sha256')==hashlib.sha256(path.read_bytes()).hexdigest(),actor
        assert set(data)=={'speed','steer','energy'},actor
        for key,bounds in dict(energy=(0,100),steer=(-1,1),speed=(-24,24)).items():
            assert len(data[key])==n
            assert all(math.isfinite(x) and bounds[0]<=x<=bounds[1] for x in data[key]),actor
        assert max(data['speed'])>11 and min(data['energy'])<75,actor
        if media:
            output=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',path]))
            video,audio=output['streams']
            assert video['codec_name']=='h264' and audio['codec_name']=='aac'
            assert int(video['nb_frames'])==n and video['r_frame_rate']==f'{rate}/1'
            assert audio['channels']==2 and abs(float(audio['duration'])-n/rate)<.05
            assert video['height']*16==video['width']*9 and video['width']>=1024
        info.update(data,tint=TINT.get(info['base'],'#2d5cad'))
    return dict(first,cast=films)


def publish(media=True):
    collection=inspect(media=media)
    template=Path(__file__).with_name('travel.html').read_text()
    assert template.count('%%COLLECTION%%')==1
    payload=json.dumps(collection,ensure_ascii=False,allow_nan=False,separators=(',',':')).replace('<',r'\u003c')
    filename=PROOF/'Travel.html'
    page=template.replace('%%COLLECTION%%',payload)
    file=filename.with_suffix('.part')
    file.write_text(page)
    file.replace(filename)
    print(filename,len(collection['cast']),'skins',collection['frames'],'frames',collection['rate'],'fps')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--quick',action='store_true',help='Skip probing the source streams during layout work')
    publish(not p.parse_args().quick)
