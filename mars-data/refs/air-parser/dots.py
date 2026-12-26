import sys
from PIL import Image
import numpy as np
for name in sys.argv[1:]:
    im=Image.open(name).convert('RGB')
    a=np.asarray(im).astype(float)
    # region right of card, around y 900..1300, x 1150..1420
    reg=a[900:1300,1150:1420]
    lum=reg.sum(axis=2)
    # darkness: fraction of pixels below 120
    dark=(lum<120).mean()
    # high-frequency vertical stripe metric: variance of column means after removing smooth
    col=reg.mean(axis=(0,2))
    hf=np.abs(np.diff(col)).mean()
    # 16-ish px periodic? row-wise dark fraction in region
    print(name, 'darkfrac', round(dark,4), 'col_hf', round(hf,2), 'lum mean', round(lum.mean(),1))
