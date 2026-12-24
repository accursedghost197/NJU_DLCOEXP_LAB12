// Test the resident client without a Codex account or network connection.
import assert from 'node:assert/strict'
import { EventEmitter } from 'node:events'
import { PassThrough } from 'node:stream'
import { setImmediate as tick } from 'node:timers/promises'
import { resident } from '../ask_server.mjs'

let launches=0, threads=0, submissions=0, exposed=false, available=true
const results=[]
const model='gpt-6.3-astra'
function launch(cmd,args,options) {
  assert.equal(cmd,'mock')
  assert.ok(args.includes('stdio://') && !options.shell)
  for (const name of ['node_repl','cua_repl'])
    assert.ok(args.includes('mcp_servers.'+name+'={enabled=false,command="disabled"}'))
  ++launches
  const child=new EventEmitter()
  for (const fd of ['stdin','stdout','stderr']) child[fd]=new PassThrough()
  child.kill=()=>{
    child.stdout.end()
    child.emit('close',1)
  }
  const send=obj=>child.stdout.write(JSON.stringify(obj)+'\n')
  child.stdin.on('data',async line=>{
    const {method,params,id,result}=JSON.parse(line)
    if (!method) { results.push(result?.success); return }
    const reply=result=>send({id,result})
    if (method==='initialize') reply({})
    if (method==='mcpServerStatus/list') reply({data:exposed?[{tools:{tool:{}}}]:[]})
    if (method==='model/list') reply({data:[{model:'local',isDefault:true},
      {model,supportedReasoningEfforts:available?[{reasoningEffort:'low'}]:[]}]})
    if (method==='thread/start') {
      assert.ok(params.ephemeral && params.sandbox==='read-only')
      assert.deepEqual(params.environments,[])
      assert.equal(params.model,model)
      assert.equal(params.dynamicTools.length,4)
      reply({model,thread:{id:String(++threads),ephemeral:true},approvalPolicy:'never',sandbox:{type:'readOnly'}})
    }
    if (method==='thread/unsubscribe') reply({})
    if (method!=='turn/start') return
    ++submissions
    assert.equal(params.model,model)
    assert.equal(params.effort,'low')
    const {threadId}=params
    const input=params.input[0].text
    assert.equal(threadId,String(threads))
    if (input==='crash') return child.kill()
    reply({turn:{id:'turn'}})
    if (input==='hang') return
    const notify=(method,data)=>send({method,params:{threadId,turnId:'turn',...data}})
    if (input==='cpp') {
      notify('turn/started',{turn:{id:'turn'}})
      for (const text of ['bad','good']) {
        send({method:'item/tool/call',id:98,params:{threadId,turnId:'turn',callId:text,
          tool:'write_text',arguments:{path:'a.cpp',text}}})
        await tick()
      }
    }
    if (input==='one') {
      notify('turn/started',{turn:{id:'turn'}})
      for (const change of [{threadId:'old'},{turnId:'old'},{tool:'shell'},{},{}])
        send({method:'item/tool/call',id:99,params:{threadId,turnId:'turn',callId:'save',
          tool:'write_text',arguments:{path:'file.txt',text:'hello'},...change}})
    }
    const item={type:'agentMessage',id:'visible',phase:'final_answer'}
    notify('item/started',{item:{...item,id:'note',phase:'commentary'}})
    notify('item/agentMessage/delta',{itemId:'note',delta:'HIDDEN'})
    notify('item/started',{item})
    notify('item/agentMessage/delta',{threadId:'stale',itemId:'visible',delta:'OLD'})
    for (const delta of ['Hello',' world']) notify('item/agentMessage/delta',{itemId:'visible',delta})
    notify('item/completed',{item:{...item,text:'Hello world'}})
    notify('turn/completed',{turn:{status:'completed'}})
  })
  return child
}
const run=resident({executable:()=>'mock',launch,instructions:'English only',timeout:150,
  log(){},diagnostic:()=>'Codex failed'})
const chunks=[], actions=[]
const ask=input=>new Promise(resolve=>run(input,(err,text)=>resolve(err || text),
  {update:s=>chunks.push(s),agent:{invoke:(tool,args)=>actions.push([tool,args])}}))
try {
  run.warm()
  await run.check()
  assert.equal(threads,1)
  assert.equal(submissions,0)
  assert.equal(await ask('one'),'Hello world')
  assert.deepEqual(results,[false,false,false,true,false])
  assert.deepEqual(actions,[['write_text',{path:'file.txt',text:'hello'}]])
  assert.deepEqual(chunks,['Hello','Hello world'])
  assert.equal(await ask('two'),'Hello world')
  assert.equal(launches,1)
  assert.equal(submissions,2)
  const cpp=await new Promise(resolve=>run('cpp',(e,text)=>resolve(e || text),{agent:{
    async invoke(tool,args) {
      if (args.text==='bad') throw Object.assign(Error(),{reason:'Build failed'})
      return {compiled:'RV32I OK'}
    }
  }}))
  assert.equal(cpp,'Hello world')
  assert.deepEqual(results.slice(-2),[false,true])
  const stop=run('hang',()=>assert.fail('callback after cancellation'))
  await tick()
  stop()
  assert.equal(await ask('crash'),'Codex failed')
  assert.equal(await ask('hang'),'Request timed out')
  assert.equal(submissions,6)
  exposed=true
  await assert.rejects(run.check(), /External tools enabled/)
  assert.equal(await ask('guard'),'External tools enabled')
  exposed=false
  available=false
  await assert.rejects(run.check(), /Astra low unavailable/)
  assert.equal(await ask('model'),'Astra low unavailable')
  assert.equal(submissions,6)
  console.log('PASS prewarm, process reuse, independent threads, final-only deltas, cancellation, crash, timeout and tool isolation')
} finally { run.close() }
