"""Makes tests/toycar.glb: a toy car with six materials: textured body (repeating uvs), tyres, chrome, glass, and two seats that differ only in colour.
    python3 tests/make_toycar.py tests/toycar.glb"""
import json,struct,sys,io,numpy as np
from PIL import Image
def box(lo,hi,rep=1):
    P=[];N=[];U=[];I=[]
    for ax in range(3):
        for s in (0,1):
            u,v=[(1,2),(2,0),(0,1)][ax]
            n=[0,0,0]; n[ax]=1 if s else -1
            b=len(P)
            for a,c in ((0,0),(1,0),(1,1),(0,1)):
                p=[0,0,0]; p[ax]=(lo,hi)[s][ax]; p[u]=(lo,hi)[a][u]; p[v]=(lo,hi)[c][v]
                P.append(p);N.append(n);U.append((a*rep,c*rep))
            I+= [b,b+1,b+2,b,b+2,b+3] if s else [b,b+2,b+1,b,b+3,b+2]
    return map(np.array,(P,N,U,I))
bufs=[];views=[];acc=[]
def add(a,t,comp,target=None):
    b=a.tobytes(); off=sum(len(x) for x in bufs); views.append(dict(buffer=0,byteOffset=off,byteLength=len(b))); bufs.append(b+b'\0'*(-len(b)%4))
    d=dict(bufferView=len(views)-1,componentType=comp,count=len(a),type=t)
    if t=='VEC3': d['min']=a.min(0).tolist(); d['max']=a.max(0).tolist()
    acc.append(d); return len(acc)-1
def prim(lo,hi,mat,rep=1):
    P,N,U,I=box(lo,hi,rep)
    return dict(attributes=dict(POSITION=add(P.astype('<f4'),'VEC3',5126),NORMAL=add(N.astype('<f4'),'VEC3',5126),TEXCOORD_0=add(U.astype('<f4'),'VEC2',5126)),indices=add(I.astype('<u2'),'SCALAR',5123),material=mat)
im=Image.new('RGB',(64,64),(200,40,30)); [im.putpixel((x,y),(240,220,200)) for x in range(64) for y in range(28,36)]
def img(im):
    f=io.BytesIO(); im.save(f,'PNG'); b=f.getvalue(); off=sum(len(x) for x in bufs); views.append(dict(buffer=0,byteOffset=off,byteLength=len(b))); bufs.append(b+b'\0'*(-len(b)%4)); return dict(bufferView=len(views)-1,mimeType='image/png')
im2=Image.new('RGB',(32,32),(35,35,38)); [im2.putpixel((x,y),(70,70,75)) for x in range(0,32,8) for y in range(32)]
pr=[prim((-1,.3,-.5),(1,.8,.5),0,3)]
pr+=[prim((x-.25,0,z-.1),(x+.25,.5,z+.1),2,2) for x in (-.6,.6) for z in (-.5,.5)]
pr+=[prim((-1.1,.3,-.55),(-1,.45,.55),1),prim((1,.3,-.55),(1.1,.45,.55),1)]
pr+=[prim((-.5,.8,-.42),(.5,1.2,.42),3)]
pr+=[prim((-.3,.8,-.2),(-.1,1.0,.2),4),prim((.1,.8,-.2),(.3,1.0,.2),5)]
j=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(mesh=0)],meshes=[dict(primitives=pr)],
 images=[img(im),img(im2)],textures=[dict(source=0),dict(source=1)],
 materials=[dict(name='body paint',pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0,roughnessFactor=.4)),
  dict(name='chrome',pbrMetallicRoughness=dict(baseColorFactor=[.9,.9,.95,1],metallicFactor=1,roughnessFactor=.1)),
  dict(name='tyre',pbrMetallicRoughness=dict(baseColorTexture=dict(index=1),metallicFactor=0,roughnessFactor=.95)),
  dict(name='glass',alphaMode='BLEND',pbrMetallicRoughness=dict(baseColorFactor=[.5,.8,1,.35],metallicFactor=0,roughnessFactor=.05)),
  dict(name='seat red',pbrMetallicRoughness=dict(baseColorFactor=[.8,.1,.1,1],metallicFactor=0,roughnessFactor=.8)),
  dict(name='seat blue',pbrMetallicRoughness=dict(baseColorFactor=[.1,.2,.8,1],metallicFactor=0,roughnessFactor=.8))])
j['accessors']=acc; j['bufferViews']=views; b=b''.join(bufs); j['buffers']=[dict(byteLength=len(b))]
t=json.dumps(j).encode(); t+=b' '*(-len(t)%4)
open(sys.argv[1],'wb').write(b'glTF'+struct.pack('<2I',2,12+8+len(t)+8+len(b))+struct.pack('<I',len(t))+b'JSON'+t+struct.pack('<I',len(b))+b'BIN\0'+b)
