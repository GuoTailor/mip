import sys
from PIL import Image
import numpy as np
name=sys.argv[1]
a=np.asarray(Image.open(name).convert('RGB')).astype(float)
X0,Y0,X1,Y1=1150,900,1400,1300
reg=a[Y0:Y1,X0:X1]; lum=reg.sum(axis=2)
dark=(lum<150).astype(float)
# column projection: sum over y; find periodicity via autocorr
col=dark.sum(axis=0); row=dark.sum(axis=1)
def periods(v,lo,hi):
    v=v-v.mean()
    ac=np.correlate(v,v,'full')[len(v)-1:]
    ac=ac/ac[0]
    peaks=[]
    for k in range(lo,hi):
        if ac[k]>ac[k-1] and ac[k]>ac[k+1] and ac[k]>0.2:
            peaks.append((k,round(float(ac[k]),2)))
    return peaks
print(name,'col period peaks',periods(col,8,40))
print(name,'row period peaks',periods(row,2,20))
# print first 60 values of row projection
print('row proj', [int(x) for x in row[:60]])
print('col proj', [int(x) for x in col[:70]])
