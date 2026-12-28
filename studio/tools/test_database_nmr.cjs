// Run with node studio/tools/test_database_nmr.cjs. No npm install required.
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const html = fs.readFileSync(path.join(__dirname,'../database_web.html'),'utf8');
const source = html.split('<script id="nmReader" type="text/plain">')[1].split('</script>')[0];
const worker = {TextDecoder, Uint8Array, TextEncoder};
worker.self=worker;
vm.runInNewContext(source,worker);
const bytes = s => new TextEncoder().encode(s);
const jdx=bytes('##XUNITS=HZ\n##.OBSERVE FREQUENCY=400\n##FIRSTX=0\n##LASTX=800\n##NPOINTS=3\n##XYDATA=(X++(Y..Y))\n0 1 5 2\n##END=');
const [j]=worker.decodeNMR(jdx);
assert.equal(j.start,2);
assert.equal(j.step,-1);
assert.deepEqual([...j.y],[2,5,1]);
const zip=worker.fflate.zipSync({
 '1/pdata/1/procs':bytes('##$SI= 3\n##$BYTORDP= 1\n##$SF= 400\n##$SW_p= 1200\n##$OFFSET= 5'),
 '1/pdata/1/1r':new Uint8Array([0,0,0,1,0,0,0,10,255,255,255,255]),
 '2/sample.dx':jdx
});
const [b,second]=worker.decodeNMR(zip);
assert.deepEqual([...b.y],[1,10,-1]);
assert.equal(b.start,5);
assert.equal(b.step,-1);
assert.equal(second.start,2);
assert.throws(()=>worker.decodeNMR(worker.fflate.zipSync({'1/fid':bytes('raw')})),/pdata/);
console.log('NMR preview reader tests passed');
