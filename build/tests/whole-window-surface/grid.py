import sys
from PIL import Image
im=Image.open(sys.argv[1]).convert('RGB'); W,H=im.size; p=im.load()
def runs(xs):
    o=[]
    for x in xs:
        if o and x-o[-1][-1]==1: o[-1].append(x)
        else: o.append([x])
    return [sum(r)/len(r) for r in o]
def best(n,m,f):
    b=[]
    for j in range(0,m,37):
        r=runs([i for i in range(n) if f(i,j)])
        if len(r)>len(b): b=r
    return b
red=lambda c:c[0]>200 and c[1]<200 and c[2]<200 and c[0]-c[1]>40; blu=lambda c:c[2]>200 and c[0]<200 and c[1]<200 and c[2]-c[0]>40
vx=best(W,H,lambda i,j:red(p[i,j])); hy=best(H,W,lambda i,j:blu(p[j,i]))
d=lambda a:sorted(set(round(b-c,1) for b,c in zip(a[1:],a)))
print('red lines',len(vx),'step',d(vx),'first',vx[:1],'| blue lines',len(hy),'step',d(hy),'first',hy[:1])
