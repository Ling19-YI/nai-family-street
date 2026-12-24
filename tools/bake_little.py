"""将两种小奶娃导入工具产生的临时顶点色 OBJ 烘焙为课程 OBJ + MTL + PPM。
命令行：python tools/bake_little.py 临时顶点色.obj 输出前缀
需要 numpy, scipy, numba, xatlas 0.0.11。只在转换时需要这些库。
"""
from pathlib import Path
import sys
import numpy as np
from scipy.ndimage import distance_transform_edt
from numba import njit
import xatlas

W, H = 1536, 1024

@njit
def paint(img, uv, tf, rgb, faces):
    # UV 按像素中心定义。每个像素以三角形的重心坐标插值线性颜色。
    for k in range(len(faces)):
        i,j,h = tf[k]
        ax,ay = uv[i]
        bx,by = uv[j]
        cx,cy = uv[h]
        det=(bx-ax)*(cy-ay)-(cx-ax)*(by-ay)
        if abs(det)<1e-10:
            continue
        for y in range(int(np.ceil(min(ay,by,cy))),int(np.floor(max(ay,by,cy)))+1):
            for x in range(int(np.ceil(min(ax,bx,cx))),int(np.floor(max(ax,bx,cx)))+1):
                v=((x-ax)*(cy-ay)-(y-ay)*(cx-ax))/det
                w=((y-ay)*(bx-ax)-(x-ax)*(by-ay))/det
                u=1-v-w
                if min(u,v,w)<-1e-6:
                    continue
                ia,ib,ic=faces[k]
                for ch in range(3):
                    img[y,x,ch]=u*rgb[ia,ch]+v*rgb[ib,ch]+w*rgb[ic,ch]

def body_uv(points, faces):
    atlas=xatlas.Atlas()
    atlas.add_mesh(points.astype(np.float32), faces.astype(np.uint32))
    packing=xatlas.PackOptions()
    packing.resolution=1024
    packing.padding=7
    atlas.generate(pack_options=packing)
    mapping, tf, uv=atlas[0]
    assert np.array_equal(mapping[tf],faces)
    return 6+1010*uv.astype(float), tf.astype(np.int64)

def eye_uv(faces, y):
    # 每眼有一个瞳孔中心、48 圈各 100 点和一个后极点。
    # 后极按经线单独切开，避免背面三角形横穿瞳孔。
    assert faces.max()==4801 and (faces==4801).sum()==100
    center=np.array([1279.5,y])
    r=np.repeat(np.arange(1,49),100)*5.
    theta=np.tile(np.arange(100)*np.pi/50,48)
    uv=center+np.c_[r*np.cos(theta),r*np.sin(theta)]
    tf=faces.copy()
    row,col=np.nonzero(tf==4801)
    a=uv[tf[row,(col+1)%3]-1]
    b=uv[tf[row,(col+2)%3]-1]
    rear=center+(((a+b)/2)-center)*1.04
    tf[row,col]=4801+np.arange(len(row))
    return np.vstack([center,uv,rear]),tf

def bake(source,dst):
    source,dst=Path(source),Path(dst)
    lines=source.read_text(encoding='utf8').splitlines()
    data=np.array([s.split()[1:] for s in lines if s.startswith('v ')],float)
    vn=[s for s in lines if s.startswith('vn ')]
    assert data.shape==(68910,6) and len(vn)==len(data)
    pos,rgb=data[:,:3],data[:,3:]
    faces=np.array([[int(c.split('/')[0])-1 for c in s.split()[1:]]
                    for s in lines if s.startswith('f ')],np.int64)
    assert faces.shape==(137658,3)
    # 这两种输入均为同索引位置与法线。原始顶点、三角形顺序及绕向保持不动。
    img=np.full((H,W,3),-1.,np.float32)
    uvs=[np.array([[1037.,13.]])]
    tf=np.zeros_like(faces)
    assert np.allclose(rgb[:219],rgb[0])
    img[4:24,1028:1048]=rgb[0]
    for lo,hi,start,cy in [(288,9888,219,255.5),(9888,128058,5021,None),
                            (128058,137658,64108,767.5)]:
        local=faces[lo:hi]-start
        assert local.min()==0
        uv,indices=(eye_uv(local,cy) if cy is not None else
                    body_uv(pos[start:64108],local))
        tf[lo:hi]=indices+sum(len(u) for u in uvs)
        uvs.append(uv)
    uv=np.vstack(uvs)
    assert (uv>=0).all() and (uv<[W,H]).all()
    paint(img,uv,tf,rgb,faces)
    # 邻近边缘扩色，避免取样到黑缝。
    empty=img[:,:,0]<0
    iy,ix=distance_transform_edt(empty,return_distances=False,return_indices=True)
    img[empty]=img[iy[empty],ix[empty]]
    pixels=np.rint(img.clip(0,1)*255).astype(np.uint8)
    dst.with_suffix('.ppm').write_bytes(f'P6\n{W} {H}\n255\n'.encode()+pixels.tobytes())
    name=dst.name
    dst.with_suffix('.mtl').write_text(f'newmtl {name}\nKd 1 1 1\nKs 0.08 0.07 0.05\nNs 32\nmap_Kd {name}.ppm\n',encoding='ascii')
    with dst.with_suffix('.obj').open('w',encoding='utf8',newline='\n') as f:
        f.write(lines[0]+f'\nmtllib {name}.mtl\no {name}\n')
        for line in lines:
            if line.startswith('v '):
                f.write(' '.join(line.split()[:4])+'\n')
        # 课程读取器以纹理左上角为 (0,0)。
        for x,y in (uv+.5)/[W,H]:
            f.write('vt %.9f %.9f\n'%(x,y))
        f.write('\n'.join(vn)+f'\nusemtl {name}\ns 1\n')
        for a,t in zip((faces+1).tolist(),(tf+1).tolist()):
            f.write('f '+' '.join(f'{i}/{j}/{i}' for i,j in zip(a,t))+'\n')
    print(name,len(pos),'vertices',len(uv),'uvs',len(faces),'triangles',W,H)

if __name__=='__main__':
    bake(sys.argv[1],sys.argv[2])
