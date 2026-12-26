import sys
from PIL import Image
import numpy as np
name=sys.argv[1]; sy=int(sys.argv[2]); x0=int(sys.argv[3]); x1=int(sys.argv[4])
a=np.asarray(Image.open(name).convert('RGB')).astype(int)
row=a[sy,x0:x1]
# find pixels differing from local median/running neighbors significantly
print(name,'row',sy)
s=' '.join('%02x%02x%02x'%tuple(p) for p in row)
print(s[:1500])
