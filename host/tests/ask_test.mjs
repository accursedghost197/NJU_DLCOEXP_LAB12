// Default: no account or internet required. --live submits just the fixed
// Fibonacci question, using the same UDP and CLI path as the physical board.
import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import { once } from 'node:events'
import { setTimeout as delay } from 'node:timers/promises'
import { fileURLToPath } from 'node:url'
import fs from 'node:fs'
import path from 'node:path'
import dgram from 'node:dgram'
import { listen, service, HELLO, CONTROL, STATUS, CANCEL, encode, decode } from '../lab12d.mjs'
import { ASK, PREVIEW, CONFIRM, POLL, SAVE, APPLY, questions, runCLI, clean, windowsCLI } from '../codex.mjs'
import { filesystem, LIST } from '../files.mjs'

const live=process.argv.includes('--live')
const question='Why is fib 12 equal to 144?'
const dir=fs.mkdtempSync(fileURLToPath(new URL('../../../lab12-qa-test-',import.meta.url)))
const file=path.join(dir,'demo.cpp'), saved=path.join(dir,'notes','fib.txt')
const board=dgram.createSocket('udp4')
let socket, sid=0, seq=0
const jobs=[]
function simulate(prompt,done,{update,agent}) {
  const job={prompt,done,update,agent}
  jobs.push(job)
  return ()=>{job.cancelled=true}
}
async function rpc(type,data='',error,id=++seq) {
  const b=encode(type,sid,id,Buffer.from(data))
  const p=once(board,'message',{signal:AbortSignal.timeout(7000)})
  board.send(b,CONTROL,'127.0.0.1')
  const m=decode((await p)[0])
  if (type===HELLO) sid=m.session
  assert.equal(m.session,sid)
  assert.equal(m.id,id)
  assert.equal(m.type,type)
  assert.equal(m.flags,error?6:2,m.data.toString())
  if (error) assert.equal(m.data.toString(),error)
  return m.data
}
function poll(job,offset=0,error) {
  return rpc(POLL,Buffer.concat([job,Buffer.of(offset>>8,offset&255)]),error)
}
async function read(job) {
  let answer=''
  const deadline=Date.now()+100000
  for (;;) {
    const data=await poll(job,answer.length)
    if (!data[0]) {
      assert.ok(Date.now()<deadline)
      await delay(300)
      continue
    }
    assert.ok(data.length<=1089 && data.length>1)
    const text=data.subarray(1).toString()
    assert.match(text,/^[\x20-\x7e\n]+$/)
    answer+=text
    if (data[0]===1) return answer
    assert.equal(data[0],2)
  }
}
async function cancel() {
  const target=Buffer.alloc(4)
  target.writeUInt32BE(seq)
  await rpc(CANCEL,target)
}

async function udp(files) {
  socket=listen(true,files,live?undefined:simulate).socket
  await once(socket,'listening')
  board.bind(CONTROL,'127.0.0.2')
  await once(board,'listening')
  await rpc(HELLO)
  const job=await rpc(ASK,question)
  assert.equal(job.length,4)
  assert.deepEqual(await rpc(ASK,question,null,seq),job)
  if (live) {
    const answer=await read(job)
    assert.match(answer,/144/)
    console.log('PASS real Codex via UDP 4012\n'+answer)
    return
  }
  assert.equal(jobs.length,1)
  assert.deepEqual(JSON.parse(jobs[0].prompt),{pwd:'/',history:[],request:question})
  assert.deepEqual(await poll(job),Buffer.of(0))
  await rpc(ASK,'second','Busy')
  assert.equal((await rpc(STATUS)).toString(),'online')
  const full=clean('A'.repeat(1200)+'\n'+'0123456789\n'.repeat(700))
  assert.equal(full.length,8192)
  assert.ok(full.endsWith('[Answer truncated]'))
  jobs[0].done(null,full)
  assert.equal(await read(job),full)
  await rpc(SAVE,'../leak.txt','Use NAME.txt')
  await rpc(SAVE,'fib.txt')
  assert.equal(fs.readFileSync(saved,'ascii'),full)
  await rpc(SAVE,'fib.txt','EXISTS')
  await rpc(PREVIEW,'/../outside','DENIED')
  const preview=await rpc(PREVIEW,'/demo.cpp')
  assert.equal(preview.readUInt16BE(4),fs.statSync(file).size)
  assert.equal(preview.subarray(6).toString(),'/demo.cpp')
  assert.equal(jobs.length,1)
  await cancel()
  await rpc(CONFIRM,preview.subarray(0,4),'Expired request')
  const fresh=await rpc(PREVIEW,'/demo.cpp')
  fs.writeFileSync(file,'CHANGED AFTER PREVIEW')
  const ref=await rpc(CONFIRM,fresh.subarray(0,4))
  assert.equal(jobs.length,2)
  assert.match(jobs[1].prompt,/int main/)
  assert.doesNotMatch(jobs[1].prompt,/CHANGED/)
  await cancel()
  assert.ok(jobs[1].cancelled)
  jobs[1].done(null,'late')
  await poll(ref,0,'Expired request')
  const offline=await rpc(ASK,'offline')
  jobs[2].done('Offline')
  await poll(offline,0,'Offline')
  assert.match((await rpc(LIST,'/')).subarray(24).toString(),/demo.cpp/)
  await rpc(ASK,'reset')
  sid=0
  await rpc(HELLO)
  await rpc(STATUS)
  assert.ok(jobs[3].cancelled)
  await rpc(SAVE,'fib.txt','No answer')
  const first=await rpc(ASK,'Who are you?')
  const stream=(ticket,n)=>rpc(POLL,Buffer.concat([ticket,Buffer.of(n>>8,n&255,1)]))
  jobs[4].update('I am')
  assert.deepEqual(await poll(first),Buffer.of(0)) // legacy board
  assert.deepEqual(await stream(first,0),Buffer.from('\x03I am'))
  assert.deepEqual(await stream(first,4),Buffer.of(0))
  const page='I am'+'a'.repeat(1084)
  jobs[4].update(page)
  const part=await stream(first,4)
  assert.equal(part[0],3)
  assert.equal(part.length,1084)
  jobs[4].update(page+' here')
  assert.deepEqual(await stream(first,1087),Buffer.from('\x02a'))
  assert.deepEqual(await stream(first,1088),Buffer.from('\x03 here'))
  jobs[4].done(null,page+' here')
  assert.deepEqual(await stream(first,1093),Buffer.of(1))
  const next=await rpc(ASK,'+ Explain')
  assert.match(jobs[5].prompt,/Who are you\?/)
  jobs[5].done(null,'OK')
  assert.equal(await read(next),'OK')
  const fileRequest=await rpc(PREVIEW,'/demo.cpp')
  const fileJob=await rpc(CONFIRM,fileRequest.subarray(0,4))
  assert.doesNotMatch(jobs[6].prompt,/Who are you/)
  jobs[6].done(null,'file reply')
  await read(fileJob)
  await rpc(ASK,'+ Continue','No previous question')
  const askAt=(cwd,text)=>rpc(ASK,cwd+'\0'+text)
  const a=await askAt('/notes','Remember cat')
  jobs.at(-1).done(null,'Noted')
  await read(a)
  const b=await askAt('/notes','Which animal?')
  assert.deepEqual(JSON.parse(jobs.at(-1).prompt).history,[{q:'Remember cat',a:'Noted'}])
  jobs.at(-1).done(null,'cat')
  await read(b)
  const c=await askAt('/','Hello')
  assert.deepEqual(JSON.parse(jobs.at(-1).prompt).history,[])
  jobs.at(-1).done(null,'Hi')
  await read(c)
  assert.equal(await read(await rpc(ASK,'/new')),'Chat cleared')
  await rpc(ASK,'+ Continue','No previous question')
  await rpc(ASK,'/../notes\0read','DENIED')
  async function previous() {
    const ticket=await rpc(ASK,'First')
    jobs.at(-1).done(null,'old answer')
    assert.equal(await read(ticket),'old answer')
  }
  await previous()
  const failed=await rpc(ASK,'Second')
  jobs.at(-1).done('Offline')
  await poll(failed,0,'Offline')
  await rpc(SAVE,'fib.txt','No answer')
  await previous()
  await rpc(ASK,'Cancel me')
  await cancel()
  await rpc(SAVE,'fib.txt','No answer')
  await previous()
  const partial=await rpc(ASK,'Long response')
  jobs.at(-1).done(null,'x'.repeat(2000))
  assert.equal((await poll(partial))[0],2)
  await cancel()
  await rpc(SAVE,'fib.txt','No answer')
  await previous()
  await rpc(PREVIEW,'/demo.cpp')
  await cancel()
  await rpc(SAVE,'fib.txt','No answer')
  console.log('PASS no stale saves after failed, cancelled, unread or preview-only questions')
  const stage=async()=>{
    const id=await askAt('/','edit demo.cpp')
    const j=jobs.at(-1)
    j.agent.invoke('read_text',{path:'demo.cpp'})
    j.agent.invoke('write_text',{path:'demo.cpp',text:'accepted'})
    return {id,j}
  }
  const review=id=>rpc(POLL,Buffer.concat([id,Buffer.of(0,0,3)]))
  const before=fs.readFileSync(file,'ascii')
  const rejected=await stage()
  rejected.j.done(null,'Proposed')
  await rpc(APPLY,rejected.id,'No pending changes')
  const prompt=await review(rejected.id)
  assert.equal(prompt[0],4)
  assert.match(prompt.toString(),/Edit \/demo.cpp/)
  await cancel()
  await rpc(APPLY,rejected.id,'Expired request')
  await rpc(SAVE,'fib.txt','No answer')
  const failedEdit=await stage()
  failedEdit.j.done('Offline')
  await poll(failedEdit.id,0,'Offline')
  const old=await stage()
  old.j.done(null,'Proposed')
  await poll(old.id,0,'Update bit for edits')
  const disconnected=await stage()
  disconnected.j.done(null,'Proposed')
  await review(disconnected.id)
  sid=0
  await rpc(HELLO)
  await rpc(STATUS)
  await rpc(APPLY,disconnected.id,'Expired request')
  assert.equal(fs.readFileSync(file,'ascii'),before)
  const approved=await stage()
  approved.j.done(null,'Proposed')
  assert.equal((await review(approved.id))[0],4)
  assert.equal(fs.readFileSync(file,'ascii'),before)
  assert.deepEqual(await rpc(APPLY,approved.id),Buffer.of(1))
  assert.equal(fs.readFileSync(file,'ascii'),'accepted')
  fs.writeFileSync(file,'local edit')
  assert.deepEqual(await rpc(APPLY,approved.id,null,seq),Buffer.of(1))
  assert.equal(fs.readFileSync(file,'ascii'),'local edit')
  await rpc(APPLY,approved.id,'Expired request')
  console.log('PASS staged edits, cancellation, failed turns, old board, reconnect, explicit approval and replay')
  console.log('PASS live chunks, legacy polling, page boundary, history and file isolation')
  console.log('PASS UDP replay, busy, pagination, save, snapshot consent, cancel, late reply, offline files and reset')
}

async function runner() {
  const app='C:\\Program Files\\WindowsApps\\OpenAI.Codex_test\\app\\resources\\codex.exe'
  const cli='C:\\Tools\\codex.exe'
  const present=file=>file===app || file===cli
  assert.equal(windowsCLI({PATH:'C:\\Windows'},present,()=>app),app)
  assert.equal(windowsCLI({PATH:';"C:\\Tools"'},present,()=>app),cli)
  assert.equal(windowsCLI({PATH:'C:\\Tools',LAB12_CODEX_EXE:app},present),app)
  assert.equal(windowsCLI({LAB12_CODEX_EXE:'relative.exe'},present,()=>app),null)
  assert.equal(windowsCLI({},present,()=>''),null)
  assert.throws(()=>runCLI('test',()=>{},{command:null}),{code:'ENOENT'})
  assert.equal(clean('\x1b[31m“hi”\x1b[0m\t—…\r\nok\x00'),'"hi"    -...\nok')
  assert.equal(clean('hello 世界'),'Please retry in English.')
  const input='question & | $(echo test)'
  async function test(script,expected,mode='') {
    let child,exit,stop
    const result=await new Promise(resolve=>{
      stop=runCLI(input,(error,value)=>resolve(error||value),{
        command:app,
        timeout:mode==='timeout'?100:4000,
        launch(cmd,args,options) {
          assert.equal(cmd,app)
          assert.ok(!options.shell && args.includes('read-only') && args.at(-1)==='-')
          assert.equal(args[args.indexOf('--model')+1],'gpt-6.3-astra')
          assert.ok(args.includes('model_reasoning_effort="low"'))
          assert.ok(!args.join(' ').includes(input))
          assert.deepEqual(fs.readdirSync(options.cwd),[])
          child=mode==='missing'?spawn('lab12-missing-codex',[],options):
            spawn(process.execPath,['-e',script],options)
          exit=new Promise(r=>child.once('close',r))
          return child
        }
      })
      if (mode==='cancel') stop()
    })
    await exit
    assert.equal(result,expected)
    if (['cancel','timeout'].includes(mode)) assert.ok(child.killed)
  }
  await test("process.stdin.on('data',b=>{if(String(b).includes('Answer in English')&&String(b).includes('echo test')) console.log('OK')})",'OK')
  await test('','Codex CLI not found','missing')
  await test("console.error('401 Unauthorized'); process.exitCode=1",'Login required')
  await test("console.error('network unreachable'); process.exitCode=1",'Offline')
  await test('setInterval(()=>{},1000)','Request timed out','timeout')
  await test('setInterval(()=>{},1000)','Cancelled','cancel')
  let runs=0
  const server=service(null,null,questions(null,()=>{++runs;return ()=>{}}))
  const session=decode(server.handle(encode(HELLO,0,1))).session
  const old=encode(ASK,session,2,Buffer.from('hi'))
  server.handle(old)
  server.handle(encode(CANCEL,session,3,Buffer.of(0,0,0,2)))
  for(let i=4;i<150;i++) server.handle(encode(STATUS,session,i))
  assert.equal(server.handle(old),undefined)
  assert.equal(runs,1)
  console.log('PASS stdin, ASCII, missing CLI, login, timeout, child shutdown and replay beyond cache')
}
try {
  fs.mkdirSync(path.dirname(saved))
  fs.writeFileSync(file,'int main() { return 0; }\r\n')
  await udp(filesystem(dir))
  if (!live) await runner()
} finally {
  socket?.close()
  board.close()
  for (const f of [file,saved]) if (fs.existsSync(f)) fs.unlinkSync(f)
  fs.rmdirSync(path.dirname(saved))
  fs.rmdirSync(dir)
}
