"""Build Slop Radio from private 48 kHz stereo PCM16 masters (masters/Tide.wav
etc.) and fal DJ links (fal/tide.mp3 etc.). Titles in SOLO may omit the link
and play from the top at full level. No network access. Convert music
with ffmpeg -i song.mp3 -map 0:a:0 -ar 48000 -ac 2 -c:a pcm_s16le masters/Title.wav.
Run with the input folder, then NIGHT_ART=sounds.py Tools/ue.sh assets -NightRadioAudio.
"""
import argparse
import json
from pathlib import Path
import subprocess
import wave

# Duck the music under each DJ link and open up to full level on the last word.
TITLES = ('Tide', 'Switch', 'Siren', 'Quarry', 'Foil', 'Lagoon',
          'Eviction', 'Hologram', 'Retro')
# These play without a DJ link unless a recording is supplied.
SOLO = {'Eviction', 'Hologram', 'Retro'}
DEST = Path('Saved/AudioSource')

def ff(*args):
    job = subprocess.run(['ffmpeg', '-nostdin', '-hide_banner', '-nostats', '-y', *args],
                         capture_output=True, text=True)
    if job.returncode:
        raise ValueError(job.stderr[-700:])
    return job.stderr

def measure(path, filters):
    log = ff('-i', path, '-af', filters + ',loudnorm=print_format=json', '-f', 'null', '-')
    info = json.JSONDecoder().raw_decode(log[log.rindex('{'):])[0]
    return float(info['input_i']), float(info['input_tp'])

def build(folder, title, output=DEST):
    music = folder / 'masters' / (title + '.wav')
    speech = folder / 'fal' / (title.lower() + '.mp3')
    with wave.open(str(music)) as song:
        if (song.getframerate(), song.getnchannels(), song.getsampwidth()) != (48000,2,2):
            raise ValueError('Expected 48 kHz stereo PCM16')
        frames = song.getnframes()
        length = frames/48000
    if not 60 < length < 240:
        raise ValueError('Unexpected song duration')
    bed = 'highpass=f=42,equalizer=f=2300:t=o:w=1.6:g=-1.4'
    gain = -17.5 - measure(music,bed)[0]
    out = output / ('Slop'+title+'.wav')
    if title in SOLO and not speech.exists():
        mix = (f"[0:a]{bed},volume={gain:.3f}dB,afade=t=in:d=0.10,"
               f"afade=t=out:st={length-1.1:.4f}:d=1.1,"
               "alimiter=limit=0.74:attack=5:release=90:level=false:latency=1[out]")
        ff('-i', music, '-filter_complex', mix, '-map', '[out]',
           '-ar', '48000', '-ac', '2', '-c:a', 'pcm_s16le', out)
        return verify(out, title, frames, 0)
    # Use decoded samples, including encoder padding corrections.
    decoded = subprocess.check_output(['ffmpeg','-v','error','-i',speech,'-ar','48000',
                                       '-ac','1','-f','s16le','-'])
    link = len(decoded)/96000
    # Short links leave space for the first verse on vocal tracks.
    if not 3 < link < 16:
        raise ValueError('Unexpected link duration')
    # The mashup's first lyric starts 3.8 s into the master. Allow the DJ
    # and the whole 1.25 s volume ramp to finish before the first word.
    lead_ms = max(0, round((link + 1.1 - 3.8)*1000)) if title == 'Foil' else 0
    length += lead_ms/1000
    booth = ('aresample=48000,highpass=f=115,lowpass=f=10800,'
             'acompressor=threshold=0.16:ratio=2.6:attack=5:release=135,'
             'equalizer=f=2700:t=o:w=1.1:g=1.5,pan=stereo|c0=c0|c1=c0')
    dj = -16.2 - measure(speech,booth)[0]
    # A smooth cosine lift keeps percussion audible around a punchline.
    mix = (f"[0:a]{bed},volume={gain:.3f}dB,afade=t=in:d=0.10,adelay={lead_ms}:all=1,"
           f"volume='0.29+0.355*(1-cos(PI*clip((t-{link-0.22:.3f})/1.25,0,1)))':eval=frame,"
           f"afade=t=out:st={length-1.1:.4f}:d=1.1[bed];"
           f"[1:a]{booth},volume={dj:.3f}dB,afade=t=in:d=0.012,"
           f"afade=t=out:st={link-0.037:.4f}:d=0.035,adelay=180:all=1[voice];"
           "[bed][voice]amix=inputs=2:duration=first:normalize=0,"
           "alimiter=limit=0.74:attack=5:release=90:level=false:latency=1[out]")
    ff('-i', music, '-i', speech, '-filter_complex', mix, '-map','[out]',
       '-ar','48000','-ac','2','-c:a','pcm_s16le',out)
    verify(out, title, round(length*48000), link)

def verify(out, title, frames, link):
    with wave.open(str(out)) as show:
        assert show.getnframes() == frames
    level, peak = measure(out,'anull')
    print(title, round(frames/48000,2), 's /', round(link,2), 's DJ,', level,'LUFS,',peak,'dBTP')
    if not (-19 < level < -16 and peak < -1):
        raise ValueError('Check station headroom')

if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folder', type=Path)
    cli.add_argument('--output', type=Path, default=DEST, help='Write WAVs here for auditioning before import')
    cli.add_argument('--only', nargs='+', choices=TITLES, help='Mix only these programs')
    args = cli.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for item in args.only or TITLES:
        build(args.folder, item, args.output)
