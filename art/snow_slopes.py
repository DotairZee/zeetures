"""snow_slopes.py BACKGROUND.png OUT.npz [HEIGHT [crop]]: how each part of the painting slopes and how far off it is.

Runs two small models on this computer, over overlapping tiles:
 - Metric3D v2 small (surface normals, depth): models/metric3d.onnx
 - Depth Anything V2 small (depth, finer edges): models/da2.onnx
Nothing is sent anywhere. HEIGHT: how far down (980); crop: a piece of the
painting, which does not repeat across.
"""
import sys, time
import numpy as np, onnxruntime as ort
from PIL import Image
Image.MAX_IMAGE_PIXELS=None
im=Image.open(sys.argv[1]).convert('RGB'); WRAP=len(sys.argv)<5 or sys.argv[4]!='crop'; Y1=int(sys.argv[3]) if len(sys.argv)>3 else 980
a=np.asarray(im,np.float32)[:Y1]; H,W=a.shape[:2]
o=ort.SessionOptions(); o.intra_op_num_threads=6
def win(h,w):
    f=lambda n:np.minimum(np.linspace(0,1,n),np.linspace(1,0,n))*2+.02
    return np.outer(f(h),f(w)).astype(np.float32)
def starts(n,t,s): return sorted(set(list(range(0,max(1,n-t),s))+[max(0,n-t)]))
t0=time.time()
m=ort.InferenceSession('models/metric3d.onnx',o,providers=['CPUExecutionProvider'])
print([(i.name,i.shape,i.type) for i in m.get_inputs()],[(i.name,i.shape) for i in m.get_outputs()])
N=np.zeros((H,W,3),np.float32); C=np.zeros((H,W),np.float32); D=np.zeros((H,W),np.float32)
for (th,tw) in ((616,1064),(392,672)):          # two sizes: the whole scene, and the detail
    for y in starts(H,th,th*2//3):
        for x in (range(0,W,tw//2) if WRAP else starts(W,tw,tw//2)):
            ix=np.arange(x,x+tw)%W
            t=a[y:y+th][:,ix].transpose(2,0,1)[None]
            r=dict(zip([q.name for q in m.get_outputs()],m.run(None,{m.get_inputs()[0].name:t})))
            n=np.squeeze(r['predicted_normal']); n=n.transpose(1,2,0) if n.shape[0]==3 else n
            d=np.squeeze(r['predicted_depth']); w=win(th,tw)
            L=np.log(np.maximum(d,1e-3))
            if C[y:y+th][:,ix].max()>0:          # the same scale as what is there already
                k=C[y:y+th][:,ix]; s=k>0; L+=np.median((D[y:y+th][:,ix][s]/k[s])-L[s])
            N[y:y+th,ix]+=n*w[...,None]; D[y:y+th,ix]+=L*w; C[y:y+th,ix]+=w
N/=np.linalg.norm(N,axis=-1,keepdims=True)+1e-6; D/=C; print('normals',time.time()-t0)
m=ort.InferenceSession('models/da2.onnx',o,providers=['CPUExecutionProvider'])
print([(i.name,i.shape) for i in m.get_inputs()])
mean=np.array([.485,.456,.406],np.float32); std=np.array([.229,.224,.225],np.float32)
P=np.zeros((H,W),np.float32); C=np.zeros((H,W),np.float32); th,tw=952,952
for y in starts(H,th,th):
    for x in (range(0,W,tw//2) if WRAP else starts(W,tw,tw//2)):
        ix=np.arange(x,x+tw)%W
        t=((a[y:y+th][:,ix]/255-mean)/std).transpose(2,0,1)[None]
        d=np.squeeze(m.run(None,{m.get_inputs()[0].name:t})[0]); w=win(th,tw)
        d=(d-np.median(d))/(d.std()+1e-6)
        k=C[y:y+th][:,ix]; s=k>.2
        if s.sum()>1000:
            g=P[y:y+th][:,ix][s]/k[s]; A=np.stack([d[s],np.ones(s.sum())],1); c,_,_,_=np.linalg.lstsq(A[::50],g[::50],rcond=None); c[0]=np.clip(c[0],.4,2.5); d=d*c[0]+np.median(g-d[s]*c[0])
        P[y:y+th,ix]+=d*w; C[y:y+th,ix]+=w
P/=C; print('depth',time.time()-t0)
np.savez_compressed(sys.argv[2],n=(N*127).astype(np.int8),logd=D.astype(np.float16),disp=P.astype(np.float16))
