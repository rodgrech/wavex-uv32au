const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const html = fs.readFileSync('index.html', 'utf8');
const context = vm.createContext({});
vm.runInContext(html.slice(html.indexOf('const STD_TONES'), html.indexOf('// ---- satellites')), context);
const csv = fs.readFileSync('src/channels.csv', 'utf8');
context.csv = csv;
const table = vm.runInContext('buildChannelTable(csv)', context);
assert.equal(table.count, 17);
assert.equal(Buffer.from(table.bytes.slice(0,4)).toString(), 'CHA2');
const flag = i => table.bytes[8+i*28+13];
assert.equal((flag(0)>>4)&3,2); // CB narrow
const rows = csv.trim().split(/\r?\n/);
const rfs = rows.findIndex(r=>r.includes('ZONE2 EX1'))-1;
const air = rows.findIndex(r=>r.includes('AIR EX1'))-1;
assert.equal((flag(rfs)>>4)&3,2);
assert.equal(flag(0)>>6,1); // CB group
assert.equal(flag(rfs)>>6,2); // RFS group
assert.equal((flag(air)>>4)&3,3);
assert.equal(flag(air)&2,2);
// Compare every record with the C generator, including appended satellites.
const header = fs.readFileSync('src/chans.h','utf8');
const records = [...header.matchAll(/\{(\d+), (-?\d+), (\d+), (\d+), (\d+), (\d+), "([^"]*)"\}/g)];
assert.equal(records.length,table.count);
const expected = Buffer.alloc(table.bytes.length);
expected.write('CHA2'); expected.writeUInt32LE(table.count,4);
records.forEach((r,i)=>{
    const o=8+i*28;
    expected.writeUInt32LE(+r[1],o); expected.writeInt32LE(+r[2],o+4);
    expected.writeUInt16LE(+r[3],o+8); expected.writeUInt16LE(+r[4],o+10);
    expected[o+12]=+r[5]; expected[o+13]=+r[6]; expected.write(r[7],o+14,'ascii');
});
assert.deepEqual(Buffer.from(table.bytes),expected,'Browser and C channel generators must agree byte-for-byte');
for (const [input, error] of [
    ['Location,Name,Frequency,Mode\n1,BAD,93.1,FM', /frequency/],
    ['Location,Name,Frequency,Mode\n1,BAD,146.5,USB', /mode/],
    ['Location,Name,Frequency,Mode\n1,A,146.5,FM\n1,B,147.5,FM', /Duplicate/],
    ['Location,Name,Frequency,Mode,Duplex\n1,A,146.5,FM,split', /split/],
]) {
    context.csv = input;
    assert.throws(()=>vm.runInContext('buildChannelTable(csv)',context),error);
}
console.log('Importer: public example entries, mode flags, RX-only and invalid-input checks passed.');
if (process.argv[2]) {
    const bin=fs.readFileSync(process.argv[2]);
    const at=bin.indexOf('CHA2');
    assert.ok(at>=0);
    assert.equal(bin.indexOf('CHA2',at+1),-1);
    assert.deepEqual(bin.subarray(at,at+expected.length),expected);
    console.log('Built binary channel table matches importer output.');
}
