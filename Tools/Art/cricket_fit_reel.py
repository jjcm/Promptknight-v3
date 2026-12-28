"""Compare the first green cricket with a deterministic three-pass replay."""
import sys,os,shutil,subprocess
from step_preview import digest
from cricket_repeat import ROOT,QA,DEST,read,assess
from antenna_review import compose

def main(render=False):
    src=QA/'cricketa'
    alt=QA/'cricketfit'
    study=QA/'rehearsal52'
    a,_,old=assess(QA/'Cricket40')
    b,_,new=assess(study)
    assert a==b
    source,=(study/'Export').glob('*.pns')
    assert digest(src/'Skins'/source.name)==old['sha256']
    assert digest(DEST/'Runtime.mp4')==digest(src/'cricketfilm.mp4')
    result=alt/'short.mp4'
    if render:
        (alt/'Skins').mkdir(exist_ok=True,parents=True)
        shutil.copyfile(source,alt/'Skins'/source.name)
        shutil.copyfile(src/'plan.json',alt/'plan.json')
        subprocess.run([sys.executable,'-u','Tools/plates.py',alt.name,'--cache',alt.name,
           '--plan',alt/'plan.json','--rate','60','--pipe','--out',result],
            cwd=ROOT,check=True,env=dict(os.environ,NIGHT_WIDTH='1920',NIGHT_HEIGHT='1080',NIGHT_CRF='14'))
        (alt/'capture.sha').write_text(digest(result)+':'+new['sha256'])
    assert digest(alt/'Skins'/source.name)==new['sha256']
    assert (alt/'capture.sha').read_text()==digest(result)+':'+new['sha256']
    assert read(src/'plan.json')==read(alt/'plan.json')
    compose(src/'cricketfilm.mp4',result,DEST/'Training.mp4',read(alt/'plan.json'),'Flicker Fiddle',
        ('Game build','Original fit, five passes'),('Short fit','Repeatability test, three passes'))
    # Both tracking schedules pick the same raw frame near the jump's apex.
    for folder in (QA/'Cricket40',study):
        record=read(folder/'runs'/source.stem/'cut/win.json')
        assert round(record['clock']['frames'][87])==39
    movie=QA/'Cricket40/raw/win.mp4'
    subprocess.run(['ffmpeg','-v','error','-y','-i',movie,'-map','0:v:0','-map_metadata','-1',
          '-an','-c:v','copy','-movflags','+faststart',DEST/'VictorySource.mp4'],check=True)
    print('Checked two 1420-frame renders with the same camera and rest skeleton.',flush=True)

if __name__=='__main__':main('--render' in sys.argv)
