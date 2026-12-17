// A single local stdio peer. Reuse the process, never a thread or a prompt.
import { spawn } from 'node:child_process'
import { mkdtempSync, rmdirSync } from 'node:fs'
import { createInterface } from 'node:readline'
import { fileURLToPath } from 'node:url'

const args=['app-server','--listen','stdio://',
  '-c','approval_policy="never"','-c','sandbox_mode="read-only"',
  '-c','web_search="disabled"','-c','project_doc_max_bytes=0',
  '-c','mcp_servers={}','-c','plugins={}',
  '-c','mcp_servers.node_repl.enabled=false','-c','mcp_servers.cua_repl.enabled=false',
  ...['shell_tool','unified_exec','apps','hooks','multi_agent','view_image',
    'image_generation','plugins','memories','computer_use'].flatMap(k=>['--disable',k])]

export function resident({executable,instructions,diagnostic,fallback,launch=spawn,
  model=process.env.LAB12_CODEX_MODEL || 'gpt-6-luna',timeout=90000,log=console.log}) {
  let peer, active, serial=0, useExec=false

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
    p.next=call(p,'thread/start',{model:p.model.model,cwd:p.cwd,
      ephemeral:true,sandbox:'read-only',approvalPolicy:'never',environments:[],
      baseInstructions:instructions}).then(thread=>{
      if (thread.sandbox?.type!=='readOnly' || thread.approvalPolicy!=='never' ||
          !thread.thread?.ephemeral || !thread.thread.id) throw new Error('Unsupported session')
      log('[ask] ready',p.model.model)
      return thread.thread.id
    }).catch(()=>{ close(p); return null }).finally(()=>clearTimeout(timer))
  }
  function finish(j,error,text) {
    if (active!==j) return
    active=undefined
    clearTimeout(j.timer)
    if (j.thread && !j.p.closed) {
      call(j.p,'thread/unsubscribe',{threadId:j.thread}).catch(()=>{})
      prepare(j.p)
    }
    log('[ask]',j.p.model?.model,'first_ms',j.first ?? '-', 'total_ms',Date.now()-j.start,
      'retries',j.retries,error || 'done')
    j.done(error,text)
  }
  function receive(p,m) {
    if (p.closed) return
    if (m.id!=null) {
      // No approvals, dynamic tools or credential requests from the child.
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
      if (tools.nextCursor || tools.data.some(s=>Object.keys(s.tools || {}).length))
        throw new Error('External tools enabled')
      const list=await call(p,'model/list',{limit:100})
      p.model=list.data.find(x=>x.model===model) || list.data.find(x=>x.isDefault)
      if (!p.model) throw new Error('No model')
      clearTimeout(p.timer)
      prepare(p)
    })().catch(()=>{
      if (p.cancelled) return
      close(p); useExec=true; log('[ask] using isolated exec fallback')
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
      await call(p,'turn/start',{threadId:j.thread,environments:[],
        effort:p.model.supportedReasoningEfforts?.some(e=>e.reasoningEffort==='low')?'low':undefined,
        input:[{type:'text',text:input,text_elements:[]}]})
    } catch (e) {
      if (active!==j) return
      close(p)
      // Never replay a question after turn/start, even when its reply was lost.
      if (j.submitted) return finish(j,diagnostic(e.message))
      clearTimeout(j.timer)
      active=undefined
      try { j.stopExec=fallback(input,j.done) }
      catch { j.done('Codex failed') }
    }
  }
  function run(input,done,{update=()=>{}}={}) {
    if (useExec) return fallback(input,done)
    if (active) throw new Error('Busy')
    const j=active={p:start(),start:Date.now(),done,update,text:'',retries:0}
    j.timer=setTimeout(()=>{ close(j.p); finish(j,'Request timed out') },timeout)
    submit(j,input)
    return ()=>{
      if (j.stopExec) return j.stopExec()
      if (active!==j) return
      active=undefined
      clearTimeout(j.timer)
      j.p.cancelled=true
      close(j.p)
    }
  }
  run.warm=()=>{try { start() } catch { log('[ask] CLI unavailable') }}
  run.close=()=>{ if (peer) peer.cancelled=true; close(peer) }
  return run
}
