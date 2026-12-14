// In-memory protocol and timer tests. No NIC, FFmpeg or account required.
import assert from 'node:assert/strict'
import { service, encode, decode, HELLO, STATUS, CANCEL } from '../lab12d.mjs'
import { player, START, READY, HOLD, WAIT, SENT } from '../media.mjs'
import { LIST } from '../files.mjs'

function sessions() {
  let current, lists=0, resets=0
  const server=service({
    cancel(){++resets},
    dispatch(){++lists}
  },{
    cancel(){current=undefined},
    dispatch(type,data){current=data.toString()}
  })
  const hello=id=>decode(server.handle(encode(HELLO,0,id))).session
  const sid=hello(1)
  assert.equal(hello(1),sid)
  const send=(kind,id,text='')=>server.handle(encode(kind,sid,id,Buffer.from(text)))
  const confirmed=send(STATUS,2)
  assert.deepEqual(send(STATUS,2),confirmed)
  assert.equal(resets,1)
  send(LIST,3,'/')
  send(START,4,'old')
  const cancel=Buffer.of(0,0,0,4)
  const ack=send(CANCEL,5,cancel)
  send(START,6,'new')
  assert.deepEqual(send(CANCEL,5,cancel),ack)
  assert.equal(current,'new')
  for (let i=7;i<=140;++i) send(STATUS,i)
  assert.equal(send(LIST,3,'/'),undefined)
  assert.equal(send(START,4,'old'),undefined)
  assert.equal(send(CANCEL,5,cancel),undefined)
  assert.equal(lists,1)
  assert.equal(current,'new')
  // A delayed HELLO cannot replace the session, even after cache eviction.
  const offer=hello(1)
  assert.notEqual(offer,sid)
  assert.equal(current,'new')
  assert.ok(send(STATUS,141))
  assert.equal(server.handle(encode(STATUS,offer,99)),undefined)
  const next=hello(0xfffffffe)
  assert.ok(server.handle(encode(STATUS,next,0xffffffff)))
  assert.equal(current,undefined)
  assert.equal(send(STATUS,142),undefined)
  assert.ok(server.handle(encode(STATUS,next,1)))
  assert.equal(server.handle(encode(STATUS,next,0xfffffffd)),undefined)
  assert.equal(server.handle(encode(STATUS,offer,2)),undefined)
  // A soft reset can reuse the exact previous HELLO number.
  const again=hello(0xfffffffe)
  assert.notEqual(again,next)
  assert.ok(server.handle(encode(STATUS,again,0xffffffff)))
  console.log('PASS late HELLO, duplicate cancellation, cache eviction, rollover and restart')
}

function playback() {
  let now=0, closed=0
  const queue=[]
  const p=player({mediaPath(){return 'demo.gif'}},()=>{},{
    clock:()=>now,decode:()=>({queue,shift:()=>queue.shift(),close(){++closed}})
  })
  let token, frame
  function start(rate=20) {
    token=p.dispatch(START,Buffer.of(rate),1)
    frame=token.readUInt32BE()
  }
  function pull() {
    const body=Buffer.alloc(10)
    token.copy(body)
    body.writeUInt32BE(frame,4)
    body.writeUInt16BE(65535,8)
    return p.dispatch(READY,body,1)
  }
  function hold(paused) {p.dispatch(HOLD,Buffer.concat([token,Buffer.of(paused)]),1)}
  start()
  for (;now<10000;now+=1000) assert.equal(pull()[0],WAIT)
  assert.throws(pull,/DECODE TIMEOUT/)
  assert.equal(closed,1)
  start()
  hold(1)
  for (let i=0;i<20;++i) {now+=1000;hold(1);p.expire()}
  hold(0)
  queue.push({pts:0,duration:30000,pixels:Buffer.alloc(19200)})
  assert.equal(pull()[0],SENT)
  ++frame
  for (let i=0;i<29;++i) {
    now+=1000
    assert.deepEqual(pull().subarray(0,2),Buffer.of(WAIT,1))
  }
  now+=1000
  assert.deepEqual(pull().subarray(0,2),Buffer.of(WAIT,0))
  now+=10000
  assert.throws(pull,/DECODE TIMEOUT/)
  start(0)
  queue.push({pts:0,duration:0,pixels:Buffer.alloc(19200)})
  assert.equal(pull()[0],SENT)
  for (let i=0;i<20;++i) {now+=1000;hold(0);p.expire()}
  assert.equal(closed,2)
  p.cancel()
  assert.equal(closed,3)
  console.log('PASS decoder stall, pause, long GIF duration, still and resource cleanup')
}
sessions()
playback()
