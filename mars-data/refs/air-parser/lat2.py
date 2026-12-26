import sys
from PIL import Image
import numpy as np
for name in sys.argv[1:]:
    a=np.asarray(Image.open(name).convert('RGB')).astype(float)
    X0,Y0,X1,Y1=1150,900,1400,1300
    reg=a[Y0:Y1,X0:X1]; lum=reg.sum(axis=2)
    dark=lum<120
    ys,xs=np.nonzero(dark)
    sy=Y0+ys
    # surface y
    syf=sy/(3200/2868.0)
    print(name,'dark',len(ys))
    # print histogram of surface y mod 4 and mod 16 rounded
    import collections
    m4=collections.Counter(np.round(syf%4).astype(int)%4)
    print(' surf y mod4 hist',dict(sorted(m4.items())))
    # sample some dark points
    idx=np.argsort(sy)[:10]
    print(' first pts screen', [(int(X0+xs[i]),int(sy[i])) for i in idx])
    # unique screen y runs
    uy=sorted(set(int(Y0+y) for y in ys))
    print(' screen dark rows:',uy[:40])
