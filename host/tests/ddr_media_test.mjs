import assert from 'node:assert/strict'
import { setTimeout as sleep } from 'node:timers/promises'
import { execFileSync } from 'node:child_process'
import { mkdtempSync,rmSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { join } from 'node:path'
import { START,READY,SENT,player,decodeMedia,pack444,MEDIUM,NATIVE } from '../media.mjs'

assert.equal(pack444(Buffer.from([255,50,10,255,255,255,255,0])).toString('hex'),'300f0000')
const dir=mkdtempSync(fileURLToPath(new URL('../../../lab12-hd-test-',import.meta.url)))
const received=[]
const host=player({mediaPath:b=>join(dir,b.toString())},p=>received.push(p))
async function until(fn) {
  const limit=performance.now()+5000
  while (!fn()) {
    assert.ok(performance.now()<limit,'timeout')
    await sleep(4)
  }
}
async function test(file,fps,q) {
  const decoder=decodeMedia(join(dir,file),fps,q)
  let pixels
  try {
    await until(()=>decoder.queue.length || decoder.error)
    assert.ifError(decoder.error)
    pixels=decoder.shift().pixels
  } finally { decoder.close() }
  const count=q===NATIVE ? 480 : 120
  assert.equal(pixels.length,count*1280)
  const token=host.dispatch(START,Buffer.concat([Buffer.from([q|fps]),Buffer.from(file)]),123)
  const req=Buffer.concat([token,token,Buffer.from([255,255])])
  await until(()=>host.dispatch(READY,req,123)[0]===SENT)
  await until(()=>received.length===count)
  const all=received.splice(0)
  for (const [i,p] of all.entries()) {
    assert.equal(p.length,1304)
    assert.equal(p.readUInt16BE(16),i)
    assert.equal(p.readUInt16BE(18),count)
    assert.equal(p.readUInt32BE(20),1280<<16)
  }
  assert.deepEqual(Buffer.concat(all.map(p=>p.subarray(24))),pixels)
  const repair=Buffer.alloc(8+4*Math.ceil(count/32))
  req.copy(repair,0,0,8)
  const holes=[0,31,32,count-1]
  for (const i of holes)repair[8+4*(i>>5)+3-((i&31)>>3)]|=1<<(i&7)
  assert.equal(host.dispatch(READY,repair,123)[0],SENT)
  await until(()=>received.length===holes.length)
  assert.deepEqual(received.splice(0),holes.map(i=>all[i]))
  repair[6]^=1
  assert.throws(()=>host.dispatch(READY,repair,123),/STALE FRAME/)
  host.cancel()
}
try {
  for (const [file,fps,q] of [['still.png',0,NATIVE],['clip.gif',20,MEDIUM],['clip.mp4',10,NATIVE]]) {
    execFileSync('ffmpeg',['-v','error','-f','lavfi','-i','testsrc2=size=640x360:rate=10:duration=0.5',
      '-frames:v',fps?'5':'1',join(dir,file)],{windowsHide:true})
    await test(file,fps,q)
  }
  console.log('PASS RGB444 image, GIF, video, 120/480 fragments, repair across 32-bit words')
} finally { host.cancel(); rmSync(dir,{recursive:true,force:true}) }
