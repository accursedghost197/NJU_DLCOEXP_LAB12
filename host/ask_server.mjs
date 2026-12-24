// A single local stdio peer. Reuse the process, never a thread or a prompt.
import { spawn } from 'node:child_process'
import { mkdtempSync, rmdirSync } from 'node:fs'
import { createInterface } from 'node:readline'
import { fileURLToPath } from 'node:url'

export const model='gpt-6.3-astra', effort='low'
const tools=[
  ['list_dir','List names in a relative directory. Use . for the current directory.'],
  ['read_text','Read one ASCII text file up to 16384 bytes.'],
  ['make_dir','Stage a new directory under an existing or staged directory.'],
  ['write_text','Stage a file via the writable terminal service. Create or replace up to 16384 ASCII bytes. Read existing files this turn first. Provide complete text. /src/*.cpp is compiled before staging; fix errors and retry.']
].map(([name,description])=>{
  const properties={path:{type:'string',description:'Relative path within the current terminal directory'}}
  if (name==='write_text') properties.text={type:'string'}
  return {type:'function',name,description,deferLoading:false,
    inputSchema:{type:'object',properties,required:Object.keys(properties),additionalProperties:false}}
})
const args=['app-server','--listen','stdio://',
  '-c','model_reasoning_effort="low"',
  '-c','approval_policy="never"','-c','sandbox_mode="read-only"',
  '-c','web_search="disabled"','-c','project_doc_max_bytes=0',
  '-c','mcp_servers={}','-c','plugins={}',
  // Empty maps can still inherit desktop tools. A disabled server needs
  // a valid transport even when the CLI never starts its command.
  '-c','mcp_servers.node_repl={enabled=false,command="disabled"}',
  '-c','mcp_servers.cua_repl={enabled=false,command="disabled"}',
  ...['shell_tool','unified_exec','apps','hooks','multi_agent','view_image',
    'image_generation','plugins','memories','computer_use'].flatMap(k=>['--disable',k])]

export function resident({executable,instructions,diagnostic,launch=spawn,
  timeout=90000,log=console.log}) {
  let peer, active, serial=0

  function close(p) {
    if (!p || p.closed) return
    p.closed=true
    if (peer===p) peer=undefined
    clearTimeout(p.timer)
    for (const waiter of p.calls.values()) waiter.reject(new Error('Codex disconnected'))
    p.calls.clear()
    p.child.kill()
  }
  function send(p,msg) {
    if (p.closed) throw new Error('Codex disconnected')
    p.child.stdin.write(JSON.stringify(msg)+'\n')
  }
  function call(p,method,params) {
    const id=++serial
    return new Promise((resolve,reject)=>{
      p.calls.set(id,{resolve,reject})
      send(p,{id,method,params})
    })
  }
  // Prepare exactly one empty, single-use thread while the board is idle.
  // Model discovery and startup can otherwise delay the first keystroke.
  function prepare(p) {
    const timer=setTimeout(()=>close(p),20000)
    p.next=call(p,'thread/start',{model,cwd:p.cwd,dynamicTools:tools,
      ephemeral:true,sandbox:'read-only',approvalPolicy:'never',environments:[],
      baseInstructions:instructions}).then(thread=>{
      if (thread.sandbox?.type!=='readOnly' || thread.approvalPolicy!=='never' ||
          !thread.thread?.ephemeral || !thread.thread.id) throw new Error('Unsupported session')
      if (thread.model!==model) throw new Error('Model mismatch')
      log('[ask] ready',model,effort)
      return thread.thread.id
    }).catch(()=>{ close(p); log('[ask] thread unavailable'); return null }).finally(()=>clearTimeout(timer))
  }
  function finish(j,error,text) {
    if (active!==j) return
    active=undefined
    clearTimeout(j.timer)
    if (j.thread && !j.p.closed) {
      call(j.p,'thread/unsubscribe',{threadId:j.thread}).catch(()=>{})
      prepare(j.p)
    }
    log('[ask]',model,effort,'first_ms',j.first ?? '-', 'total_ms',Date.now()-j.start,
      'retries',j.retries,error || 'done')
    j.done(error,text)
  }
  function receive(p,m) {
    if (p.closed) return
    if (m.id!=null) {
      if (m.method==='item/tool/call') {
        const j=active, v=m.params
        let success=false, text='Denied'
        if (j?.p===p && j.agent && j.turn && v?.threadId===j.thread && v.turnId===j.turn &&
            !v.namespace && tools.some(t=>t.name===v.tool) && v.callId && !j.calls.has(v.callId)) {
          j.calls.add(v.callId)
          try {
            const result=j.agent.invoke(v.tool,v.arguments)
            if (result?.then) {
              const reply=(success,text)=>{
                if (p.closed || active!==j) return
                log('[ask] tool',v.tool,success?'compiled':'failed')
                send(p,{id:m.id,result:{success,contentItems:[{type:'inputText',text}]}})
              }
              result.then(value=>reply(true,JSON.stringify(value)),
                e=>reply(false,e.reason || 'Board build failed')).catch(()=>close(p))
              return
            }
            text=JSON.stringify(result)
            success=true
          } catch(e) { text=e.reason || 'File I/O failed' }
          log('[ask] tool',v.tool,success?'ok':'failed')
        }
        return send(p,{id:m.id,result:{success,contentItems:[{type:'inputText',text}]}})
      }
      // Never approve shell commands, external tools or credential requests.
      if (m.method) return send(p,{id:m.id,error:{code:-32601,message:'Unsupported'}})
      const c=p.calls.get(m.id)
      if (!c) return
      p.calls.delete(m.id)
      if (m.error) c.reject(new Error(m.error.message))
      else c.resolve(m.result)
      return
    }
    const j=active, v=m.params
    if (!j || j.p!==p || !j.thread || v?.threadId!==j.thread) return
    const item=v.item
    if (m.method==='turn/started') j.turn ??= v.turn.id
    if (m.method==='error' && v.willRetry) { ++j.retries; return }
    if (m.method==='item/started' && item.type==='agentMessage' && item.phase==='final_answer')
      j.item=item.id
    if (m.method==='item/agentMessage/delta' && j.item && v.itemId===j.item) {
      j.first ??= Date.now()-j.start
      j.text=(j.text+v.delta).slice(0,32768)
      j.update(j.text)
    }
    if (m.method==='item/completed' && item.type==='agentMessage' &&
        (item.phase==='final_answer' || item.phase==null)) {
      j.text=item.text
      j.first ??= Date.now()-j.start
    }
    if (m.method==='turn/completed') {
      if (v.turn.status!=='completed') return finish(j,diagnostic(v.turn.error?.message || ''))
      finish(j,j.text ? null:'Empty answer',j.text)
    }
  }
  function start() {
    if (peer) return peer
    const cmd=executable()
    if (!cmd) throw Object.assign(new Error('Codex CLI not found'),{code:'ENOENT'})
    const cwd=mkdtempSync(fileURLToPath(new URL('../../lab12-ask-',import.meta.url)))
    const cleanup=()=>{try { rmdirSync(cwd) } catch { log('[ask] temporary folder not empty') }}
    let child
    try { child=launch(cmd,args,{cwd,stdio:['pipe','pipe','pipe'],shell:false,windowsHide:true}) }
    catch(e) { cleanup(); throw e }
    const p=peer={child,cwd,calls:new Map()}
    function lost() {
      if (p.closed) return
      close(p)
      if (active?.p===p && active.submitted) finish(active,'Codex failed')
    }
    child.stdin.on('error',lost)
    child.on('error',lost)
    child.on('close',()=>{ lost(); cleanup() })
    child.stderr.on('data',buf=>{
      if (/timed out|retrying|stream disconnected/i.test(buf))
        log('[ask] transport timeout or retry')
    })
    createInterface({input:child.stdout}).on('line',line=>{
      try { receive(p,JSON.parse(line)) } catch { lost() }
    })
    p.timer=setTimeout(lost,20000)
    p.ready=(async()=>{
      await call(p,'initialize',{clientInfo:{name:'lab12',title:'Lab12',version:'1.0'},
        capabilities:{experimentalApi:true}})
      send(p,{method:'initialized',params:{}})
      const tools=await call(p,'mcpServerStatus/list',{})
      if (tools.nextCursor || tools.data.some(s=>Object.keys(s.tools || {}).length)) {
        p.error='External tools enabled'
        throw new Error(p.error)
      }
      const list=await call(p,'model/list',{limit:100})
      if (!list.data.some(x=>x.model===model &&
          x.supportedReasoningEfforts?.some(e=>e.reasoningEffort===effort))) {
        p.error='Astra low unavailable'
        throw new Error(p.error)
      }
      clearTimeout(p.timer)
      prepare(p)
    })().catch(()=>{
      if (p.cancelled) return
      close(p); log('[ask]',p.error || 'Agent unavailable')
    })
    return p
  }
  async function submit(j,input) {
    const p=j.p
    try {
      await p.ready
      if (active!==j) return
      if (p.closed) throw new Error('Startup failed')
      const threadId=await p.next
      if (active!==j) return
      if (!threadId || p.closed) throw new Error('Startup failed')
      j.thread=threadId
      j.submitted=true
      const {turn}=await call(p,'turn/start',{threadId:j.thread,environments:[],model,effort,
        input:[{type:'text',text:input,text_elements:[]}]})
      j.turn=turn.id
    } catch (e) {
      if (active!==j) return
      close(p)
      // Never replay a question after turn/start, even when its reply was lost.
      finish(j,j.submitted ? diagnostic(e.message) : p.error || 'Agent unavailable')
    }
  }
  function run(input,done,{update=()=>{},agent}={}) {
    if (active) throw new Error('Busy')
    const j=active={p:start(),start:Date.now(),done,update,agent,calls:new Set(),text:'',retries:0}
    j.timer=setTimeout(()=>{ close(j.p); finish(j,'Request timed out') },timeout)
    submit(j,input)
    return ()=>{
      if (active!==j) return
      active=undefined
      clearTimeout(j.timer)
      j.p.cancelled=true
      close(j.p)
    }
  }
  run.warm=()=>{try { start() } catch { log('[ask] CLI unavailable') }}
  // Probe the same restricted thread as ask, without creating a turn.
  run.check=async()=>{
    const p=start()
    await p.ready
    const thread=await p.next
    if (!thread || p.closed) throw new Error(p.error || 'Agent unavailable')
  }
  run.close=()=>{ if (peer) peer.cancelled=true; close(peer) }
  return run
}
