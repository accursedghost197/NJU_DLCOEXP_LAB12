// Exercise actual WSL/GNU tools and UDP service in a private test share.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { once } from 'node:events'
import { setTimeout as sleep } from 'node:timers/promises'
import { crc32 } from 'node:zlib'
import dgram from 'node:dgram'
import { filesystem } from '../files.mjs'
import { BUILD,CHECK,MANIFEST,CHUNK,BOOT,builds,image } from '../build.mjs'
import { listen,encode,decode,HELLO,STATUS,CONTROL } from '../lab12d.mjs'

const dir=fs.mkdtempSync(fileURLToPath(new URL('../../../lab12-build-test-',import.meta.url)))
const src=path.join(dir,'src')
const file=path.join(src,'demo.cpp')
const client=dgram.createSocket('udp4')
let sid=0,seq=0,socket
async function rpc(type,body='',error,id=++seq) {
  const promise=once(client,'message',{signal:AbortSignal.timeout(12000)})
  client.send(encode(type,sid,id,Buffer.from(body)),CONTROL,'127.0.0.1')
  const reply=decode((await promise)[0])
  if (type===HELLO) sid=reply.session
  assert.equal(reply.session,sid)
  assert.equal(reply.type,type)
  assert.equal(reply.id,id)
  assert.equal(reply.flags,error?6:2,reply.data.toString())
  if (error) assert.match(reply.data.toString(),error)
  return reply.data
}
async function check(ticket) {
  for (let i=0;i<160;i++) {
    const b=await rpc(CHECK,ticket)
    if (b.length===44) return b
    assert.deepEqual(b,Buffer.of(0))
    await sleep(150)
  }
  throw Error('build timeout')
}
function part(head,index,offset) {
  const b=Buffer.alloc(12)
  head.copy(b,0,8,12)
  b.writeUInt32BE(index,4)
  b.writeUInt32BE(offset,8)
  return b
}
async function download(head) {
  assert.equal(head.toString('ascii',0,4),'L12A')
  assert.equal(head.readUInt32BE(4),0x01010000)
  assert.equal(head.readUInt32BE(12),0x10000)
  assert.equal(head.readUInt32BE(40),crc32(head.subarray(0,40)))
  const segments=[]
  for(let i=0;i<2;i++) {
    const n=head.readUInt32BE(16+i*4), data=Buffer.alloc(n)
    for (let pos=0;pos<n;pos+=1024) {
      const req=part(head,i,pos)
      const b=await rpc(CHUNK,req)
      assert.deepEqual(b.subarray(0,12),req)
      assert.equal(b.length,12+Math.min(1024,n-pos))
      b.copy(data,pos,12)
    }
    assert.equal(crc32(data),head.readUInt32BE(32+i*4))
    segments.push(data)
  }
  return Buffer.concat([head,...segments])
}
try {
  assert.equal(crc32(Buffer.from('123456789')),0xcbf43926)
  fs.mkdirSync(src)
  const files=filesystem(dir)
  socket=listen(true,files).socket
  await once(socket,'listening')
  client.bind(CONTROL,'127.0.0.2')
  await once(client,'listening')
  await rpc(HELLO)
  await rpc(BUILD,'../demo',/Unknown target/)
  await rpc(MANIFEST,'demo',/Build first/)
  const ticket=await rpc(BUILD,'demo')
  assert.deepEqual(await rpc(BUILD,'demo',null,seq),ticket)
  await rpc(STATUS)
  const head=await check(ticket)
  assert.deepEqual(head,await rpc(MANIFEST,'demo'))
  const data=await download(head)
  const fixture=fs.readFileSync(new URL('../../sim/boot_images.mem',import.meta.url),'ascii')
  const expected=Buffer.from(fixture.split('\n')[1].replaceAll(' ',''),'hex')
  assert.deepEqual(data,expected)
  await rpc(CHUNK,part(head,0,0xfffffffc),/Bad offset/)
  await rpc(CHUNK,part(head,2,0),/Bad offset/)
  assert.deepEqual(await check(await rpc(BOOT,'demo')),head)
  console.log('PASS real UDP build and load match the C++ image executed in RTL',head.readUInt32BE(8))
  // Alter the file after the build starts. The image must use the snapshot.
  fs.writeFileSync(file,'volatile int a[300]={12}; extern "C" int app_main(){return a[0];}')
  // BOOT must not reuse the earlier image when the source changes.
  const next=await rpc(BOOT,'demo')
  assert.deepEqual(await rpc(BOOT,'demo',null,seq),next)
  fs.writeFileSync(file,'this is invalid C++')
  const second=await check(next)
  assert.ok(second.readUInt32BE(20)>1024)
  assert.notEqual(head.readUInt32BE(8),second.readUInt32BE(8))
  await download(second)
  await rpc(CHUNK,part(head,0,0),/Stale image/)
  await assert.rejects(check(await rpc(BOOT,'demo')),/Build failed/)
  await rpc(MANIFEST,'demo',/Build first/)
  fs.writeFileSync(file,'volatile int big[8192]; extern "C" int app_main(){return big[0];}')
  await assert.rejects(check(await rpc(BUILD,'demo')),/Build failed/)
  fs.writeFileSync(file,'#include <iostream>')
  await rpc(BUILD,'demo',/Only io.h/)
  assert.throws(()=>image(Buffer.alloc(52)),/Invalid application ELF/)
  let stopped=false, finish
  const fake=builds(files,()=>({stop(){stopped=true},result:new Promise(r=>{finish=r})}))
  const key=fake.dispatch(BUILD,Buffer.from('demo'))
  assert.throws(()=>fake.dispatch(BUILD,Buffer.from('demo')),/busy/)
  fake.cancel()
  finish({header:head})
  await sleep(1)
  assert.ok(stopped)
  assert.throws(()=>fake.dispatch(CHECK,key),/Stale/)
  assert.throws(()=>fake.dispatch(MANIFEST,Buffer.from('demo')),/Build first/)
  let starts=0
  const cached=builds(files,()=>({result:Promise.resolve({id:++starts,header:head})}))
  const boot=async()=>{
    const id=cached.dispatch(BOOT,Buffer.from('demo'))
    await sleep(1)
    assert.deepEqual(cached.dispatch(CHECK,id),head)
  }
  fs.writeFileSync(file,'int x=1;')
  await boot()
  await boot()
  assert.equal(starts,1)
  fs.writeFileSync(file,'int x=2;')
  await boot()
  assert.equal(starts,2)
  console.log('PASS netboot reuses identical content and refreshes same-size source edits')
  console.log('PASS source snapshot, multiple chunks, replay, stale image, compiler errors, oversize and cancellation')
} finally {
  socket?.close()
  client.close()
  if (fs.existsSync(file)) fs.unlinkSync(file)
  fs.rmdirSync(src)
  fs.rmdirSync(dir)
}
