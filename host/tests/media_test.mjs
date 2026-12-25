// Production sockets and FFmpeg, with a simulated display clock on loopback.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { execFileSync } from 'node:child_process'
import { crc32 } from 'node:zlib'
import { once } from 'node:events'
import { setTimeout as sleep } from 'node:timers/promises'
import dgram from 'node:dgram'
import { filesystem } from '../files.mjs'
import { listen, encode, decode, HELLO, CANCEL, CONTROL, MEDIA } from '../lab12d.mjs'
import { START, READY, HOLD, SENT, END, WAIT, PIXELS, decodeMedia } from '../media.mjs'

// Model the board's millisecond timer without rounding 1 ms to a
// whole Windows scheduler tick. The test still waits in real wall time.
async function delay(ms) {
  const until=performance.now()+ms
  if (ms>17) await sleep(ms-16)
  while (performance.now()<until) await new Promise(resolve=>setImmediate(resolve))
}
const seconds=process.argv.includes('--minute') ? 60 : 2
const dir=fs.mkdtempSync(fileURLToPath(new URL('../../../lab12-media-test-',import.meta.url)))
function ff(source,out,...args) {
  execFileSync('ffmpeg',['-loglevel','error','-nostdin','-f','lavfi','-i',source,...args,
    path.join(dir,out)],{windowsHide:true})
}
async function reference(file,fps) {
  const d=decodeMedia(path.join(dir,file),fps), frames=[]
  const timeout=performance.now()+15000
  try {
    while (!d.eof || d.queue.length) {
      if (d.error) throw Error(d.error)
      assert.ok(performance.now()<timeout,'decoder timeout')
      if (!d.queue.length) { await sleep(2); continue }
      const frame=d.shift()
      frames.push({pts:frame.pts,crc:crc32(frame.pixels)})
    }
  } finally { d.close() }
  return frames
}

const control=dgram.createSocket('udp4'), media=dgram.createSocket('udp4')
let socket, seq=0, session=0, frame, mask, token, lost, received=0
const pixels=Buffer.alloc(19200)
async function rpc(type,data,expectedError) {
  const p=once(control,'message',{signal:AbortSignal.timeout(6000)})
  control.send(encode(type,session,++seq,data),CONTROL,'127.0.0.1')
  const r=decode((await p)[0])
  assert.equal(r.id,seq)
  assert.equal(r.flags,expectedError ? 6:2,r.data.toString())
  if (expectedError) assert.equal(r.data.toString(),expectedError)
  if (type===HELLO) session=r.session
  assert.equal(r.session,session)
  return r.data
}
async function start(name,fps) {
  token=await rpc(START,Buffer.concat([Buffer.from([fps]),Buffer.from('/'+name)]))
  frame=token.readUInt32BE()
  mask=0
}
async function ready(missing=65535) {
  const b=Buffer.alloc(10)
  token.copy(b)
  b.writeUInt32BE(frame,4)
  b.writeUInt16BE(missing,8)
  for (let i=0;i<500;i++) {
    const r=await rpc(READY,b)
    if (r[0]===END) return -1
    if (r[0]===SENT) return r.readUInt32BE(4)
    assert.equal(r[0],WAIT)
    await delay(Math.max(1,r.readUInt16BE(2)))
  }
  throw Error('READY timeout')
}
async function waitFrame(want=65535) {
  const until=performance.now()+1000
  while(mask!==want && performance.now()<until) await delay(1)
  assert.equal(mask,want)
}

try {
  ff('color=red:size=80x80','still.png','-frames:v','1')
  ff('color=blue:size=320x120','wide.jpg','-frames:v','1')
  ff('testsrc=size=80x60:rate=10:duration=0.4','steps.gif','-vf',
     'setpts=if(lt(N\\,2)\\,N\\,N+2)','-fps_mode','passthrough','-loop','0')
  ff('testsrc2=size=160x120:rate=20:duration='+seconds,'clip.mp4','-c:v','mpeg4','-q:v','3')
  const gif=await reference('steps.gif',20)
  assert.deepEqual(gif.map(f=>Math.round(f.pts)),[0,100,400,500])
  assert.equal(new Set(gif.map(f=>f.crc)).size,4)
  const expected=await reference('clip.mp4',20)
  assert.equal(expected.length,seconds*20)
  for (const rate of [10,30]) assert.equal((await reference('clip.mp4',rate)).length,seconds*rate)

  socket=listen(true,filesystem(dir)).socket
  await once(socket,'listening')
  control.bind(CONTROL,'127.0.0.2')
  await once(control,'listening')
  media.bind(MEDIA,'127.0.0.2')
  await once(media,'listening')
  const hd=new Map()
  media.on('message',(p,peer)=>{
    assert.equal(peer.port,MEDIA)
    if (p.length===1304) {
      assert.equal(p.readUInt32BE(4),0x01280002)
      assert.equal(p.readUInt16BE(18),480)
      assert.equal(p.readUInt32BE(20),1280<<16)
      assert.equal(p.readUInt32BE(8),session)
      assert.equal(p.readUInt32BE(12),frame)
      const index=p.readUInt16BE(16)
      assert.ok(index<480)
      if (index!==lost) hd.set(index,p.subarray(24))
      return
    }
    assert.equal(p.length,1224)
    assert.equal(p.readUInt32BE(),0x4c31324e)
    assert.equal(p.readUInt32BE(4),0x01280002)
    assert.equal(p[5],PIXELS)
    assert.equal(p.readUInt16BE(18),16)
    assert.equal(p.readUInt32BE(20),1200<<16)
    assert.equal(p.readUInt32BE(8),session)
    assert.equal(p.readUInt32BE(12),frame)
    const part=p.readUInt16BE(16)
    assert.ok(part<16)
    ++received
    if (part===lost) return
    assert.equal(mask&(1<<part),0)
    p.copy(pixels,1200*part,24)
    mask|=1<<part
  })
  await rpc(HELLO)
  await rpc(START,Buffer.from('\0/../outside.png'),'DENIED')
  await rpc(START,Buffer.from('\x19/clip.mp4'),'BAD FPS')
  await rpc(START,Buffer.from('\x14/still.png'),'UNSUPPORTED MEDIA')
  await start('still.png',0)
  lost=5
  assert.equal(await ready(),0)
  await waitFrame(65535-32)
  lost=-1
  await ready(32)
  await waitFrame()
  assert.equal(received,17)
  for (let i=0;i<pixels.length;++i)
    assert.equal(pixels[i],i%160<20 || i%160>=140 ? 0:224)
  await start('wide.jpg',0)
  await ready()
  await waitFrame()
  assert.equal(pixels[0],0)
  assert.equal(pixels[60*160+80],3)
  await start('steps.gif',20)
  let played=0
  for (const f of gif) {
    assert.equal(await ready(),0)
    await waitFrame()
    assert.equal(crc32(pixels),f.crc)
    ++frame
    mask=0
    if (++played===2) {
      await rpc(HOLD,Buffer.concat([token,Buffer.of(1)]))
      await sleep(400)
      await rpc(HOLD,Buffer.concat([token,Buffer.of(0)]))
    }
  }
  assert.equal(await ready(),-1)
  console.log('PASS PNG/JPEG aspect and colors, missing fragment retry, GIF timestamps, pause/resume, 10/20/30 fps decode')
  await start('clip.mp4',20)
  let shown=0, skipped=0, first
  for (;;) {
    const skip=await ready()
    if (skip===-1) break
    first ??= performance.now()
    skipped+=skip
    await waitFrame()
    assert.equal(crc32(pixels),expected[shown+skipped].crc)
    // Emulate the 25 MHz / (800*525) vertical blank boundary.
    const t=performance.now()-first
    await delay(Math.ceil(t/16.8)*16.8-t)
    ++shown
    ++frame
    mask=0
  }
  console.log({seconds,shown,skipped,elapsedMs:Math.round(performance.now()-first)})
  assert.equal(shown+skipped,expected.length)
  assert.ok(shown>=expected.length*0.95)
  // A slow display should recover the timeline even after a whole FIFO.
  await start('clip.mp4',20)
  assert.equal(await ready(),0)
  await waitFrame()
  ++frame
  mask=0
  await sleep(500)
  const late=await ready()
  assert.ok(late>=8)
  await waitFrame()
  assert.equal(crc32(pixels),expected[1+late].crc)
  console.log('PASS skipped expired frames after 500 ms stall',late)
  await start('clip.mp4',10)
  const cancelled=Buffer.alloc(4)
  cancelled.writeUInt32BE(seq)
  await rpc(CANCEL,cancelled)
  await rpc(READY,Buffer.concat([token,Buffer.alloc(6)]),'STALE STREAM')
  await start('still.png',128)
  lost=479
  assert.equal(await ready(),0)
  const until=performance.now()+3000
  while(hd.size<479 && performance.now()<until) await delay(3)
  assert.equal(hd.size,479)
  const req=Buffer.alloc(68)
  token.copy(req); req.writeUInt32BE(frame,4); req.writeUInt32BE(0x80000000,64)
  lost=-1
  assert.equal((await rpc(READY,req))[0],SENT)
  while(hd.size<480 && performance.now()<until+1000) await delay(2)
  assert.equal(hd.size,480)
  for (const row of hd.values()) {
    assert.equal(row.readUInt16LE(0),0)
    assert.equal(row.readUInt16LE(640),0xf00)
  }
  console.log('PASS native 640x480 RGB444 UDP, selective repair of row 479')
  console.log('PASS UDP 4013 CRC and playback cadence with simulated vblank, cancel and stale stream')
} finally {
  socket?.close()
  control.close()
  media.close()
  for (const name of ['still.png','wide.jpg','steps.gif','clip.mp4']) {
    const file=path.join(dir,name)
    if (fs.existsSync(file)) fs.unlinkSync(file)
  }
  fs.rmdirSync(dir)
}
