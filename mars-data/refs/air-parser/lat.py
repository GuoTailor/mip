import sys
from PIL import Image
import numpy as np
name=sys.argv[1]
a=np.asarray(Image.open(name).convert('RGB')).astype(float)
# screen crop
X0,Y0,X1,Y1=1150,900,1400,1300
reg=a[Y0:Y1,X0:X1]; lum=reg.sum(axis=2)
dark=lum<120
print(name,'dark count',dark.sum())
# columns/rows with dark
cols=dark.sum(axis=0); rows=dark.sum(axis=1)
cx=[i for i,v in enumerate(cols) if v>=8]
rx=[i for i,v in enumerate(rows) if v>=20]
print('dark cols(screen x abs):',cx[:40])
print('dark rows(screen y abs):',rx[:40])
# map to surface coords
sx=[round((X0+i)/ (1440/1320.0),1) for i in cx[:20]]
sy=[round((Y0+i)/ (3200/2868.0),1) for i in rx[:20]]
print('surface x:',sx)
print('surface y:',sy)
