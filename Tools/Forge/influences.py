"""Quantize the four skin weights without moving the head/body boundary."""
import numpy as np

def face(a,m=None):
    mask=np.zeros(len(a.names),bool)
    mask[a.index['head']]=True
    for key in ('mandible','brow0','brow1','upperLip','tongue','cheekR','cheekL'):
        if key in a.index and a.parent[a.index[key]]==a.index['head']:mask[a.index[key]]=True
    return mask[(a.surface() if m is None else m)['joints']]

def quantize(a):
    m=a.surface()
    byte=np.rint(m['weights']*255).astype('i4')
    byte[:,0]+=255-byte.sum(1)
    if 'bind_vital' in m:
        region=face(a)
        target=m['bind_vital']
        correction=target-(byte*region).sum(1)
        rows=np.flatnonzero(correction)
        if len(rows):
            def dominant(group):
                return np.argmax(np.where(group[rows],byte[rows],-1),axis=1)
            byte[rows,dominant(region)]+=correction[rows]
            byte[rows,dominant(~region)]-=correction[rows]
        assert np.array_equal((byte*region).sum(1),target)
    assert byte.min()>=0 and byte.max()<=255 and np.all(byte.sum(1)==255)
    return byte

def preserve(a):
    m=a.surface()
    m['bind_vital']=(quantize(a)*face(a)).sum(1)
