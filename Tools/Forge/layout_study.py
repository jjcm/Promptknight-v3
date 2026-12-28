"""Compare a layout change on the same paintings without touching a live job."""
from pathlib import Path
import argparse,os,re,shutil,fcntl
import cv2
import courier,lookout
from courier import read,save


def rank(base):
    data=read(base/'choices.json')
    original=data['order'].copy()
    for key,choice in data['plates'].items():
        if not re.fullmatch('[1-9]',key):raise ValueError('Invalid plate number')
        image=cv2.imread(str(base/'Concepts'/(key+'.png')),cv2.IMREAD_UNCHANGED)
        choice['score']-=choice.get('placement',0.)
        choice['score']=lookout.rank(image,choice)
    def cost(i):
        item=data['plates'][str(i)]
        return item.get('rank',4)*.67-item['score']
    data['order']=sorted(original,key=cost)
    return data


def trial(version,key,filming):
    courier.validate(dict(id=key))
    if not re.fullmatch('layout[0-9]{2,4}',version):raise ValueError("Invalid study revision")
    os.umask(0o077)
    source=courier.WORK/key
    root=courier.WORK.parent/'studies'/version/key
    root.mkdir(mode=0o700,parents=True,exist_ok=True)
    os.chdir(root)
    import produce
    if not Path('choices.json').is_file():
        assert read(source/'spec.json')['rig']=='radial'
        assert key==read(source/'spec.json')['id']==read(source/'request.json')['id']
        choices=rank(source)
        for name in ('request.json','spec.json'):
            shutil.copyfile(source/name,name)
        shutil.copytree(source/'Concepts','Concepts',dirs_exist_ok=True)
        save(Path('study.json'),dict(source=key,
             prior=read(source/'choices.json')['order'],
             plates={str(i):produce.sha(Path('Concepts')/(str(i)+'.png')) for i in choices['order']}))
        save(Path('choices.json'),choices)
    proof=read(Path('study.json'))
    assert key==proof['source']
    choices=read(Path('choices.json'))
    for i,h in proof['plates'].items():
        assert i.isdigit() and h==produce.sha(Path('Concepts')/(i+'.png'))
    print('Previous order',proof['prior'],'updated order',choices['order'],flush=True)
    job=produce.Production(courier.spec(read(Path('request.json'))))
    assert key==job.key
    if filming:
        fit=read(Path('binding.json'))
        if not fit['verified'] or fit['index']!=choices['order'][0]:
            raise ValueError('First choice is not verified')
        job.run()
    else:
        with (courier.WORK/'production.lock').open('a') as guard:
            fcntl.flock(guard,fcntl.LOCK_EX)
            job.design()
            job.model()
            print('Tested',read(Path('binding.json')),flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('version')
    p.add_argument('id')
    p.add_argument('--film',action='store_true')
    args=p.parse_args()
    trial(args.version,args.id,args.film)
