"""Prepare three instrumental lobby recordings for the Unreal import.

Keep private Suno downloads outside source control. Pass the three stereo
WAVs in playback order. Mix with headroom for interface cues and chat.
"""
from pathlib import Path
import argparse, json, subprocess, wave

TRACKS=('HarborLights','Sailcloth','LanternCircuit')
def render(src,name,dest):
    with wave.open(str(src)) as s:
        if s.getnchannels()!=2 or s.getframerate()!=48000 or s.getsampwidth()!=2:
            raise ValueError("Expected 48 kHz stereo PCM sixteen bit")
        seconds=s.getnframes()/s.getframerate()
    if not 30.<seconds<300.:raise ValueError("Unexpected track length")
    # A mild dip through the vocal presence band keeps the lead behind
    # conversation. Crossfades run in the mixer, including muted menus.
    eq="highpass=f=42,equalizer=f=2350:t=o:w=1.9:g=-2.1,afade=t=in:d=0.12,afade=t=out:st=%.5f:d=1.25"%(seconds-1.25)
    target='loudnorm=I=-18.5:TP=-2.2:LRA=13:print_format=json'
    def pass_audio(norm,tail):
        r=subprocess.run(['ffmpeg','-nostdin','-hide_banner','-nostats','-y','-i',src,'-af',eq+','+norm,*tail],
                         capture_output=True,text=True)
        if r.returncode:raise ValueError(r.stderr[-600:])
        return json.JSONDecoder().raw_decode(r.stderr[r.stderr.rindex('{'):])[0]
    report=pass_audio(target,['-f','null','-'])
    second=target+':linear=true:'+':'.join(a+'='+report[b] for a,b in
        [('measured_I','input_i'),('measured_LRA','input_lra'),('measured_TP','input_tp'),
         ('measured_thresh','input_thresh'),('offset','target_offset')])
    dest.mkdir(parents=True,exist_ok=True)
    out=dest/(name+'.wav')
    report=pass_audio(second,['-ar','48000','-ac','2','-c:a','pcm_s16le',out])
    print(name,seconds,'seconds',report['output_i'],'LUFS',report['output_tp'],'dBTP')
    assert abs(float(report['output_i'])+18.5)<.7 and float(report['output_tp'])<-1.9

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('masters',nargs=3,type=Path)
    args=cli.parse_args()
    for path,key in zip(args.masters,TRACKS):
        render(path,key,Path('Saved/AudioSource'))
