// Run with Node.js 22.2+. No external packages or administrator rights needed.
import { filesystem, share, CD, CLOCK, APPS, APP_COMPLETE } from './files.mjs'
import { player, START, HOLD } from './media.mjs'
import { questions, ASK, APPLY } from './codex.mjs'
import { builds, BUILD, BOOT } from './build.mjs'
import dgram from 'node:dgram'
import { randomInt } from 'node:crypto'
import { pathToFileURL } from 'node:url'

export const HELLO = 1, ECHO = 2, STATUS = 3, CANCEL = 4
export const CONTROL = 4012, MEDIA = 4013
export const host = '192.168.77.1', board = '192.168.77.2'

export function encode(type, session, id, data = Buffer.alloc(0), flags = 1) {
  if (data.length > 1200) throw new RangeError('Payload too long')
  const b = Buffer.alloc(24 + data.length)
  b.write('L12N')
  b[4] = 1
  b[5] = type
  b.writeUInt16BE(flags, 6)
  b.writeUInt32BE(session, 8)
  b.writeUInt32BE(id, 12)
  b.writeUInt16BE(1, 18)
  b.writeUInt16BE(data.length, 20)
  b.set(data, 24)
  return b
}

export function decode(b) {
  if (b.length < 24 || b.length > 1224 || b.readUInt32BE() !== 0x4c31324e ||
      b[4] !== 1 || b.readUInt32BE(16) !== 1 ||
      b.readUInt16BE(20) !== b.length - 24 || b.readUInt16BE(22)) return
  return { type: b[5], flags: b.readUInt16BE(6), session: b.readUInt32BE(8),
           id: b.readUInt32BE(12), data: b.subarray(24) }
}

// Single direct peer. HELLO retries are idempotent, older sessions cannot
// revive jobs. A request number identifies exactly one request body.
export function service(files,media,qa,apps) {
  let session = 0, latest = 0
  const replies = new Map(), offers = new Map()
  const stats = { calls: 0, duplicates: 0, rejected: 0 }
  function reject() { ++stats.rejected }
  function handle(b) {
    const m = decode(b)
    if (!m || m.flags !== 1 || !m.id) return reject()
    if (m.type === HELLO) {
      if (m.session || m.data.length) return reject()
      // An unsolicited or delayed HELLO cannot tear down a live transfer.
      // Keep retries stable until the board echoes the new nonce.
      const now=performance.now()
      const pending=offers.get(m.id)
      if (pending && now<pending.until) {
        ++stats.duplicates
        return encode(HELLO,pending.sid,m.id,undefined,2)
      }
      let sid
      do { sid=randomInt(1,0x100000000) }
      while (sid===session || [...offers.values()].some(o=>o.sid===sid))
      offers.delete(m.id)
      offers.set(m.id,{sid,until:now+3000})
      if (offers.size>16) offers.delete(offers.keys().next().value)
      ++stats.calls
      return encode(HELLO,sid,m.id,undefined,2)
    }
    if (!m.session) return reject()
    if (m.session!==session) {
      // RC1 sends STATUS. An older board can confirm with its first RPC.
      const offer=offers.get(m.id===1 ? 0xffffffff : m.id-1)
      if (!offer || offer.sid!==m.session || performance.now()>=offer.until) return reject()
      session=m.session
      offers.clear()
      files?.cancel()
      media?.cancel()
      qa?.reset()
      apps?.cancel()
      latest=0
      replies.clear()
    }
    const cached = replies.get(m.id)
    if (cached) {
      if (!cached.request.equals(b)) return reject()
      ++stats.duplicates
      return cached.reply
    }
    // One in-flight RPC. Compare all uncached IDs in serial-number order.
    if (latest && ((m.id-latest)|0)<=0) return reject()
    const application=m.type>=BUILD && m.type<=BOOT
    const question=m.type>=ASK && m.type<=APPLY
    let data, flags = 2
    switch (m.type) {
      case ECHO: data = m.data; break
      case STATUS:
        if (m.data.length) return reject()
        data = Buffer.from('online')
        break
      case CANCEL:
        if (m.data.length !== 4 || m.data.readUInt32BE()!==(m.id===1 ? 0xffffffff : m.id-1)) return reject()
        qa?.cancel()
        apps?.cancel()
        files?.cancel()
        media?.cancel()
        replies.set(m.data.readUInt32BE(), { request: Buffer.alloc(0) })
        break
      default:
        if (apps && application) {
          try { data=apps.dispatch(m.type,m.data) }
          catch (err) { flags=6; data=Buffer.from(err.reason || 'Build I/O error') }
        } else if (qa && question) {
          try { data=qa.dispatch(m.type,m.data) }
          catch (err) {
            flags=6
            data=Buffer.from(err.reason || (err.code==='EEXIST' ? 'EXISTS':'IO ERROR'))
          }
        } else if (media && m.type>=START && m.type<=HOLD) {
          try { data=media.dispatch(m.type,m.data,session) }
          catch (err) { flags=6; data=Buffer.from(err.reason || 'MEDIA ERROR') }
        } else if (files && ((m.type>=CD && m.type<=CLOCK) || (m.type>=APPS && m.type<=APP_COMPLETE))) {
          try { data = files.dispatch(m.type,m.data) }
          catch (err) {
            flags = 6
            data = Buffer.from(err.reason || (err.code==='EEXIST' ? 'EXISTS':'IO ERROR'))
          }
        } else { flags = 6; data = Buffer.from('Unsupported') }
    }
    const reply = encode(m.type, session, m.id, data, flags)
    latest=m.id
    ++stats.calls
    replies.set(m.id, { request: Buffer.from(b), reply })
    while (replies.size > 128) replies.delete(replies.keys().next().value)
    return reply
  }
  return { handle, stats }
}

export function listen(loopback = false, files = loopback ? null : filesystem(), run) {
  const socket = dgram.createSocket('udp4')
  const address = loopback ? '127.0.0.1' : host
  const pixels=files ? dgram.createSocket('udp4') : null
  const media=pixels && player(files,b=>pixels.send(b,MEDIA,loopback ? '127.0.0.2':board))
  const qa=files && questions(files,run)
  const apps=files && builds(files)
  const server=service(files,media,qa,apps)
  if (pixels) {
    pixels.on('error',e=>socket.emit('error',e))
    pixels.bind(MEDIA,address,()=>socket.bind(CONTROL,address))
  }
  socket.on('message', (b, peer) => {
    if (peer.address !== (loopback ? '127.0.0.2' : board) || peer.port !== CONTROL) return
    const reply = server.handle(b)
    if (reply) socket.send(reply, peer.port, peer.address)
  })
  if (files) {
    const timer = setInterval(()=>{ files.expire(); media.expire(); qa.expire() },1000).unref()
    if (!loopback) socket.once('listening',()=>qa.warm())
    socket.once('close', () => { clearInterval(timer); apps.cancel(); qa.close(); media.cancel(); pixels.close(); files.cancel() })
  }
  if (!pixels) socket.bind(CONTROL, address)
  return { socket, stats: server.stats }
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  const { socket, stats } = listen()
  console.log('Shared directory:', share)
  socket.on('listening', () => console.log(`lab12d listening on ${host}:${CONTROL} and UDP ${MEDIA} for ${board}`))
  socket.on('error', e => {
    console.error(e.message, 'Check the wired IPv4 address and UDP port.')
    process.exitCode = 1
    socket.close()
  })
  process.on('SIGINT', () => { console.log(stats); socket.close() })
}
