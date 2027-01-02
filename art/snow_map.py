#!/usr/bin/env python3
"""snow_map.py DATA OUT.png: the map of where snow lies on Creatures 2's background, for the game to read.

DATA holds places.raw (the game's own, with OPENC2E_DUMP_SNOW_PLACES), surface-maps.npz and valley-maps.npz
(snow_slopes.py: the surface, and x 1400-4700 down to y 2000), and floors.json (the valley's floors, each a list
of [x, y], from the game's rooms). OUT is as big as the painting down to y 2000; each pixel's
  red:   how deep the snow must be before it lies there (0 at the first flakes, 254 at the deepest, 255 never)
  green: how bright it is there (upper five bits) and how far off it is painted (lower three); the light on the
         paint itself is added by the shader
  blue:  how far out in the snow the place is, for the objects that stand there
The game's is art/sprites/snow/eden.png; OPENC2E_SNOW_MAP names another to try. It is worked out from the
player's painting but holds none of it: how deep, how bright, and how far, no colors (shipped by the owner's
decision, 2027-01-01). With another painting, PictureEffects.cpp's PAINTING must change, too.

Snow lies on faces that slope up, on ledges, and on the lit
tops of leaves, and not under what overhangs. What is drawn by hand is at the top, in the painting's pixels.
"""
import sys, json, time
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
W, H, MAPH = 8352, 2400, 2000
# --- drawn by hand -----------------------------------------------------------------
VALLEY=[(2240,0),(2240,1080),(2270,1110),(2230,1150),(2260,1290),(2310,1325),(2320,1480),(2340,1500),(2330,1530),(2270,1580),(2250,1720),(2420,1765),(2640,1765),(2620,1800),(2560,1850),(2520,1940),(2520,2000),
 (4010,2000),(4000,1700),(3950,1600),(4000,1545),(4000,1395),(3900,1340),(3880,1165),(3890,1000),(3900,0)]
WATER=[[(2447,792),(2478,792),(2527,880),(2562,960),(2602,1060),(2642,1165),(2628,1060),(2600,960),(2564,866),(2578,864),(2622,920),(2652,1000),(2674,1080),(2694,1160),(2718,1250),(2738,1360),(2752,1470),(2758,1600),(2580,1600),(2576,1440),(2556,1340),(2538,1150),(2517,1010),(2497,910)],
 [(3462,968),(3478,968),(3474,1090),(3446,1170),(3424,1200),(3412,1345),(3372,1345),(3384,1200),(3408,1110),(3438,1020)],
 [(2600,1700),(2640,1735),(2690,1762),(2872,1806),(2892,1832),(2866,2000),(3060,2000),(3070,1850),(3180,1785),(3330,1745),(3330,1710)]]
# leaves that hang over the edge of the waterfall, and are not water (late, 2027-01-02)
LEAVES=[[(2635,1085),(2652,1064),(2668,1056),(2700,1060),(2740,1180),(2705,1195),(2688,1178),(2668,1165),(2650,1138),(2643,1105)]]
# under the two seas' surface, and in the rock beside them: x from, x to, the surface
SEAS=[(0,1500,684),(6300,W,694)]
GLASS=[[(2455,1560),(2500,1552),(2900,1588),(3330,1604),(3460,1612),(3545,1660),(3535,1745),(3300,1750),(2900,1735),(2455,1700)],
 [(3655,1548),(3655,1475),(3700,1440),(3783,1412),(4030,1408),(4030,1548)]]
GLASSTOP=[[(2505,1562),(2640,1572),(2880,1586)],[(2925,1592),(3270,1605)],[(3330,1606),(3455,1614)],[(3672,1457),(3705,1438),(3745,1422),(3785,1414),(4010,1411)]]
ROOMS=[[(3272,1402),(3330,1372),(3440,1372),(3500,1405),(3535,1540),(3255,1540)],[(3105,1852),(3180,1815),(3350,1815),(3425,1850),(3460,2000),(3075,2000)]]
WARM=[[(7578,390),(7560,760),(8060,760),(8000,450),(7945,165),(7915,190),(7825,560),(7700,570),(7640,540),(7590,520)]]   # the crater
# what the trace of the clouds would take for sky: the mountain, the dunes
LAND=[[(3270,440),(3541,100),(3606,138),(3699,36),(3800,20),(3939,2),(4029,42),(4134,148),(4365,370),(4365,620),(3270,620)],
 [(4880,412),(4960,418),(5094,448),(5250,480),(5424,512),(5568,505),(5700,505),(5850,512),(6153,588),(6330,648),(6330,700),(4880,700)]]
# out of the snow: the dead tree's hollow, and its trunk under the platform; what is under the ground at the volcano
DRY=[[(4080,394),(4137,394),(4141,597),(4075,597)],[(5938,330),(5965,312),(6005,305),(6040,330),(6052,380),(6050,462),(5940,462)],[(5840,472),(6160,472),(6170,640),(5840,640)],[(8110,700),(8352,712),(8352,980),(8060,980)],[(7200,712),(7780,712),(7780,980),(7200,980)]]
# -----------------------------------------------------------------------------------
LEVELS=(np.arange(12)+.5)/12
ss=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
t0=time.time()
def say(*a): print(f'{time.time()-t0:5.1f}',*a,flush=True)

def region(name,bg,n,disp,sky,water,opening,near,hand,rough,wrap,hand2=None):
    """when snow lies on each pixel here (0-1, 1 never), how bright it is, and how open it is"""
    h,w=bg.shape[:2]; mode=('nearest','wrap' if wrap else 'nearest')
    blur=lambda a,s:nd.gaussian_filter(a,s,mode=mode,truncate=3)
    rng=np.random.default_rng(7)
    def noise(sx,sy): k=blur(rng.standard_normal((h,w)).astype(np.float32),(sy,sx)); return np.clip(k/k.std()/3+.5,0,1)
    L=bg@np.array([.3,.59,.11],np.float32); up=-n[...,1]
    body=opening*(1-hand)*(~sky)*(1-water)*ss(.012,.06,blur(L,5))
    hi,lo=bg.max(-1),bg.min(-1); g=ss(-.02,.04,bg[...,1]-np.maximum(bg[...,0]*.97,bg[...,2]))*ss(.08,.25,(hi-lo)/np.maximum(hi,1e-3))
    leaf=ss(.25,.6,blur(g,5))
    tex=blur(np.abs(L-blur(L,2)),5)
    canopy=np.clip(ss(.018,.04,tex)*(1-ss(.3,.6,near))*(1-ss(.35,.6,up))+leaf,0,1)
    nz=noise(9,4)*.5+noise(3,2)*.3+noise(40,16)*.2; rel=blur(L,1.3)-blur(L,8)
    slope=up+((nz-.5)*.34+np.clip(rel*1.6,-.16,.16))*(.25+.75*ss(.08,.3,up))
    if wrap:                                 # (the mountain is steeper than it looks: its ribs stay bare)
        mt=nd.gaussian_filter(hand2,8); slope=slope-mt*(.20-np.clip((blur(L,2)-blur(L,14))*3.2,-.35,.25))
    # steep rock: what catches the light from above between its cracks
    grit=rough*ss(.03,.10,blur(L,1)-blur(np.roll(L,6,0),2.5)+(nz-.5)*.04)*ss(-.30,.1,up)*(1-canopy)
    def ledge(k):
        a=np.roll(disp,k,0); a[:k]=disp[:k]; s=np.roll(sky,k,0); s[:k]=False; return (disp-a>.34)|(s&~sky)
    depth_in=nd.distance_transform_edt(hand2>.5) if wrap else None
    ledges=[ledge(k) for k in range(1,9)]; lump=noise(7,9); edgeup=ss(-.35,.05,up)*(1-canopy*.9)
    # (along the mountain's ridges, in drifts: here wide, there none)
    rim=ss(.35,.8,noise(7,5)*.45+noise(24,20)*.55)*2.4 if wrap else 1
    say(name,'faces and ledges')
    crown=np.zeros((h,w),np.float32); c=np.zeros(w,np.float32); lf=leaf>.4
    for y in range(h): c=np.where(lf[y],c+1,np.maximum(0,c-3)); crown[y]=c
    crown=1-ss(40,330,blur(crown,(4,16)))
    k=noise(4,3); patch=noise(26,14); b3=blur(L,3)
    d1=blur(L-np.minimum(np.roll(L,3,0),b3),.7); heap=b3-np.roll(b3,9,0); dim=ss(.05,.14,blur(L,1)); own=ss(.10,.30,blur(g*(L>.04),2))
    # (big smooth leaves, a fern's and a palm's: lighter than what is a little above and below)
    b2=blur(L,1.6); broad=b2-np.minimum(np.roll(b2,8,0),np.roll(b2,-8,0))
    total=np.zeros((h,w),np.float32)
    for A in LEVELS:
        A=float(A); t=.82-.52*A
        face=ss(t-.05,t+.13,slope)*(1-canopy*.85)
        rock=grit*ss(.35,.95,A+(patch-.5)*.5)
        deep=1.2+A*(1.5+5.5*lump)*(.35+.65*near); edge=np.zeros((h,w),np.float32)
        for i,l in enumerate(ledges): edge=np.maximum(edge,l*np.clip(deep-i,0,1))
        edge*=edgeup*ss(0,.15,A)
        if wrap: edge=np.where(hand2>.5,edge*ss(.35,.65,rim*(.4+.6*A)*(1-np.clip(depth_in/7,0,1))),edge)
        one=ss(.0,.06,d1-.095+.05*A+.055*crown+(k-.5)*.05+(patch-.5)*.10)*ss(.10,.22,L)
        hp=ss(.015,.07,heap-.06-.012*(1-near)+.05*A+.03*crown+(patch-.5)*.08)*dim*.95
        big=ss(.0,.05,broad-.11+.07*A+(patch-.5)*.07+(k-.5)*.04)*ss(.06,.16,L)*ss(.45,.8,near)
        clump=np.maximum(one,np.maximum(hp,big)*np.maximum(own,1-leaf))*canopy*(.35+.65*crown)
        total+=np.maximum.reduce([face,rock,edge,clump])*body*ss(0,.12,A+(patch-.5)*.1)>.5
    say(name,'how deep')
    when=1-total/len(LEVELS)
    # (none on what hangs or stands thin and upright: a lift's ropes, poles)
    m=nd.uniform_filter1d(bg,31,axis=0); dev=nd.uniform_filter1d(np.abs(bg-m).sum(-1),31,axis=0)
    con=np.minimum.reduce([np.maximum(np.abs(m-np.roll(m,k,1)).sum(-1),np.abs(m-np.roll(m,k+2,1)).sum(-1)) for k in (4,-6)]); thin=(con>.2)&(dev<.6*con)&(near>.5)
    thin=nd.binary_opening(thin,np.ones((25,1))); thin=nd.binary_dilation(thin,np.ones((3,3))); when[thin]=1; say(name,f'thin and upright: {thin.mean():.2%}')
    # brightness: the slope's own light, the shade around, the haze far off
    # (and the shade a nearer thing throws on what is close behind it, so that one stands out from the other)
    sh=ss(.03,.34,blur(L,40)); ao=ss(.04,.7,np.maximum(blur(disp,5)-disp,(blur(disp,16)-disp)*.8))
    lit=.66+(up-.45)*.42-n[...,0]*.20+(nz-.5)*.08+np.clip((blur(L,5)-blur(L,30))*1.1,-.16,.16)
    bright=np.clip(lit*(.50+.50*sh)*(1-.45*ao),0,1)
    return when,bright

def crest(bg,P,band=34,steep=5):
    """the mountain's edge against the sky as it is painted, near the rough outline P: for each column the height where
    the sky's deep blue gives way to rock, all along at once, so that it does not jump"""
    x0,x1=P[0][0]-30,P[-1][0]+20; xs=np.arange(x0,x1); g=np.interp(xs,*zip(*P)); g=np.where(xs<P[0][0],P[0][1]+(P[0][0]-xs)*1.25,np.where(xs>P[-1][0],P[-1][1]+(xs-P[-1][0])*.96,g))
    Y=560; im=bg[:Y,x0:x1]; blue=nd.gaussian_filter((im[...,2]-im[...,0])/(im.max(-1)+.004),(.6,1.2)); c=np.cumsum(np.pad(blue,((9,8),(0,0)),'edge'),0)
    i=np.arange(Y)+8; s=(2*c[i]-c[i-7]-c[i+7])/7; s[np.abs(np.arange(Y)[:,None]-g[None])>band]=-9
    best=s[:,0].copy(); back=np.zeros((Y,len(xs)),np.int8)
    for j in range(1,len(xs)):
        k=np.stack([nd.shift(best,d,order=0,cval=-1e9)-.012*abs(d)**1.2 for d in range(-steep,steep+1)]); a=k.argmax(0); best=k.max(0)+s[:,j]; back[:,j]=a-steep
    y=np.zeros(len(xs)); y[-1]=best.argmax()
    for j in range(len(xs)-1,0,-1): y[j-1]=y[j]-back[int(y[j]),j]
    # (its two feet are behind trees and the ruin: straight on from what is seen of it)
    for a,b,end in ((3292,3352,xs<3292),(4262,4322,xs>4322)): m=(xs>=a)&(xs<b); y[end]=np.polyval(np.polyfit(xs[m],y[m],1),xs[end])
    y=nd.median_filter(y,7,mode='nearest')
    return [(int(x),float(v)) for x,v in zip(xs,y+1.5)]

def posts(disp,x,y0,up=14):
    """what stands in front of the snow on a floor: for each pixel up to `up` above its line, whether it is part of a
    railing's post, a hanging rope or a trunk, which goes on up from there, and is narrow"""
    h=disp.shape[0]; iy=np.rint(y0).astype(int); at=lambda k:disp[np.clip(iy-k,0,h-1),x]
    F=nd.median_filter(np.median([at(k) for k in (-5,-4,-3,-2)],0),61); near=np.array([at(k) for k in range(up+5)])>F-.45
    run=np.zeros_like(near); run[-1]=near[-1]
    for k in range(up+3,-1,-1): run[k]=near[k]&nd.maximum_filter1d(run[k+1],3)
    wide=np.array([nd.binary_opening(r,np.ones(37)) for r in run]); return nd.binary_dilation(run&~wide,np.ones((1,3)))&near

def main(data,out):
    raw=np.fromfile(data+'/places.raw',np.uint8); bg=raw[:W*H*3].reshape(H,W,3)[:MAPH].astype(np.float32)/255
    places=raw[W*H*3:W*H*4].reshape(H,W)[:MAPH]; outd=raw[W*H*4:].reshape(H,W)[:MAPH].astype(np.float32)/255
    sky0=(places&1)>0; water0=(places&2)>0; fall=(places&4)>0
    def area(polys,x0,w,h,soft=0):
        m=Image.new('L',(w,h),0)
        for p in polys: ImageDraw.Draw(m).polygon([(x-x0,y) for x,y in p],fill=255)
        a=np.asarray(m,np.float32)/255; return nd.gaussian_filter(a,soft) if soft else a
    def clouds(im,sky,disp,farv,wrap,land):       # the sky as the game traces it, and the clouds and mist it leaves out
        r,g,b=(im*255).transpose(2,0,1); mx=im.max(-1)*255; mn=im.min(-1)*255
        col=(im.mean(-1)*255>90)&(b+20>=g)&(b>70)&~((g>r+8)&(g>b+6)); cloud=(mn>105)&(mx-mn<70)&(b+6>=r); far=disp<farv+.6
        bl=lambda a,s:nd.gaussian_filter(a,s,mode=('nearest','wrap' if wrap else 'nearest'),truncate=3)
        w=bl(sky.astype(np.float32),50)+1e-4; mean=np.stack([bl(im[...,c]*sky,50)/w for c in range(3)],-1)
        s=sky|(col&(bl(sky.astype(np.float32),60)>.02)&(np.abs(im-mean).sum(-1)*255<48)); m=(cloud|s)&far
        l,_=nd.label(m); k=np.unique(l[sky&m]); s=sky|np.isin(l,k[k>0])
        s&=~land|((b>r*np.where(np.arange(r.shape[1])>(4500 if wrap else 1e9),1.12,2.45)))   # (the game's own trace has them as sky too: theirs is the deeper blue)
        l,_=nd.label(s); z=np.bincount(l.ravel()); s&=z[l]>=300          # (no holes in the hills)
        l,_=nd.label(~s); z=np.bincount(l.ravel()); return s|((z[l]<700)&~s)   # (nor specks in the sky)
    LAND[0]=crest(bg,LAND[0][:9])+[(4388,620),(3240,620)]
    def surface():
        Y=980; im=bg[:Y]; z=np.load(data+'/surface-maps.npz'); n=z['n'].astype(np.float32)/127; disp=z['disp'].astype(np.float32)
        k=np.where(sky0[:Y],1.,1e-5).astype(np.float32); wr=lambda a:nd.gaussian_filter(a,(200,260),mode=('nearest','wrap'),truncate=2)
        farv=wr(disp*k)/wr(k); land=area(LAND,0,W,Y)>.5; say('sky within the land',(sky0[:Y]&land).sum()/land.sum()); sky=clouds(im,sky0[:Y],disp,farv,True,land)&~water0[:Y]; near=ss(.25,2.2,disp-farv); say('surface: sky')
        f=fall[:Y].copy(); f[:,2240:3900]|=~water0[:Y,2240:3900]; o=outd[:Y].copy(); o[:,1950:4090]=1
        # passed down each column from the open air: on over what slopes, a little way down what is upright,
        # and hardly at all under an overhang
        sup=nd.gaussian_filter(-n[...,1],2,mode=('nearest','wrap')); d=np.zeros((Y,W),np.float32); c=np.zeros(W,np.float32)
        rag=nd.gaussian_filter(np.random.default_rng(3).standard_normal((Y,W)).astype(np.float32),(10,30),mode=('nearest','wrap')); rag=np.clip(rag/rag.std()/3+.5,0,1)
        front=(near>.8)&~((np.arange(W)>1950)&(np.arange(W)<4090))[None]
        for y in range(Y):
            a=max(0,y-4); drop=(disp[a]-disp[y]>.35)&~sky[a]
            c=np.where(drop,c*.55,c)-np.where(front[y],.035+.05*rag[y],np.where(sup[y]>.2,.0012,np.where(sup[y]>.06,.006,.018+.03*rag[y]))); c=np.where(f[y],1,np.clip(c,0,1)); d[y]=c
        b9=nd.gaussian_filter(d,(1.5,9),mode=('nearest','wrap')); skyn=nd.gaussian_filter(sky.astype(np.float32),60,mode=('nearest','wrap'),truncate=3)
        # (at the valley's two sides the snow blows in a little way, raggedly)
        x=np.arange(W,dtype=np.float32)[None]; rag=nd.gaussian_filter(rag,(22,12)); rag=(rag-.5)/rag.std()/5; side=np.minimum(ss(2110,2240,x+rag*110-60*(np.arange(Y)>740)[:,None]),1-ss(3900,4000,x+rag*110)); below=(np.arange(Y)>560)[:,None]
        b9=np.where(below&(x>1950)&(x<4090),np.where((x>=2240)&(x<=3900),side,np.maximum(side,b9)),b9)
        past=(x>3900)&(x<4880)&(np.arange(Y)<600)[:,None]&(nd.maximum_filter(disp,5)<3); o[past]=1     # (what is seen past the ruin)
        op=np.maximum(ss(.15,.7,b9),(1-ss(.35,.7,near))*((skyn>.002)|past))*ss(.3,.6,o)
        r=region('surface',im,n,disp,sky,water0[:Y].astype(np.float32),op,near,area(WARM+DRY,0,W,Y,4),0,True,area(LAND[:1],0,W,Y))
        far=np.where(area(LAND[:1],0,W,Y)>.5,1,np.where(area(LAND[1:],0,W,Y)>.5,np.maximum(.25,(1-near)*.8),1-near))
        # on the first floor or ground under the open sky, all along the world
        when,bright=r; fx=np.arange(W); s0=np.argmin(fall[:960],0); s0[fall[:960].all(0)]=0; ok=(s0>20)&~water0[np.clip(s0+3,0,959),fx]&(np.abs(np.roll(s0,-6)-np.roll(s0,6))<=18)&(area(WARM+DRY[1:],0,W,Y)[np.clip(s0-3,0,Y-1),fx]<.5)
        rng=np.random.default_rng(5); ln=lambda s:(lambda k:np.clip(k/k.std()/3+.5,0,1))(nd.gaussian_filter1d(rng.standard_normal(W),s,mode='wrap')); n1,n2,n3=ln(12),ln(26),ln(3)
        pm=posts(disp,fx,s0.astype(np.float32)); deep=8*(.66+.55*n1)
        for k in range(-1,13):
            on=ok&(k<=deep)&~(pm[k] if 0<=k<len(pm) else np.zeros(W,bool)); y=np.clip(s0-k,0,Y-1)[on]; c=fx[on]
            when[y,c]=np.minimum(when[y,c],np.maximum(0,k/deep)[on]); bright[y,c]=np.interp((k/deep)[on],[0,.35,.6,1],[.36,.50,.78,.88])+((n2-.5)*.26+(n3-.5)*.12)[on]; far[y,c]=0
        bright=np.clip(bright,0,1); r=(when,bright)
        return (*r,np.where(sky|f|((area(LAND[1:],0,W,Y)>.5)&(np.arange(Y)[:,None]<598)),1,op)*(1-area(WARM+DRY,0,W,Y,4)),nd.gaussian_filter(far.astype(np.float32),2))
    def valley():
        X0,X1=1400,4700; im=bg[:,X0:X1]; z=np.load(data+'/valley-maps.npz'); n=z['n'].astype(np.float32)/127; disp=z['disp'].astype(np.float32); h,w=disp.shape
        ar=lambda p,s=0:area(p,X0,w,h,s); s0=sky0[:,X0:X1].copy(); s0[700:]=False; farv=np.median(disp[s0]); sky=clouds(im,s0,disp,farv,False,ar(LAND)>.5); sky[620:]=False; say('valley: sky')
        near=np.maximum(ss(.25,2.2,disp-farv),ss(720,960,np.arange(h,dtype=np.float32))[:,None])
        # shelter under what overhangs, and the snow blown in again a little way below; what stands far
        # behind the overhang is not under it
        c=np.zeros(w,np.float32); occ=np.full(w,-9,np.float32); d=np.ones((h,w),np.float32)
        for y in range(4,h):
            drop=np.clip((disp[y-4]-disp[y]-.3)*3,0,1); occ=np.where(drop>.3,np.maximum(disp[y-4],np.where(c>.05,occ,-9)),occ)
            c=np.maximum(np.maximum(c*.985-.004,drop*.6),0); d[y]=1-c*ss(1.1,.4,occ-disp[y])
        glass=ar(GLASS); rooms=ar(ROOMS,3); u=np.zeros(w,np.float32); under=np.zeros((h,w),np.float32)
        for y in range(h): u=np.where(glass[y]>.5,1,np.maximum(0,u-1/60)); under[y]=u
        op=ss(.15,.7,nd.gaussian_filter(d,(1.5,9)))*(1-.8*under); vl=ar([VALLEY],2)
        far=nd.gaussian_filter(1-near,2); when,bright=region('valley',im,n,disp,sky,ar(WATER,1.5)*(1-ar(LEAVES,1)),op*vl,near,np.maximum(rooms,glass),.8*ss(650,760,np.arange(h,dtype=np.float32))[:,None],False)
        # caps along lines: the glass's tops and the game's own floors, thicker as the snow deepens
        rng=np.random.default_rng(7); ln=lambda s:(lambda k:np.clip(k/k.std()/3+.5,0,1))(nd.gaussian_filter1d(rng.standard_normal(w),s)); l1,l2=ln(14),ln(9)
        yy=np.arange(h,dtype=np.float32)[:,None]; ins=nd.gaussian_filter(np.maximum(ar(ROOMS,2),nd.binary_dilation(glass>.5,np.ones((1,9)))),(0,5))
        def line(p,base,grow,taper,ok):
            nonlocal when,bright,far
            xs=np.array([a-X0 for a,_ in p],np.float32); ys=np.array([b for _,b in p],np.float32); x=np.arange(max(0,int(xs[0])),min(w,int(xs[-1])+1)); y0=np.interp(x,xs,ys)
            k=.55+.5*l1[x]+.4*l2[x]
            if taper: k=k*np.clip(np.minimum(x-xs[0],xs[-1]-x)/taper,0,1)**.6
            # above the line by d: it lies once (base+grow*A)*k*.75 is more; below it, as far as .25 of that
            d=y0-yy; need=np.where(d>=0,d/.75,-d/.25)/np.maximum(k,.05); a=np.clip((need-base)/grow,0,1); on=(need<base+grow)&(ok[:,x]>.5)
            pm=posts(disp,x,y0); K=np.rint(y0[None]-yy).astype(int); on&=~((K>=0)&(K<len(pm))&pm[np.clip(K,0,len(pm)-1),np.arange(len(x))[None]])
            new=np.where(on,a,1); sel=new<when[:,x]; when[:,x]=np.where(sel,new,when[:,x])
            bright[:,x]=np.where(on,np.clip(.88-.48*ss(.1,1,(-d+2)/3.5),0,1)*(.62+.38*ss(.02,.3,nd.gaussian_filter1d(im[...,1].mean(0),40))[x]),bright[:,x]); far[:,x]=np.where(on,0,far[:,x])
        for p in GLASSTOP: line(p,3,12,14,np.ones((h,w),np.float32))
        ok=(vl>.5)*(1-ins)*(1-.75*under)*(yy>600)
        for p in json.load(open(data+'/floors.json')): line(p,1.5,6.5,0,ok)
        return when,bright,op*vl*(1-np.maximum(rooms,glass)),far,vl
    with ThreadPoolExecutor(2) as ex: a,b=ex.submit(surface),ex.submit(valley); (sw,sb,so,sf),(vw,vb,vo,vf,vl)=a.result(),b.result()
    when=np.ones((MAPH,W),np.float32); bright=np.zeros((MAPH,W),np.float32); op=np.zeros((MAPH,W),np.float32); far=np.zeros((MAPH,W),np.float32)
    f=np.clip((978-np.arange(980,dtype=np.float32))/10,0,1)[:,None]; when[:980]=1-(1-sw)*f; bright[:980]=sb; op[:980]=so*f; far[:980]=sf
    X=slice(1400,4700); v=nd.gaussian_filter(vl,6)*np.clip((np.arange(MAPH,dtype=np.float32)[:,None]-560)/80,0,1)
    for m,k in ((when,vw),(bright,vb),(op,vo),(far,vf)): m[:,X]=m[:,X]*(1-v)+k*v
    # (by the big hollow tree the desert's floor runs straight over a dip in the sand: no bare sliver between)
    c=(slice(540,640),slice(5400,5760)); o=nd.grey_opening(when[c],(17,1)); q=(when[c]>.965)&(o<=.965)
    when[c]=np.where(q,o,when[c]); bright[c]=np.where(q,nd.maximum_filter(bright[c],(17,1))*.9,bright[c])
    l,_=nd.label(when<=.965,np.ones((3,3))); z=np.bincount(l.ravel()); when[(z[l]<16)]=1     # (no lone specks)
    for a,b,y in SEAS: when[y:,a:b]=1; op[y:,a:b]=0
    never=when>.965; r=np.where(never,255,np.clip(np.rint((.07+.93*when)*50)*5,0,250)).astype(np.uint8)
    g=np.where(never,0,np.clip(np.rint(bright*31),0,31)*8+np.clip(np.rint(far*7),0,7)).astype(np.uint8); b=(nd.uniform_filter(op,8)[4::8,4::8]*15+.5).astype(np.uint8)*17; b=np.repeat(np.repeat(b,8,0),8,1)[:MAPH,:W]
    im=np.stack([r,g,b],-1); Image.fromarray(im).save(out,optimize=False,compress_level=7); say(out,'saved;',f'{(~never).mean():.1%} can be snowed on')
main(*sys.argv[1:])
