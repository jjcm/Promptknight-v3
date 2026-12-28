"""Verify that repainting a world left all replicated data intact."""
import argparse
import json
import hashlib
from pathlib import Path
import shutil
import struct
import zlib

import cv2
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
WORLD=ROOT/'Content/Archipelago'
ART=ROOT/'Art/Islands'
FILES=('Lantern.pni','Copse.pnf','Briar.pnf','Palette.png')


def inspect(folder):
    p=(folder/FILES[0]).read_bytes()
    fmt,n,step,lots=struct.unpack_from('<4sIII',p)
    assert fmt==b'PNI2' and n==1025 and step==18
    offset=16+28*lots
    samples=np.frombuffer(p,offset=offset,dtype=np.uint8).reshape(n,n,step)
    terrain=hashlib.sha256(p[:offset]+samples[:,:,:14].tobytes()).hexdigest()
    cover={}
    for name in FILES[1:3]:
        data=(folder/name).read_bytes()
        stamp,items=struct.unpack_from('<II',data,4)
        assert stamp==zlib.crc32(p),name
        cover[name]=dict(count=items,sha256=hashlib.sha256(data[:4]+data[8:]).hexdigest())
    return dict(plots=lots,terrain=terrain,cover=cover)


def compare(first,second,dest):
    a,b=inspect(first),inspect(second)
    assert a==b,(a,b)
    data=[]
    for folder in (first,second):
        image=cv2.imread(str(folder/'Palette.png'),cv2.IMREAD_UNCHANGED)
        assert image.dtype==np.uint8 and image.shape[2]==4
        size=len(image)
        data.append(image)
    old,new=data
    assert old.shape==new.shape and size==new.shape[1]
    movement=cv2.absdiff(old,new)
    delta=movement[:,:,:3].max(axis=2)
    a.update(size=size,colour_delta_quantiles_50_95_99_100=np.round(np.percentile(delta,[50,95,99,100]),1).tolist(),
             path_changed_pixels=int(np.count_nonzero(movement[:,:,3])),
             path_area_m2=[round(float(img[:,:,3].sum())*(3840/size)**2/255,1) for img in data])
    dest.mkdir(exist_ok=True,parents=True)
    (dest/'delta.json').write_text(json.dumps(a,indent=2)+'\n')
    print(json.dumps(a))
    pairs=[]
    for coord in [(1174,915),(291,-1459),(-977,1171),(-1100,-410),(0,-1240),(830,30)]:
        x,y=np.rint((np.array(coord)+1920)*size/3840).astype(int)
        row=[]
        for img in data:
            rgb=img[y-96:y+96,x-96:x+96,:3]
            # The authored palette stores linear values for the material.
            tile=np.uint8(255*(rgb.astype('f')/255)**(1/2.2))
            row.append(cv2.resize(tile,(288,288),interpolation=cv2.INTER_CUBIC))
        pairs.append(np.hstack(row))
    grid=np.vstack([np.hstack(pairs[j:j+2])for j in range(0,len(pairs),2)])
    assert cv2.imwrite(str(dest/'study.jpg'),grid,[cv2.IMWRITE_JPEG_QUALITY,96])


def main():
    cli=argparse.ArgumentParser()
    cli.add_argument('folder',type=Path)
    cli.add_argument('--reference',type=Path)
    cli.add_argument('--install',action='store_true')
    args=cli.parse_args()
    folder=args.folder.resolve()
    current=args.reference or folder/'Prior'
    if not args.reference and not current.exists():
        current.mkdir()
        for name in FILES:shutil.copyfile((ART if name=='Palette.png' else WORLD)/name,current/name)
    compare(current,folder,folder)
    if args.install:
        assert inspect(WORLD)==inspect(folder)
        for name in FILES:
            target=(ART if name=='Palette.png' else WORLD)/name
            before=target.with_suffix('.staged')
            shutil.copyfile(folder/name,before)
            before.replace(target)


if __name__=='__main__':main()
