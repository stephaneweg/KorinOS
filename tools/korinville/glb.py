import json,struct,numpy as np
CT={5120:np.int8,5121:np.uint8,5122:np.int16,5123:np.uint16,5125:np.uint32,5126:np.float32}
NC={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}
class GLB:
    def __init__(s,p):
        b=open(p,'rb').read(); n=struct.unpack_from('<I',b,12)[0]
        s.j=json.loads(b[20:20+n]); s.bin=b[20+n+8:]
    def acc(s,i):
        a=s.j['accessors'][i]; v=s.j['bufferViews'][a['bufferView']]
        t=np.dtype(CT[a['componentType']]); c=NC[a['type']]; o=v.get('byteOffset',0)+a.get('byteOffset',0)
        st=v.get('byteStride',0)
        if st and st!=t.itemsize*c:
            r=np.array([np.frombuffer(s.bin,t,c,o+k*st) for k in range(a['count'])])
        else: r=np.frombuffer(s.bin,t,a['count']*c,o).reshape(-1,c)
        if a.get('normalized'): r=r.astype(np.float32)/np.iinfo(t).max
        return r
def mat(n):
    if 'matrix' in n: return np.array(n['matrix'],float).reshape(4,4).T
    m=np.eye(4); x,y,z,w=n.get('rotation',[0,0,0,1])
    R=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
    m[:3,:3]=R@np.diag(n.get('scale',[1,1,1])); m[:3,3]=n.get('translation',[0,0,0]); return m
def load(p):
    """-> [(node name, world matrix, P,N,UV,I)]"""
    g=GLB(p); out=[]; j=g.j
    def walk(i,M):
        n=j['nodes'][i]; M=M@mat(n)
        if 'mesh' in n:
            for pr in j['meshes'][n['mesh']]['primitives']:
                a=pr['attributes']; P=g.acc(a['POSITION']).astype(float); N=g.acc(a['NORMAL']).astype(float)
                UV=g.acc(a['TEXCOORD_0']).astype(float); I=g.acc(pr['indices']).reshape(-1,3).astype(int) if 'indices' in pr else np.arange(len(P)).reshape(-1,3)
                P2=P@M[:3,:3].T+M[:3,3]; N2=N@np.linalg.inv(M[:3,:3]); N2/=np.maximum(np.linalg.norm(N2,axis=1,keepdims=True),1e-9)
                out.append((n.get('name','?'),M,P2,N2,UV,I,pr.get('material')))
        for c in n.get('children',[]): walk(c,M)
    for r in j['scenes'][0]['nodes']: walk(r,np.eye(4))
    return g,out
