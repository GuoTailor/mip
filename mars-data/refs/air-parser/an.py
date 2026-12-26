import sys
from PIL import Image
name=sys.argv[1]
im=Image.open(name).convert('RGB')
im.resize((450,1000)).save(name.replace('.png','_small.png'))
im.crop((1150,900,1400,1300)).save(name.replace('.png','_crop.png'))
