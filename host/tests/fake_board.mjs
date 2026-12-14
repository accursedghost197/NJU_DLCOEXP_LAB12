import assert from 'node:assert/strict'
import dgram from 'node:dgram'
import { once } from 'node:events'
import { listen, encode, decode, HELLO, STATUS, ECHO, CANCEL, CONTROL } from '../lab12d.mjs'

const { socket, stats } = listen(true)
const client = dgram.createSocket('udp4')
let id = 0, sid = 0, retry = 0
const rtt = []
try {
  await once(socket, 'listening')
  client.bind(CONTROL, '127.0.0.2')
  await once(client, 'listening')
  const send = b => client.send(b, CONTROL, '127.0.0.1')
  async function request(type, data, drop = false) {
    const b = encode(type, type === HELLO ? 0 : sid, ++id, data)
    for (let i = 0; i < 4; ++i) {
      const start = performance.now()
      const reply = new Promise(resolve => {
        const timer = setTimeout(() => { client.off('message', accept); resolve() }, 200)
        function accept(packet) {
          const m = decode(packet)
          if (!m || m.id !== id || m.type !== type ||
              (type !== HELLO && m.session !== sid) || (drop && !i)) return
          clearTimeout(timer)
          client.off('message', accept)
          resolve(m)
        }
        client.on('message', accept)
      })
      send(b)
      const response = await reply
      if (!response) { ++retry; continue }
      assert.equal(response.flags, 2)
      if (type === ECHO) {
        assert.deepEqual(response.data, data)
        rtt.push(performance.now()-start)
      }
      return response
    }
    throw Error('timeout')
  }
  sid = (await request(HELLO, undefined, true)).session
  assert.ok(sid)
  const old = sid
  sid = (await request(HELLO)).session
  assert.notEqual(old, sid)
  send(encode(ECHO, old, 88))
  const broken = encode(ECHO, sid, 99)
  broken[21] = 1
  send(broken)
  assert.equal((await request(STATUS)).data.toString(), 'online')
  await request(ECHO, Buffer.alloc(1200, 42), true)
  const cancel = Buffer.alloc(4)
  cancel.writeUInt32BE(id)
  await request(CANCEL, cancel)
  send(encode(ECHO, sid, id-1, Buffer.alloc(1200, 42)))
  assert.equal(stats.duplicates, 2)
  assert.equal(stats.calls, 5)
  rtt.length = 0
  retry = 0
  for (let i=0; i<1000; ++i) await request(ECHO, Buffer.from('L12N'))
  assert.equal(stats.rejected, 3)
  assert.equal(stats.calls, 1005)
  assert.equal(rtt.length, 1000)
  console.log('PASS UDP loopback', { ...stats, retry, replies: rtt.length,
    meanMs: rtt.reduce((a,b)=>a+b,0)/1000, maxMs: Math.max(...rtt) })
} finally { socket.close(); client.close() }
