import { spawn } from 'node:child_process'
import { createHash, randomBytes } from 'node:crypto'
import { crc32 } from 'node:zlib'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'
import { filesystem, samples, validTarget } from './files.mjs'

export const BUILD=64, CHECK=65, MANIFEST=66, CHUNK=67, BOOT=68
const root=fileURLToPath(new URL('../',import.meta.url))
function fail(reason) { throw Object.assign(new Error(reason),{reason}) }
function requireThat(ok,reason='Invalid application ELF') { if (!ok) fail(reason) }
function target(b) {
  const name=b.toString('latin1')
  requireThat(validTarget(name),'Unknown target')
  return name
}

// Only the RV32I subset implemented by rv32ip_decode is executable.
function supported(word) {
  const op=word&127, f=(word>>>12)&7, high=word>>>25
  switch (op) {
    case 0x37: case 0x17: case 0x6f: return true
    case 0x67: return f===0
    case 0x63: return f!==2 && f!==3
    case 3: return f<=2 || f===4 || f===5
    case 0x23: return f<=2
    case 0x33: return !high || (high===32 && (f===0 || f===5))
    case 0x13: return (f!==1 && f!==5) || !high || (f===5 && high===32)
    default: return false
  }
}
export function image(elf) {
  // ELF32 little endian, ET_EXEC, EM_RISCV, no compressed/float ABI flags.
  requireThat(elf.length>=52 && elf.readUInt32BE()===0x7f454c46 &&
    elf[4]===1 && elf[5]===1 && elf.readUInt16LE(16)===2 &&
    elf.readUInt16LE(18)===243 && elf.readUInt32LE(24)===0x10000 &&
    elf.readUInt32LE(36)===0 && elf.readUInt16LE(46)===40)
  const table=elf.readUInt32LE(32), count=elf.readUInt16LE(48), names=elf.readUInt16LE(50)
  requireThat(names<count && table+count*40<=elf.length)
  function field(i,n) { return elf.readUInt32LE(table+i*40+n) }
  function bytes(i) {
    const pos=field(i,16), size=field(i,20)
    requireThat(pos+size<=elf.length)
    return elf.subarray(pos,pos+size)
  }
  const strings=bytes(names)
  let code,data,bss=0,base
  for (let i=0;i<count;++i) {
    if (!(field(i,8)&2) || !field(i,20)) continue
    const at=field(i,0), end=strings.indexOf(0,at)
    requireThat(end>at)
    const name=strings.toString('ascii',at,end), addr=field(i,12)
    if (name==='.text' && addr===0x10000 && field(i,4)===1) code=bytes(i)
    else if (name==='.data' && addr===0x110000 && field(i,4)===1) data=bytes(i)
    else if (name==='.bss' && field(i,4)===8) { bss=field(i,20); base=addr }
    else fail('Unsupported application section')
  }
  requireThat(code && data && code.length<=32768 && data.length+bss<=28672 &&
    !((code.length|data.length|bss)&3) && (!bss || base===0x110000+data.length))
  for (let i=0;i<code.length;i+=4)
    requireThat(supported(code.readUInt32LE(i)),'Unsupported instruction at +'+i)
  // Ignore ELF symbols and temporary object names when identifying the image.
  const id=createHash('sha256').update([code.length,data.length,bss].join(','))
    .update(code).update(data).digest().readUInt32BE() || 1
  const header=Buffer.alloc(44)
  const words=[0x4c313241,0x01010000,id,0x10000,code.length,data.length,
    data.length,bss,crc32(code),crc32(data)]
  words.forEach((n,i)=>header.writeUInt32BE(n,4*i))
  header.writeUInt32BE(crc32(header.subarray(0,40)),40)
  return {id,header,segments:[code,data]}
}

function snapshot(files,name) {
  target(Buffer.from(name))
  const sample=samples.includes(name) ? fs.readFileSync(path.join(root,'apps',name+'.cpp')) : undefined
  return files.cppSource(name,sample)
}

// Check the exact staged bytes with the normal compiler and ELF validator.
// Never load, run or cache an unapproved program.
export function checkBoardSource(name,source) {
  if (!validTarget(name)) fail('Use /src/NAME.cpp with a valid target name')
  return compile(null,name,source,true)
}

export function compile(files,name,input=snapshot(files,name),checkOnly=false) {
  const source=input.replace(/^[ \t]*#[ \t]*include[ \t]*"io\.h"[ \t]*\r?$/gm,'')
  // The SDK header is force-included. No arbitrary includes or assembler.
  requireThat(!/#|%:|\\(?:\r?\n|[uU])|\b_*asm_*\b/.test(source),'Only io.h and simple C++ allowed')
  const dir=path.join(root,'build','apps')
  fs.mkdirSync(dir,{recursive:true})
  const job=fs.mkdtempSync(path.join(dir,'job-'))
  fs.writeFileSync(path.join(job,'main.cpp'),source,{flag:'wx'})
  const args=['/bin/sh','apps/sdk/build.sh','build/apps/'+path.basename(job)]
  const windows=process.platform==='win32'
  const child=spawn(windows?'wsl.exe':args[0],windows?['-d','Ubuntu','--exec',...args]:args.slice(1),
    {cwd:root,windowsHide:true,shell:false,stdio:['ignore','ignore','pipe']})
  let diagnostic='', aborted
  function stop(why='Cancelled') { aborted=why; child.kill('SIGKILL') }
  const result=new Promise((resolve,reject)=>{
    const timer=setTimeout(()=>stop('Build timed out'),20000)
    child.stderr.setEncoding('utf8').on('data',part=>{diagnostic+=part.slice(0,4096-diagnostic.length)})
    child.on('error',()=>{aborted='Compiler unavailable'})
    child.once('close',code=>{
      clearTimeout(timer)
      try {
        if (aborted) fail(aborted)
        if (code!==0) {
          const lines=diagnostic.split('\n')
          const message=lines.find(s=>/error:|overflow|undefined reference|not found|not supported|will not fit/i.test(s))
          if (checkOnly && /std::|cin|cout|printf|scanf/.test(diagnostic))
            fail('No std or keyboard. Use read_switches(), print_int(), print() and put_char().')
          fail('Build failed: '+(message || 'check toolchain').replace(/[^\x20-\x7e]/g,'?')
            .replace(/^.*?main\.cpp:/,'line ').slice(0,165))
        }
        const app=image(fs.readFileSync(path.join(job,'app.elf')))
        if (checkOnly) return resolve()
        fs.writeFileSync(path.join(job,'app.l12'),Buffer.concat([app.header,...app.segments]))
        resolve({...app,job})
      } catch(e) { reject(e) }
    })
  })
  if (checkOnly) return {stop,result:result.finally(()=>{
    for (const file of ['main.cpp','app.elf','app.dis']) {
      try { fs.unlinkSync(path.join(job,file)) } catch(e) { if (e.code!=='ENOENT') throw e }
    }
    fs.rmdirSync(job)
  })}
  return {stop,result}
}

export function builds(files,compileJob=compile) {
  const images=new Map()
  let job
  function cancel() {
    const old=job
    job=undefined
    old?.work?.stop()
  }
  function dispatch(type,b) {
    if (type===BUILD || type===BOOT) {
      const name=target(b)
      requireThat(!job?.work,'Build busy')
      const next={ticket:randomBytes(4)}
      const previous=images.get(name)
      // A failed read or rebuild must never leave an old image loadable.
      images.delete(name)
      const source=snapshot(files,name)
      if (type===BOOT && previous?.source===source) {
        next.app=previous
        images.set(name,previous)
      }
      else {
        const work=compileJob(files,name,source)
        next.work=work
        work.result.then(app=>{
          if (job!==next) return
          // Bound RAM as the shared source directory grows.
          if (images.size>=16) images.delete(images.keys().next().value)
          images.set(name,{...app,source})
          next.app=app
          next.work=null
        },err=>{
          if (job!==next) return
          next.error=err.reason || 'Build failed'
          next.work=null
        })
      }
      job=next
      return next.ticket
    }
    if (type===CHECK) {
      requireThat(job && b.equals(job.ticket),'Stale build')
      if (job.error) fail(job.error)
      return job.app ? job.app.header:Buffer.of(0)
    }
    if (type===MANIFEST) {
      const app=images.get(target(b))
      requireThat(app,'Build first')
      return app.header
    }
    requireThat(type===CHUNK && b.length===12,'Bad chunk')
    const app=[...images.values()].find(x=>x.id===b.readUInt32BE())
    requireThat(app,'Stale image')
    const section=app.segments[b.readUInt32BE(4)], offset=b.readUInt32BE(8)
    requireThat(section && !(offset%1024) && offset<section.length,'Bad offset')
    return Buffer.concat([b,section.subarray(offset,offset+1024)])
  }
  return {dispatch,cancel}
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href===import.meta.url) {
  const files=filesystem()
  const requested=process.argv.slice(2)
  for (const name of requested.length ? requested : samples) {
    const app=await compile(files,name).result
    console.log(name,app.id,app.segments.map(s=>s.length),app.job)
  }
}
