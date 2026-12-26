import sys
from PIL import Image
name=sys.argv[1]; x,y,w,h=map(int,sys.argv[2:6])
im=Image.open(name).convert('RGB')
im.crop((x,y,x+w,y+h)).save(name.replace('.png','_c2.png'))
