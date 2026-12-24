"""Naiwa Hub 小奶蛙，按原节点变换合并身体、双眼、嘴。
python tools/little_to_obj.py little.glb assets/models/little
输出带独立 UV 索引的 OBJ、单材质 MTL 和线性 PPM 贴图。
"""
import sys
from pathlib import Path
from hashlib import sha256
from glb_to_obj import (read_glb, accessor, mat_identity, mat_mul, node_matrix,
                        normal_matrix, xform_dir, xform_point)

def _write_intermediate(source, dst, height=1.53):
    if sha256(source.read_bytes()).hexdigest() != 'df32646042342bf50e1e9f851acb813a35f9ce709ef014425b80214cc2d39a38':
        raise ValueError("请使用说明中列出的小奶蛙 GLB，并检查下载完整性")
    js, data = read_glb(source)
    pos, normal, color, faces = [], [], [], []
    def walk(idx, parent):
        node = js["nodes"][idx]
        world = mat_mul(parent, node_matrix(node))
        for child in node.get('children', []):
            walk(child, world)
        if "mesh" not in node:
            return
        for prim in js["meshes"][node["mesh"]]["primitives"]:
            assert prim.get("mode", 4) == 4
            attr = prim["attributes"]
            p = accessor(js, data, attr["POSITION"])
            n = accessor(js, data, attr["NORMAL"])
            c = (accessor(js, data, attr["COLOR_0"]) if "COLOR_0" in attr
                 else [(1, 1, 1)] * len(p))
            fac = js["materials"][prim["material"]]["pbrMetallicRoughness"].get("baseColorFactor", [1]*4)
            nm = normal_matrix(world)
            base = len(pos) + 1
            pos.extend(xform_point(world, v) for v in p)
            normal.extend(xform_dir(nm, v) for v in n)
            color.extend(tuple(v[i]*fac[i] for i in range(3)) for v in c)
            ids = accessor(js, data, prim["indices"])
            assert len(ids)%3 == 0 and max(ids) < len(p)
            faces.extend(tuple(base+j for j in ids[i:i+3]) for i in range(0,len(ids),3))
    for root in js["scenes"][js.get("scene",0)]["nodes"]:
        walk(root,mat_identity())
    assert len(pos)==len(normal)==len(color)==68910 and len(faces)==137658
    x,y,z = zip(*pos)
    cx,cz = (min(x)+max(x))/2,(min(z)+max(z))/2
    floor = min(y)
    scale = height/(max(y)-floor)
    name = dst.name
    with dst.with_suffix('.obj').open('w',encoding='utf8',newline='\n') as f:
        f.write('# Little Naiwa https://naiwahub.com/zh/assets?character=little\n')
        f.write(f'mtllib {name}.mtl\no {name}\n')
        for (x,y,z),rgb in zip(pos,color):
            f.write('v %.7f %.7f %.7f %.6f %.6f %.6f\n' %
                    ((x-cx)*scale,(y-floor)*scale,(z-cz)*scale,*rgb))
        for n in normal:
            f.write('vn %.6f %.6f %.6f\n'%n)
        f.write(f'usemtl {name}\ns 1\n')
        for face in faces:
            f.write('f '+' '.join(f'{i}//{i}' for i in face)+'\n')
    dst.with_suffix('.mtl').write_text(f'newmtl {name}\nKd 1 1 1\nKs 0.08 0.07 0.05\nNs 32\n',encoding='utf8')
    print(f'{name}: {len(pos)} vertices, {len(faces)} triangles, height {height} m')

def convert(source, dst):
    # 在临时目录保留中间顶点色，工程中只写最终贴图版。
    from tempfile import TemporaryDirectory
    from bake_little import bake
    with TemporaryDirectory() as temp:
        tmp=Path(temp)/'little'
        _write_intermediate(source,tmp)
        bake(tmp.with_suffix('.obj'),dst)

if __name__=='__main__':
    convert(Path(sys.argv[1]),Path(sys.argv[2]))
