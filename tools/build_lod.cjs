// Offline only: npm install --prefix <temp> meshoptimizer@0.24.0
// node tools/build_lod.cjs <temp>/node_modules/meshoptimizer
const fs = require('node:fs');
const path = require('node:path');
const {MeshoptSimplifier: simplifier} = require(process.argv[2] ? path.resolve(process.argv[2]) : 'meshoptimizer');
const root = path.resolve(__dirname, '../assets/models');

function generate(name, targets) {
    const data = {v: [], vt: [], vn: []};
    const ids = new Map(), corners = [], pos = [], attr = [], indices = [];
    const lines = fs.readFileSync(path.join(root, name + '.obj'), 'utf8').split(/\r?\n/);
    for (const line of lines) {
        const [tag, ...values] = line.trim().split(/\s+/);
        if (Object.hasOwn(data, tag)) data[tag].push(values.map(Number));
        if (tag !== 'f') continue;
        if (values.length !== 3) throw Error('Expected triangulated OBJ');
        for (const token of values) {
            if (!ids.has(token)) {
                const [p,t,n] = token.split('/').map(x => Number(x)-1);
                ids.set(token, corners.length);
                corners.push(indices.length); // Offset in the original face corner stream
                pos.push(...data.v[p]);
                attr.push(...data.vt[t], ...data.vn[n]);
            }
            indices.push(ids.get(token));
        }
    }
    const xyz = Float32Array.from(pos), uvn = Float32Array.from(attr);
    if (xyz.length !== 3*corners.length || uvn.length !== 5*corners.length) throw Error('Invalid attributes');
    let minY=Infinity;
    for(let i=1;i<xyz.length;i+=3) minY=Math.min(minY,xyz[i]);
    const lock=Uint8Array.from(corners,(_,i)=>xyz[3*i+1]===minY?1:0);
    const out=[String(indices.length / 3)];
    for (const target of targets) {
        const [result,error]=simplifier.simplifyWithAttributes(Uint32Array.from(indices),xyz,3,
            uvn,5,[0.15,0.15,0.04,0.04,0.04],lock,target*3,0.08);
        console.log(name,indices.length/3,'->',result.length/3,error);
        out.push(String(result.length/3));
        for (let i=0;i<result.length;i+=3)
            out.push([corners[result[i]],corners[result[i+1]],corners[result[i+2]]].join(' '));
    }
    fs.writeFileSync(path.join(root,name+'.lod'),out.join('\n')+'\n');
}

simplifier.ready.then(()=>{
    generate('little',[14000,3200]);
    generate('naidan',[6500,1500]);
    generate('naiwa',[9600,2400]);
});
