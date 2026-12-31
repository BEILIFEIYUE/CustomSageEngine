#!/usr/bin/env python3
"""CPU reference of the SMAA shaders (EngineCore/.../vulkan/shaders/post_smaa_*.frag).

Runs the same three passes -- edge detection, blending weights, neighbourhood
blending -- on a crop of an image, to check the shader logic against a frame
dump (VK8_DUMP_FRAMES) without the game.  Slow (plain Python), meant for crops.

Usage: smaa_reference.py <image> <x0,y0,x1,y1> <out.png>
Writes out.png, out_edges.png (edge pixels) and out_weights.png (weights x2:
red = horizontal edges, green = vertical edges).
"""
import sys, math
import numpy as np
from PIL import Image

def edges(img, thr=0.1, k=2.0):
    H,W,_=img.shape
    L=img@np.array([0.2126,0.7152,0.0722])
    def l(y,x): return L[min(max(y,0),H-1), min(max(x,0),W-1)]
    E=np.zeros((H,W,2))
    for y in range(H):
        for x in range(W):
            c=l(y,x); dl=abs(c-l(y,x-1)); dt=abs(c-l(y-1,x))
            e=np.array([dl>=thr, dt>=thr],float)
            if e.sum()==0: continue
            md=np.maximum([dl,dt],[abs(c-l(y,x+1)),abs(c-l(y+1,x))])
            md=np.maximum(md,[abs(l(y,x-1)-l(y,x-2)),abs(l(y-1,x)-l(y-2,x))])
            f=md.max()
            e*= (f <= k*np.array([dl,dt]))
            E[y,x]=e
    return E

def linearea(p1,p2,x):
    dx=p2[0]-p1[0]; dy=p2[1]-p1[1]
    x1=x; x2=x+1
    if not ((x1>=p1[0] and x1<p2[0]) or (x2>p1[0] and x2<=p2[0])): return (0.0,0.0)
    y1=p1[1]+dy*(x1-p1[0])/dx; y2=p1[1]+dy*(x2-p1[0])/dx
    if (y1>=0)==(y2>=0) or abs(y1)<1e-4 or abs(y2)<1e-4:
        a=(y1+y2)/2
        return (-a,0.0) if a<0 else (0.0,a)
    xc=-p1[1]*dx/dy+p1[0]; f=xc-math.floor(xc)
    a1=y1*f/2 if xc>p1[0] else 0.0
    a2=y2*(1-f)/2 if xc<p2[0] else 0.0
    a=a1 if abs(a1)>abs(a2) else -a2
    return (abs(a1),abs(a2)) if a<0 else (abs(a2),abs(a1))

def smoothU(d,a1,a2):
    t=min(max(d/32.0,0),1)
    b1=np.sqrt(np.array(a1)*2)*0.5; b2=np.sqrt(np.array(a2)*2)*0.5
    return tuple((b1+(np.array(a1)-b1)*t)+(b2+(np.array(a2)-b2)*t))

def ortho(pat,left,right):
    up,down=0.5,-0.5; d=left+right+1; m=(d/2,0.0)
    if pat==1: return linearea((0,down),m,left) if left<=right else (0,0)
    if pat==2: return linearea(m,(d,down),left) if left>=right else (0,0)
    if pat==3: return smoothU(d,linearea((0,down),m,left),linearea(m,(d,down),left))
    if pat==4: return linearea((0,up),m,left) if left<=right else (0,0)
    if pat in (6,7,14): return linearea((0,up),(d,down),left)
    if pat==8: return linearea(m,(d,up),left) if left>=right else (0,0)
    if pat in (9,11,13): return linearea((0,down),(d,up),left)
    if pat==12: return smoothU(d,linearea((0,up),m,left),linearea(m,(d,up),left))
    return (0,0)

def weights(E,maxs=32):
    H,W,_=E.shape
    def e(y,x):
        if x<0 or y<0 or x>=W or y>=H: return (0.0,0.0)
        return E[y,x]
    Wt=np.zeros((H,W,4))
    for y in range(H):
        for x in range(W):
            ex,ey=e(y,x)
            if ey>0.5:
                dl=dr=0; endL=endR=False
                for i in range(1,maxs+1):
                    qx=x-i; bx=qx+1
                    if e(y,bx)[0]>0.5 or e(y-1,bx)[0]>0.5 or e(y,qx)[1]<0.5: endL=True; break
                    dl=i
                for i in range(1,maxs+1):
                    qx=x+i
                    if e(y,qx)[0]>0.5 or e(y-1,qx)[0]>0.5 or e(y,qx)[1]<0.5: endR=True; break
                    dr=i
                sx=x-dl; ax=x+dr+1; pat=0
                if endL:
                    if e(y,sx)[0]>0.5: pat|=1
                    if e(y-1,sx)[0]>0.5: pat|=4
                if endR:
                    if e(y,ax)[0]>0.5: pat|=2
                    if e(y-1,ax)[0]>0.5: pat|=8
                Wt[y,x,0:2]=ortho(pat,dl,dr)
            if ex>0.5:
                du=dd=0; endU=endD=False
                for i in range(1,maxs+1):
                    qy=y-i; by=qy+1
                    if e(by,x)[1]>0.5 or e(by,x-1)[1]>0.5 or e(qy,x)[0]<0.5: endU=True; break
                    du=i
                for i in range(1,maxs+1):
                    qy=y+i
                    if e(qy,x)[1]>0.5 or e(qy,x-1)[1]>0.5 or e(qy,x)[0]<0.5: endD=True; break
                    dd=i
                sy=y-du; ay=y+dd+1; pat=0
                if endU:
                    if e(sy,x)[1]>0.5: pat|=1
                    if e(sy,x-1)[1]>0.5: pat|=4
                if endD:
                    if e(ay,x)[1]>0.5: pat|=2
                    if e(ay,x-1)[1]>0.5: pat|=8
                Wt[y,x,2:4]=ortho(pat,du,dd)
    return Wt

def bilinear(img,fy,fx):
    H,W,_=img.shape
    x0=int(math.floor(fx)); y0=int(math.floor(fy)); tx=fx-x0; ty=fy-y0
    def g(y,x): return img[min(max(y,0),H-1),min(max(x,0),W-1)]
    return (g(y0,x0)*(1-tx)*(1-ty)+g(y0,x0+1)*tx*(1-ty)+g(y0+1,x0)*(1-tx)*ty+g(y0+1,x0+1)*tx*ty)

def blend(img,Wt):
    H,W,_=img.shape; out=img.copy()
    for y in range(H):
        for x in range(W):
            a=np.array([Wt[y,x+1,3] if x+1<W else 0, Wt[y+1,x,1] if y+1<H else 0, Wt[y,x,2], Wt[y,x,0]])
            if a.sum()<1e-5: continue
            h=max(a[0],a[2])>max(a[1],a[3])
            if h: offs=[(0,a[0]),(0,-a[2])]; w=np.array([a[0],a[2]])
            else: offs=[(a[1],0),(-a[3],0)]; w=np.array([a[1],a[3]])
            w=w/w.sum()
            # pixel centre (y, x) in texel space; bilinear in texel-centre coordinates
            c=w[0]*bilinear(img,y+offs[0][0],x+offs[0][1])+w[1]*bilinear(img,y+offs[1][0],x+offs[1][1])
            out[y,x]=c
    return out

if __name__=='__main__':
    src=sys.argv[1]; box=tuple(int(v) for v in sys.argv[2].split(',')); dst=sys.argv[3]
    img=np.asarray(Image.open(src).convert('RGB').crop(box)).astype(float)/255
    E=edges(img); Wt=weights(E); out=blend(img,Wt)
    Image.fromarray((np.clip(out,0,1)*255+0.5).astype(np.uint8)).save(dst)
    Image.fromarray((E[...,::-1].sum(axis=2)>0).astype(np.uint8)*255).save(dst.replace('.png','_edges.png'))
    wv=np.zeros(img.shape); wv[...,0]=Wt[...,0]+Wt[...,1]; wv[...,1]=Wt[...,2]+Wt[...,3]
    Image.fromarray((np.clip(wv*2,0,1)*255).astype(np.uint8)).save(dst.replace('.png','_weights.png'))
