"""Pack the capture stage's five grip distance fields for Unreal's live replay."""
import struct
from pathlib import Path
from mechanism import TRAVEL
import numpy as np
import palmfit

def pack(dest,full=False):
    with open(dest,'wb') as out:
        out.write(b'PND2')
        for g in range(5):
            out.write(TRAVEL[g].astype('<f4').tobytes())
        for i in range(15):
            f=palmfit.Shell(i//3,part=i%3,full=True) if full else palmfit.part(i//3,i%3)
            field=np.clip(np.rint(f.field*16),-128,127).astype('i1')
            if field.min()<=-128:raise ValueError('Need more negative range')
            out.write(struct.pack('<3if3f',*field.shape,f.step,*f.start))
            out.write(field.tobytes())
if __name__=='__main__':
    import sys
    pack(Path(sys.argv[1]),'--complete' in sys.argv)
