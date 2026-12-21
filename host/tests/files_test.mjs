import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { crc32 } from 'node:zlib'
import { fileURLToPath } from 'node:url'
import dgram from 'node:dgram'
import { once } from 'node:events'
import { listen, CONTROL, service, encode, decode, HELLO, CANCEL } from '../lab12d.mjs'
import { filesystem, CD, LIST, READ, OPEN, MKDIR, BEGIN, DATA, COMMIT, FETCH } from '../files.mjs'
import { DIRECTORY, COMPLETE, SEARCH, COPY, MOVE, REMOVE, DELETE, CLOCK } from '../files.mjs'

const temp=fs.mkdtempSync(fileURLToPath(new URL('../../../lab12-fstest-', import.meta.url)))
const external=fs.mkdtempSync(temp+'-outside-')
const filename=path.join(temp,'note.txt')
const files=filesystem(temp), server=service(files)
let seq=0, sid=0, last
function rpc(type,payload='',error) {
  last=encode(type,type===HELLO ? 0:sid,++seq,Buffer.from(payload))
  const r=decode(server.handle(last))
  assert.equal(r.flags,error ? 6:2, r.data.toString())
  if (error) assert.equal(r.data.toString(),error)
  if (type===HELLO) sid=r.session
  return r.data
}
function begin(data,ver=Buffer.alloc(16),error) {
  const head=Buffer.alloc(22)
  ver.copy(head)
  head.writeUInt16BE(data.length,16)
  head.writeUInt32BE(crc32(data),18)
  return rpc(BEGIN,Buffer.concat([head,Buffer.from('/note.txt')]),error)
}
function send(t,data) {
  for(let pos=0;pos<data.length;pos+=1024) {
    const h=Buffer.alloc(6)
    t.copy(h)
    h.writeUInt16BE(pos,4)
    assert.deepEqual(rpc(DATA,Buffer.concat([h,data.subarray(pos,pos+1024)])),t)
    assert.deepEqual(decode(server.handle(last)).data,t)
  }
}
function fetchAll(page) {
  const parts=[]
  for (;;) {
    parts.push(page.subarray(24))
    if (!page.readUInt32BE(4)) return Buffer.concat(parts)
    page=rpc(FETCH,page.subarray(0,8))
  }
}

try {
  rpc(HELLO)
  assert.equal(rpc(CD,'/..').toString(),'/')
  rpc(MKDIR,'/notes')
  function browse(dir,start=0,error) {
    const b=Buffer.alloc(4)
    b.writeUInt32BE(start)
    const reply=rpc(DIRECTORY,Buffer.concat([b,Buffer.from(dir)]),error)
    if (error) return
    const [name,...rows]=reply.subarray(4).toString().split('\n')
    return [reply.readUInt32BE(),name,...rows.filter(Boolean)]
  }
  assert.deepEqual(browse('/notes'),[0,'/notes'])
  const children=Array.from({length:17},(_,i)=>'file '+String(i).padStart(2,'0')+'.txt')
  for (const name of children) fs.writeFileSync(path.join(temp,'notes',name),'ok')
  fs.mkdirSync(path.join(temp,'notes','zz'))
  assert.deepEqual(browse('/notes'),[18,'/notes','zz/',...children.slice(0,13)])
  assert.deepEqual(browse('/notes',14),[18,'/notes',...children.slice(13)])
  assert.deepEqual(browse('/notes/..'),[1,'/','notes/'])
  browse('/../',0,'DENIED')
  browse('/notes/file 00.txt',0,'NOT A DIRECTORY')
  for (const name of children) fs.unlinkSync(path.join(temp,'notes',name))
  fs.rmdirSync(path.join(temp,'notes','zz'))
  console.log('PASS M13 directory paging, empty, spaces, folder ordering and boundaries')
  assert.match(rpc(CLOCK,'').toString(),/^\d\d:\d\d:\d\d$/)
  const tab=(s,d=0)=>rpc(COMPLETE,Buffer.concat([Buffer.of(d),Buffer.from(s)])).toString()
  assert.equal(tab('/no',1),'tes/\n')
  fs.writeFileSync(path.join(temp,'test1'),'a\nb test\nc')
  assert.equal(tab('/te'),'st1\n')
  rpc(COPY,'/test1\0/test2')
  assert.equal(tab('/te'),'st\ntest1  test2')
  rpc(COPY,'/test1\0/test2','EXISTS')
  rpc(MOVE,'/test2\0/test3')
  assert.equal(fs.existsSync(path.join(temp,'test2')),false)
  assert.equal(fetchAll(rpc(SEARCH,'test\0/test3')).toString(),'2 b test')
  rpc(REMOVE,'/notes','FILES ONLY')
  const oldTicket=rpc(REMOVE,'/test1').subarray(0,4)
  fs.writeFileSync(path.join(temp,'test1'),'changed')
  rpc(DELETE,oldTicket,'CONFLICT')
  for (const name of ['/test1','/test3']) {
    const t=rpc(REMOVE,name).subarray(0,4)
    assert.equal(rpc(DELETE,t).toString(),'Removed')
    rpc(DELETE,t,'EXPIRED')
  }
  console.log('PASS path completion, search, exclusive file operations and versioned removal')
  assert.equal(rpc(CD,'/notes/./').toString(),'/notes')
  for (const p of ['/../escape','/C:/a','//remote/a','/a:b','/a\\b','/con.txt','/abc.','/nul','/.lab12-x'])
    rpc(OPEN,p,'DENIED')
  fs.symlinkSync(external,path.join(temp,'link'),'junction')
  rpc(OPEN,'/link/foo','DENIED')
  rpc(MKDIR,'/link/bad','DENIED')
  fs.writeFileSync(path.join(temp,'测试.txt'),'local\r\nfile')
  const alias=rpc(LIST,'/').subarray(24).toString().match(/#\d+/)[0]
  assert.equal(fetchAll(rpc(READ,'/'+alias)).toString(),'local\nfile')
  for(let i=0;i<28;++i) fs.writeFileSync(path.join(temp,'listing'+i),'')
  assert.equal(fetchAll(rpc(LIST,'/')).toString().split('\n').length,30)
  const body=Buffer.from('abc\n'.repeat(512))
  const ticket=begin(body)
  send(ticket,body)
  const ver=rpc(COMMIT,ticket)
  assert.deepEqual(decode(server.handle(last)).data,ver)
  assert.deepEqual(fs.readFileSync(filename),body)
  const edit=rpc(OPEN,'/note.txt')
  assert.deepEqual(edit.subarray(8,24),ver)
  assert.deepEqual(fetchAll(edit),body)
  assert.deepEqual(fetchAll(rpc(READ,'/note.txt')),body)

  const next=Buffer.from('new')
  const token=begin(next,ver)
  send(token,next)
  fs.writeFileSync(filename,'local change')
  rpc(COMMIT,token,'CONFLICT')
  begin(next,ver,'CONFLICT')
  const fresh=rpc(OPEN,'/note.txt').subarray(8,24)
  const bad=begin(next,fresh)
  send(bad,Buffer.from('bad'))
  rpc(COMMIT,bad,'BAD SAVE')
  const cancelled=begin(next,fresh)
  send(cancelled,next)
  const id=Buffer.alloc(4); id.writeUInt32BE(seq)
  rpc(CANCEL,id)
  rpc(COMMIT,cancelled,'STALE SAVE')
  const broken=begin(next,fresh)
  send(broken,next)
  rpc(HELLO)
  rpc(COMMIT,broken,'STALE SAVE')
  assert.equal(fs.readFileSync(filename,'utf8'),'local change')
  assert.equal(fs.readdirSync(temp).some(s=>s.startsWith('.lab12-')),false)
  const replacement=begin(next,fresh)
  send(replacement,next)
  rpc(COMMIT,replacement)
  assert.equal(fs.readFileSync(filename,'utf8'),'new')
  fs.writeFileSync(filename,Buffer.alloc(2049,65))
  rpc(OPEN,'/note.txt','LIMIT 2048 BYTES')
  fs.writeFileSync(filename,Buffer.from([0,255]))
  rpc(OPEN,'/note.txt','ASCII TEXT ONLY')
  // Real UDP with the production listener, confined to two loopback IPs.
  const {socket}=listen(true, files)
  const client=dgram.createSocket('udp4')
  try {
    await once(socket,'listening')
    client.bind(CONTROL,'127.0.0.2')
    await once(client,'listening')
    let session=0, id=0
    async function roundtrip(type,bytes=Buffer.alloc(0)) {
      const waiting=once(client,'message',{signal:AbortSignal.timeout(10000)})
      client.send(encode(type,session,++id,bytes),CONTROL,'127.0.0.1')
      const [packet]=await waiting
      const r=decode(packet)
      assert.equal(r.id,id)
      assert.equal(r.flags,2)
      if (type===HELLO) session=r.session
      assert.equal(r.session,session)
      return r.data
    }
    await roundtrip(HELLO)
    const pathBytes=Buffer.from('/udp.txt'), content=Buffer.from('hi')
    const meta=await roundtrip(OPEN,pathBytes)
    assert.deepEqual(meta.subarray(8,24),Buffer.alloc(16))
    const header=Buffer.alloc(22)
    header.writeUInt16BE(2,16)
    header.writeUInt32BE(0xd8932aac,18)
    const ticket=await roundtrip(BEGIN,Buffer.concat([header,pathBytes]))
    await roundtrip(DATA,Buffer.concat([ticket,Buffer.alloc(2),content]))
    await roundtrip(COMMIT,ticket)
    assert.deepEqual(fs.readFileSync(path.join(temp,'udp.txt')),content)
    fs.writeFileSync(path.join(temp,'udp.txt'),'changed')
    assert.equal((await roundtrip(READ,pathBytes)).subarray(24).toString(),'changed')
    console.log('PASS UDP HELLO / OPEN / BEGIN / DATA / COMMIT / READ with disk round trip')
  } finally { client.close(); socket.close() }
  console.log('PASS files: paths, junction, aliases, pagination, 2 KiB, CRC, replay, conflicts, cancel, reconnect')
} finally {
  files.cancel()
  for(const e of fs.readdirSync(temp,{withFileTypes:true})) {
    const file=path.join(temp,e.name)
    if (e.isDirectory()) fs.rmdirSync(file)
    else fs.unlinkSync(file)
  }
  fs.rmdirSync(temp)
  fs.rmdirSync(external)
}
