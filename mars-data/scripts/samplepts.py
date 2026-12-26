import sys
p=sys.argv[1]
d=open(p,'rb').read(); stride=5312
def px(x,y):
    o=y*stride+x*4; return (d[o+2],d[o+1],d[o],d[o+3])
pts=[('bell_art',600,900),('bell_854',600,854),('bright_art',890,850),('bright_other',890,1200),('bright_1100',890,1100),('bright_1110',890,1110),('vol_art',1170,850),('vol_other',1170,1200),('btn2_art',500,1400),('btn2_left',300,1400),('btn3_art',740,1400),('btn4_art',1000,1400),('media_art',1170,300),('card_tl',300,400),('card_tl2',700,400),('home_center',660,1500)]
print(' '.join(f"{n}={px(x,y)}" for n,x,y in pts))
