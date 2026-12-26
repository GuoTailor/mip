import sys
W,H,STRIDE=1320,2868,5312
data=open(sys.argv[1],'rb').read()
mask=bytearray(W*H)
for y in range(H):
    row=data[y*STRIDE:y*STRIDE+W*4]
    a=row[3::4]
    # mark non-255
    base=y*W
    for x in range(W):
        if a[x]!=255: mask[base+x]=1
# scanline runs, union-find merge by overlap with previous row
parent=[]
def find(i):
    while parent[i]!=i:
        parent[i]=parent[parent[i]]; i=parent[i]
    return i
def union(a,b):
    ra,rb=find(a),find(b)
    if ra!=rb: parent[rb]=ra
runs=[]  # per row list of (x0,x1,id)
prev=[]
for y in range(H):
    cur=[]
    base=y*W
    x=0
    while x<W:
        if mask[base+x]:
            x0=x
            while x<W and mask[base+x]: x+=1
            x1=x-1
            rid=len(parent); parent.append(rid)
            runs.append([x0,y,x1,y,rid])
            for (px0,px1,pid) in prev:
                if px0<=x1 and x0<=px1: union(rid,pid)
            cur.append((x0,x1,rid))
        else: x+=1
    prev=cur
from collections import defaultdict
groups=defaultdict(list)
for r in runs: groups[find(r[4])].append(r)
out=[]
for g in groups.values():
    x0=min(r[0] for r in g); y0=min(r[1] for r in g)
    x1=max(r[2] for r in g); y1=max(r[3] for r in g)
    # sample center and most common color via runs pixels
    cx=(x0+x1)//2; cy=(y0+y1)//2
    o=cy*STRIDE+cx*4
    col=(data[o+2],data[o+1],data[o],data[o+3])
    # pixel count quickly from runs
    cnt=sum(r[2]-r[0]+1 for r in g)
    out.append((cnt,x0,y0,x1,y1,col))
out.sort(key=lambda t:-t[0])
print("components",len(out))
for cnt,x0,y0,x1,y1,col in out:
    if cnt>=20: print(f"{cnt:6d} ({x0},{y0})-({x1},{y1}) {x1-x0+1}x{y1-y0+1} rgba{col}")
