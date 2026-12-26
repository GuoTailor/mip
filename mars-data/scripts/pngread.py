import struct,zlib
def load(p):
    d=open(p,'rb').read(); assert d[:8]==b'\x89PNG\r\n\x1a\n'
    i=8; idat=b''
    while i<len(d):
        n,=struct.unpack('>I',d[i:i+4]); t=d[i+4:i+8]; c=d[i+8:i+8+n]; i+=12+n
        if t==b'IHDR': w,h,bd,ct,_,_,_=struct.unpack('>IIBBBBB',c); assert bd==8 and ct==2 and _==0
        elif t==b'IDAT': idat+=c
    raw=zlib.decompress(idat); stride=w*3+1
    assert len(raw)==stride*h
    px=raw  # rows have filter0
    def get(x,y):
        o=y*stride+1+x*3; return (px[o],px[o+1],px[o+2])
    return w,h,get
