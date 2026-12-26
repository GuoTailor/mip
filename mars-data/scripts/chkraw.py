import sys
p=sys.argv[1]; d=open(p,'rb').read(); stride=5312
def px(x,y):
    o=y*stride+x*4; return (d[o+2],d[o+1],d[o],d[o+3])
pts=[('bell',600,850),('bell_m',636,850),('bright',890,850),('bright_m',912,1000),('vol',1170,850),('vol_m',1186,1000),('media',1170,300),('media_m',1185,300),('btn2',500,1400),('btn3',740,1400),('btn4',1000,1400),('btn4_m',1150,1400),('bg',300,100)]
print(' '.join(f"{n}={px(x,y)}" for n,x,y in pts))
