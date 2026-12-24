"""从 little.glb 已收到的顶点和法线恢复闭合三角网格，使用 numpy 和 scipy。
若有完整的上游文件，直接运行 little_to_obj.py。
"""
import json,struct,sys
from pathlib import Path
import numpy as np
from scipy.spatial import Delaunay, cKDTree

def surface(p,n):
    # Voronoi 对偶边跨越局部有向曲面时，保留该边的对偶三角形。
    tri=Delaunay(p)
    tet=tri.simplices
    eq=tri.equations
    centers=-eq[:,:3]/(2*tri.paraboloid_scale*eq[:,3,None])
    dist=np.stack([np.einsum('ij,ij->i',centers-p[k],n[k]) for k in tet.T])
    inside=(dist.mean(axis=0)<0)
    ids,opposite=np.where(inside[:,None]&~np.append(inside,False)[tri.neighbors])
    fs=tet[ids[:,None],(opposite[:,None]+[1,2,3])%4]
    a,b,c=p[fs].transpose(1,0,2)
    norm=np.cross(b-a,c-a)
    reverse=np.einsum('ij,ij->i',norm,n[fs].mean(1))<0
    fs[reverse]=fs[reverse,::-1]
    edges=fs[:,[0,1,1,2,2,0]].reshape(-1,2)
    keys=edges[:,0]*np.int64(len(p))+edges[:,1]
    back=edges[:,1]*np.int64(len(p))+edges[:,0]
    print('body',len(p),'vertices',len(fs),'faces','unused',len(p)-len(np.unique(fs)),'repeated edges',len(keys)-len(np.unique(keys)),'mismatched',np.sum(~np.isin(keys,back)))
    assert len(fs)==2*len(p)-4 and len(np.unique(keys))==len(keys) and np.array_equal(np.sort(keys),np.sort(back))
    return fs

def _write_intermediate(src, dst):
    from hashlib import sha256
    raw=src.read_bytes()[:2113536]
    if sha256(raw).hexdigest()!="941cac9b8a4e425ec4efeda0835dd6db3cb5bc847a9cee101de555a20e6e96c8":
        raise ValueError("小奶蛙 GLB 文件版本不符或缺少顶点数据")
    size=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+size])
    off=size+28
    assert doc['nodes'][-1]['name']=='Little Naiwa'
    def data(i):
        v=doc['bufferViews'][i]
        pos=v['byteOffset']+off
        dtype='<u2' if i in (2,6) else '<f4'
        count=min(v['byteLength'],len(raw)-pos)//np.dtype(dtype).itemsize//3
        return np.frombuffer(raw,dtype=dtype,count=count*3,offset=pos).reshape(-1,3).astype(np.int64 if i in (2,6) else float)
    body,normals,colors=data(7),data(8),data(9)
    assert len(body)==len(normals)==59087 and len(colors)>32000
    faces=surface(body,normals)
    if len(colors)<len(body):
        reflected=body[len(colors):]*[-1,1,1]
        dist,k=cKDTree(body[:len(colors)]).query(reflected,k=4)
        print('body color mirror:',len(k),np.percentile(dist[:,0],[50,95,100]))
        weights=1/np.maximum(dist,1e-6)**2
        colors=np.vstack((colors,(colors[k]*weights[:,:,None]).sum(1)/weights.sum(1)[:,None]))
    mouth=data(0)
    lip=doc['materials'][0]['pbrMetallicRoughness']['baseColorFactor'][:3]
    # 另一眼共享同一索引，利用资产头中的实际包围盒定位对称眼球。
    eye,en,ec,ef=data(3),data(4),data(5),data(6)
    bounds=doc['accessors'][11]
    target=(np.array(bounds['min'])+bounds['max'])/2
    stretch=(np.array(bounds['max'])-bounds['min'])/np.ptp(eye,axis=0)
    other=(eye-(eye.max(0)+eye.min(0))/2)*[-1,1,1]*stretch+target
    right_n=en*[-1,1,1]/stretch
    right_n/=np.linalg.norm(right_n,axis=1)[:,None]
    parts=[(mouth,data(1),np.tile(lip,(len(mouth),1)),data(2)),(eye,en,ec,ef),
           (body,normals,colors,faces),(other,right_n,ec,ef[:,::-1])]
    p=np.vstack([a[0] for a in parts])
    bottom=(p.min(0)+p.max(0))/2
    bottom[1]=p[:,1].min()
    scale=1.53/np.ptp(p[:,1])
    with dst.with_suffix('.obj').open('w',encoding='utf8',newline='\n') as f:
        f.write('# Little Naiwa https://naiwahub.com/zh/assets?character=little (retriangulated)\nmtllib little.mtl\no little\n')
        for pos,n,c,fs in parts:
            for xyz,rgb in zip((pos-bottom)*scale,c):
                f.write('v %.7f %.7f %.7f %.6f %.6f %.6f\n'%(*xyz,*rgb))
        for pos,n,c,fs in parts:
            for v in n:f.write('vn %.6f %.6f %.6f\n'%tuple(v))
        f.write('usemtl little\ns 1\n')
        base=1
        for pos,n,c,fs in parts:
            for i,j,k in (fs+base).tolist():f.write(f'f {i}//{i} {j}//{j} {k}//{k}\n')
            base+=len(pos)
    dst.with_suffix('.mtl').write_text('newmtl little\nKd 1 1 1\nKs 0.08 0.07 0.05\nNs 32\n',encoding='utf8')

def convert_partial(source, dst):
    # 在临时目录保留中间顶点色，工程中只写最终贴图版。
    from tempfile import TemporaryDirectory
    from bake_little import bake
    with TemporaryDirectory() as temp:
        tmp=Path(temp)/'little'
        _write_intermediate(source,tmp)
        bake(tmp.with_suffix('.obj'),dst)

if __name__=='__main__':
    convert_partial(Path(sys.argv[1]),Path(sys.argv[2]))
