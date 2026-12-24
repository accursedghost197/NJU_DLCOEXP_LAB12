// One trusted direct peer. File operations never invoke a shell.
import fs from 'node:fs'
import path from 'node:path'
import { createHash, randomBytes } from 'node:crypto'
import { crc32 } from 'node:zlib'
import { execFileSync } from 'node:child_process'
import { fileURLToPath } from 'node:url'

export const CD=16, LIST=17, READ=18, OPEN=19, MKDIR=20,
  BEGIN=21, DATA=22, COMMIT=23, FETCH=24, COMPLETE=25, SEARCH=26,
  COPY=27, MOVE=28, REMOVE=29, DELETE=30, CLOCK=31
export const APPS=69, NEW_APP=70, APP_COMPLETE=71, DIRECTORY=72
export const samples=['demo','ok','loop','panel']
export function validTarget(name) {
  return /^[A-Za-z_][A-Za-z0-9_-]{0,30}$/.test(name) && safeName(name+'.cpp')
}
export const share = fileURLToPath(new URL('../../lab12-share/', import.meta.url))
const zero = Buffer.alloc(16)
const version = data => createHash('sha256').update(data).digest().subarray(0,16)
const token = () => randomBytes(4)
const fail = code => { throw Object.assign(new Error(code), { reason: code }) }
const requireThat = (ok, code = 'BAD REQUEST') => { if (!ok) fail(code) }
const printable = b => b.every(c => c >= 32 && c <= 126)
const text = b => b.every(c => (c >= 32 && c <= 126) || c === 10 || c === 13 || c === 9)
const reserved = /^(?:con|prn|aux|nul|com[0-9¹²³]|lpt[0-9¹²³]|conin\$|conout\$) *(?:\.|$)/i
const safeName = s => s && !reserved.test(s) && !/[\\/:*?"<>|\x00-\x1f]|[ .]$/.test(s) &&
  !/^\.lab12-/i.test(s)

// lstat detects symlinks and junctions. Windows also has reparse tags that
// don't look like links to Node. Check all existing components in one call.
// The fixed script only reads attributes. Paths travel on stdin, never as code.
function checkAttributes(paths) {
  if (process.platform !== 'win32') return
  const shell = path.join(process.env.SystemRoot, 'System32/WindowsPowerShell/v1.0/powershell.exe')
  const script = [
    "$ErrorActionPreference='Stop'",
    '$json=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String([Console]::In.ReadToEnd()))',
    'foreach ($p in (ConvertFrom-Json $json)) { if ([IO.File]::GetAttributes($p) -band 1024) {exit 2} }',
    '[Console]::Write("ok")'
  ].join('\n')
  try {
    const out = execFileSync(shell, ['-NoLogo','-NonInteractive','-NoProfile','-Command',script], {
      windowsHide:true, timeout:5000, input:Buffer.from(JSON.stringify(paths)).toString('base64'),
      encoding:'utf8', stdio:['pipe','pipe','pipe']
    })
    requireThat(out === 'ok', 'DENIED')
  } catch { fail('DENIED') }
}

export function filesystem(directory = share) {
  const root = path.resolve(directory)
  if (!fs.existsSync(root)) fs.mkdirSync(root, {mode:0o700})
  const canon = fs.realpathSync.native(root)
  const aliases = new Map(), names = new Map()
  let reader, upload, removal, legacyCwd='/'

  function nameFor(name) {
    if (/^[ -~]+$/.test(name) && !/^#\d+$/.test(name) && name.length <= 60 && !name.startsWith(' ')) return name
    if (!names.has(name)) {
      const id = '#' + (names.size+1)
      names.set(name,id)
      aliases.set(id,name)
    }
    return names.get(name)
  }

  function resolve(raw, missing = false, cd = false, batch) {
    requireThat(raw.length && raw.length <= 255 && printable(raw), 'DENIED')
    const virtual = raw.toString('ascii')
    requireThat(virtual.startsWith('/') && !virtual.includes('//'), 'DENIED')
    const parts = []
    for (const segment of virtual.split('/')) {
      if (!segment || segment === '.') continue
      if (segment === '..') {
        if (!parts.length && !cd) fail('DENIED')
        parts.pop()
        continue
      }
      const name = /^#\d+$/.test(segment) ? aliases.get(segment) : segment
      requireThat(safeName(name), 'DENIED')
      parts.push(name)
    }
    const checked = []
    let file = root, stat
    for (let i=0; i<=parts.length; ++i) {
      if (i) file = path.join(file, parts[i-1])
      stat = fs.lstatSync(file, {throwIfNoEntry:false})
      if (batch?.dirs?.has(file)) {
        requireThat(!stat,'CONFLICT')
        continue
      }
      if (!stat && missing && i && i === parts.length) break
      if (!stat) fail('NOT FOUND')
      requireThat(!stat.isSymbolicLink() && (stat.isDirectory() || (stat.isFile() && stat.nlink===1)), 'DENIED')
      const rel = path.relative(canon,fs.realpathSync.native(file))
      requireThat(!path.isAbsolute(rel) && rel !== '..' && !rel.startsWith('..'+path.sep), 'DENIED')
      if (i<parts.length && !stat.isDirectory()) fail('NOT A DIRECTORY')
      checked.push(file)
    }
    if (batch?.collect) checked.forEach(p=>batch.collect.add(p))
    else if (!batch?.validated || checked.some(p=>!batch.validated.has(p))) checkAttributes(checked)
    const normalized = '/' + parts.map(nameFor).join('/')
    requireThat(normalized.length<=255, 'PATH TOO LONG')
    return {file, stat, normalized}
  }

  requireThat(resolve(Buffer.from('/')).stat.isDirectory(), 'DENIED')
  if (root===path.resolve(share)) {
    for (const name of ['notes','media','src']) {
      const file=path.join(root,name)
      if (!fs.lstatSync(file,{throwIfNoEntry:false})) fs.mkdirSync(file,{mode:0o700})
    }
  }
  function cancel() {
    if (reader?.fd !== undefined) fs.closeSync(reader.fd)
    reader = upload = removal = undefined
  }
  function expire() {
    if (Date.now() > (reader || upload || removal)?.until) cancel()
  }
  function inspect(entry,limit=2048) {
    if (!entry.stat) return {data:Buffer.alloc(0), ver:zero}
    requireThat(entry.stat.isFile(), 'IS A DIRECTORY')
    requireThat(entry.stat.size <= limit, 'LIMIT '+limit+' BYTES')
    const data = fs.readFileSync(entry.file)
    requireThat(data.length<=limit && text(data), 'ASCII TEXT ONLY')
    return {raw:data, data:Buffer.from(data.toString('ascii').replace(/\r\n?/g,'\n')), ver:version(data)}
  }

  // Shared by the editor and the agent. Never replace an unread version.
  function store(raw,data,ver,limit,batch) {
    const target=resolve(raw,true,false,batch)
    const temp=path.join(path.dirname(target.file),'.lab12-'+randomBytes(16).toString('hex'))
    const fd=fs.openSync(temp,'wx',0o600)
    try {
      try { fs.writeFileSync(fd,data); fs.fsyncSync(fd) } finally { fs.closeSync(fd) }
      const latest=resolve(raw,true,false,batch)
      requireThat(latest.file===target.file && inspect(latest,limit).ver.equals(ver),'CONFLICT')
      if (latest.stat) fs.renameSync(temp,latest.file)
      else fs.linkSync(temp,latest.file)
    } finally {
      try { fs.unlinkSync(temp) } catch (e) { if (e.code!=='ENOENT') throw e }
    }
    return version(data)
  }

  // Per-question capability. All names are relative to the board's pwd.
  function agent(cwd=legacyCwd,checkCpp) {
    function checkSegment(s) {
      const n=/^#\d+$/.test(s) ? aliases.get(s) : s
      requireThat(safeName(n) && !n.startsWith('.'),'DENIED')
    }
    requireThat(cwd.startsWith('/') && /^[ -~]+$/.test(cwd) && cwd.length<=255,'DENIED')
    if (cwd!=='/') cwd.slice(1).split('/').forEach(checkSegment)
    const base=cwd==='/' ? '' : cwd
    const limit=16384, seen=new Map(), pending=new Map(), dirs=new Set()
    let calls=0, closed=false, checking
    const failed=new Set()
    function invoke(tool,args) {
      requireThat(!closed,'EXPIRED')
      requireThat(++calls<=32,'TOOL LIMIT')
      const name=args?.path
      requireThat(typeof name==='string' && /^[ -~]+$/.test(name),'DENIED')
      const parts=name==='.' && tool==='list_dir' ? [] : name.split('/')
      parts.forEach(checkSegment)
      const raw=Buffer.from(parts.length ? base+'/'+name : cwd)
      const staged=pending.get(name)
      const entry=resolve(raw,!!staged || tool==='write_text' || tool==='make_dir',false,{dirs})
      requireThat(entry.normalized===raw.toString(),'DENIED')
      if (tool==='list_dir') {
        requireThat(staged?.dir || entry.stat?.isDirectory(),'NOT A DIRECTORY')
        const names=staged ? [] : fs.readdirSync(entry.file,{withFileTypes:true})
          .filter(d=>safeName(d.name) && !d.name.startsWith('.') && (d.isFile() || d.isDirectory()))
          .map(d=>nameFor(d.name)+(d.isDirectory()?'/':''))
        for (const [key,change] of pending) {
          if (path.posix.dirname(key)===name) names.push(path.posix.basename(key)+(change.dir?'/':''))
        }
        const entries=[...new Set(names)].sort((a,b)=>a.localeCompare(b,'en'))
        return {entries:entries.slice(0,256),more:entries.length>256}
      }
      if (tool==='make_dir') {
        requireThat(!entry.stat && !staged,'EXISTS')
        dirs.add(entry.file)
        pending.set(name,{raw,dir:true})
        return {staged:name}
      }
      requireThat(!staged?.dir,'IS A DIRECTORY')
      if (tool==='read_text') {
        if (staged) return {path:name,text:staged.data.toString('ascii')}
        const {data,ver}=inspect(entry,limit)
        seen.set(name,ver)
        return {path:name,text:data.toString('ascii')}
      }
      requireThat(tool==='write_text' && typeof args.text==='string','BAD REQUEST')
      const data=Buffer.from(args.text)
      requireThat(data.length<=limit && text(data),'ASCII ONLY, MAX 16384 BYTES')
      requireThat(!entry.stat || seen.has(name),'READ FILE BEFORE REPLACING')
      const ver=staged?.ver || seen.get(name) || zero
      requireThat(inspect(entry,limit).ver.equals(ver),'CONFLICT')
      const cpp=/^\/src\/([^/]+)\.cpp$/i.exec(raw.toString())
      if (checkCpp && cpp) {
        requireThat(!checking,'Compiler busy; retry sequentially')
        failed.add(name)
        pending.delete(name)
        requireThat(name.endsWith('.cpp'),'Use lowercase .cpp')
        if (entry.stat) requireThat(path.basename(fs.realpathSync.native(entry.file))===cpp[1]+'.cpp','Check target case')
        checking=checkCpp(cpp[1],data.toString('ascii'))
        return checking.result.then(()=>{
          requireThat(!closed,'EXPIRED')
          requireThat(inspect(resolve(raw,true,false,{dirs}),limit).ver.equals(ver),'CONFLICT')
          failed.delete(name)
          pending.set(name,{raw,data,ver,checked:true})
          return {staged:name,bytes:data.length,compiled:'RV32I OK; not run'}
        }).finally(()=>{ checking=undefined })
      }
      pending.set(name,{raw,data,ver})
      return {staged:name,bytes:data.length}
    }
    function review() {
      closed=true
      if (failed.size) { discard(); fail('C++ check failed. No changes staged.') }
      if (!pending.size) return ''
      const lines=['Pending changes:']
      for (const {raw,dir,data,ver,checked} of pending.values()) {
        const action=dir ? 'Mkdir' : ver.equals(zero) ? 'New' : 'Edit'
        lines.push(action+' '+raw+(dir ? '/' : ' ('+data.length+' B)'+(checked?' RV32I OK':'')))
      }
      return '\n'+lines.join('\n')
    }
    function discard() {
      closed=true
      checking?.stop()
      pending.clear()
      seen.clear()
      dirs.clear()
    }
    function apply() {
      requireThat(closed && pending.size,'NO CHANGES')
      // Validate the entire plan before changing the first file. Batch the
      // Windows attribute check so a large plan fits the board RPC timeout.
      const collect=new Set(), undo=[]
      const batch={validated:collect}
      try {
        for (const change of pending.values()) {
          const entry=resolve(change.raw,true,false,{dirs,collect})
          change.file=entry.file
        }
        checkAttributes([...collect])
        for (const change of pending.values()) {
          const entry=resolve(change.raw,true,false,{dirs,validated:collect})
          if (change.dir) continue
          const snapshot=inspect(entry,limit)
          requireThat(snapshot.ver.equals(change.ver),'CONFLICT')
          if (entry.stat) change.original=snapshot.raw
        }
        for (const change of pending.values()) {
          const {raw,dir,data,ver,file}=change
          if (dir) {
            const target=resolve(raw,true,false,batch)
            requireThat(!target.stat && target.file===file,'CONFLICT')
            fs.mkdirSync(file,{mode:0o700})
            collect.add(file)
          } else store(raw,data,ver,limit,batch)
          undo.push(change)
        }
      } catch (error) {
        // Never undo a subsequent laptop edit or remove a nonempty directory.
        let incomplete=false
        for (const {raw,dir,data,original} of undo.reverse()) {
          try {
            const entry=resolve(raw,false,false,batch)
            if (dir) fs.rmdirSync(entry.file)
            else if (original) store(raw,original,version(data),limit,batch)
            else {
              requireThat(inspect(entry,limit).ver.equals(version(data)),'CONFLICT')
              fs.unlinkSync(entry.file)
            }
          } catch { incomplete=true }
        }
        if (incomplete) fail('Check files before retry')
        throw error
      } finally { discard() }
    }
    return {cwd,invoke,review,apply,discard}
  }

  // Keep an open descriptor for cat. Offsets refer to the underlying bytes,
  // including CRLF. The board pauses between screens and pulls the next page.
  function page() {
    const r = reader
    let slice
    if (r.fd !== undefined) {
      const bytes = Buffer.alloc(1153)
      slice = bytes.subarray(0,fs.readSync(r.fd,bytes,0,bytes.length,r.offset))
      if (!text(slice)) { cancel(); fail('ASCII TEXT ONLY') }
    } else slice = r.data.subarray(r.offset,r.offset+1153)
    let take = Math.min(slice.length,1152)
    if (!r.edit) {
      let rows=0, col=0
      for (let i=0;i<take;++i) {
        if (slice[i]===13 && slice[i+1]===10) continue
        if (slice[i]===10 || slice[i]===13 || ++col===68) { ++rows; col=0 }
        if (rows===22) { take=i+1; break }
      }
      if (take && slice[take-1]===13 && slice[take]===10) --take
      if (take===1152 && take<slice.length) {
        const cut = slice.lastIndexOf(10, take-1)+1
        take = cut || 1088
      }
    }
    const more = take < slice.length
    let body = slice.subarray(0,take)
    if (!r.edit) body=Buffer.from(body.toString('ascii').replace(/\r\n?/g,'\n').replace(/\t/g,' '))
    r.offset+=take
    r.until=Date.now()+300000
    const head=Buffer.alloc(24)
    r.token.copy(head)
    if (more) head.writeUInt32BE(r.offset,4)
    r.ver.copy(head,8)
    if (!more) cancel()
    return Buffer.concat([head,body])
  }

  const collator=new Intl.Collator('en')
  function entries(entry,dirs=false,foldersFirst=false) {
    requireThat(entry.stat.isDirectory(),'NOT A DIRECTORY')
    return fs.readdirSync(entry.file,{withFileTypes:true})
      .filter(d=>safeName(d.name) && (d.isDirectory() || (!dirs && d.isFile())))
      .sort((a,b)=>(foldersFirst && Number(b.isDirectory())-Number(a.isDirectory())) ||
                   collator.compare(a.name,b.name))
      .map(d=>nameFor(d.name)+(d.isDirectory()?'/':''))
  }
  function complete(b) {
    const i=b.lastIndexOf(47)
    requireThat(i>=1 && b[0]<=1 && printable(b.subarray(1)))
    const dir=resolve(b.subarray(1,i+1)), prefix=b.subarray(i+1).toString()
    const names=entries(dir,!!b[0]).filter(n=>n.startsWith(prefix))
    return candidates(names,prefix)
  }
  function candidates(names,prefix) {
    requireThat(names.length,'No match')
    let common=names[0]
    for (const name of names) while (!name.startsWith(common)) common=common.slice(0,-1)
    const choices=names.length>1 ? names.slice(0,12).join('  ')+(names.length>12?'  ...':''):''
    return Buffer.from(common.slice(prefix.length)+'\n'+choices)
  }
  function regular(raw) {
    const entry=resolve(raw)
    requireThat(entry.stat.isFile(),'FILES ONLY')
    return entry
  }
  function dispatch(type, b) {
    expire()
    if (type===DELETE) {
      const r=removal
      requireThat(r && r.token.equals(b),'EXPIRED')
      removal=undefined
      const {file,stat}=regular(r.raw)
      requireThat(file===r.file && stat.ino===r.ino && stat.size===r.size &&
        stat.mtimeMs===r.time && version(fs.readFileSync(file)).equals(r.ver),'CONFLICT')
      fs.unlinkSync(file)
      return Buffer.from('Removed')
    }
    if (type===FETCH) {
      requireThat(reader && b.length===8 && reader.token.equals(b.subarray(0,4)) &&
        reader.offset===b.readUInt32BE(4), 'STALE PAGE')
      return page()
    }
    if (type===DATA || type===COMMIT) {
      const u=upload
      requireThat(u && b.length>=4 && u.token.equals(b.subarray(0,4)), 'STALE SAVE')
      if (type===DATA) {
        requireThat(b.length>6 && b.readUInt16BE(4)===u.used &&
          u.used+b.length-6<=u.data.length && text(b.subarray(6)))
        u.used+=b.copy(u.data,u.used,6)
        u.until=Date.now()+15000
        return u.token
      }
      requireThat(b.length===4 && u.used===u.data.length && crc32(u.data)===u.crc, 'BAD SAVE')
      upload=undefined
      return store(u.path,u.data,u.ver,2048)
    }

    cancel()
    // Each directory page is self-contained. The board requests an absolute offset.
    // 4 + 255 + 1 + 14*(60 + slash + newline) fits a single L12N reply.
    if (type===DIRECTORY) {
      requireThat(b.length>4)
      const start=b.readUInt32BE(0), dir=resolve(b.subarray(4))
      const names=entries(dir,false,true)
      const head=Buffer.alloc(4)
      head.writeUInt32BE(names.length)
      return Buffer.concat([head,Buffer.from(dir.normalized+'\n'+names.slice(start,start+14).join('\n'))])
    }
    if (type===NEW_APP) {
      const name=b.toString('latin1')
      requireThat(validTarget(name),'Invalid target')
      requireThat(!samples.includes(name),'Built-in target')
      const entry=resolve(Buffer.from('/src/'+name+'.cpp'),true)
      requireThat(!entry.stat,'EXISTS')
      const lines=['#include "io.h"','','int main() {','    print("Hello from '+name+'");','    return 0;','}','']
      fs.writeFileSync(entry.file,lines.join('\n'),{flag:'wx',mode:0o600})
      return Buffer.from('Created '+entry.normalized)
    }
    if (type===APPS || type===APP_COMPLETE) {
      requireThat(printable(b) && (type===APPS ? b.length===0 : b.length<=31))
      const names=new Set(samples)
      for (const item of entries(resolve(Buffer.from('/src')))) {
        if (item.endsWith('.cpp') && validTarget(item.slice(0,-4))) names.add(item.slice(0,-4))
      }
      const prefix=b.toString(), matches=[...names].filter(n=>n.startsWith(prefix)).sort()
      if (type===APP_COMPLETE) return candidates(matches,prefix)
      reader={data:Buffer.from(matches.join('\n')),ver:zero,token:token(),offset:0}
      return page()
    }
    if (type===CLOCK) return Buffer.from(new Date().toTimeString().slice(0,8))
    if (type===COMPLETE) return complete(b)
    if (type===REMOVE) {
      const {file,stat,normalized}=regular(b)
      requireThat(stat.size<=16*1024*1024,'DELETE LIMIT 16 MIB')
      removal={file,raw:Buffer.from(b),token:token(),ino:stat.ino,size:stat.size,time:stat.mtimeMs,
        ver:version(fs.readFileSync(file)),until:Date.now()+60000}
      return Buffer.concat([removal.token,Buffer.from(normalized)])
    }
    if (type===COPY || type===MOVE || type===SEARCH) {
      const sep=b.indexOf(0)
      requireThat(sep>0 && sep<b.length-1)
      const left=b.subarray(0,sep), right=b.subarray(sep+1)
      if (type===SEARCH) {
        requireThat(printable(left))
        const data=inspect(regular(right),65536).data.toString('ascii')
        const matches=data.split('\n').flatMap((s,i)=>s.includes(left.toString())?[String(i+1)+' '+s]:[])
        reader={data:Buffer.from(matches.join('\n') || '(no matches)'),ver:zero,token:token(),offset:0}
        return page()
      }
      const src=regular(left), dest=resolve(right,true)
      requireThat(!dest.stat,'EXISTS')
      if (type===COPY) fs.copyFileSync(src.file,dest.file,fs.constants.COPYFILE_EXCL)
      else {
        // A same-volume link claims the name without replacing a concurrent file.
        fs.linkSync(src.file,dest.file)
        try { fs.unlinkSync(src.file) }
        catch(e) { fs.unlinkSync(dest.file); throw e }
      }
      return Buffer.from(dest.normalized)
    }
    if (type===BEGIN) {
      requireThat(b.length>22 && b.readUInt16BE(16)<=2048)
      const name=b.subarray(22), ver=b.subarray(0,16)
      requireThat(inspect(resolve(name,true)).ver.equals(ver),'CONFLICT')
      upload={path:name,ver,data:Buffer.alloc(b.readUInt16BE(16)),crc:b.readUInt32BE(18),
        used:0,token:token(),until:Date.now()+15000}
      return upload.token
    }
    const entry=resolve(b,type===MKDIR || type===OPEN,type===CD)
    if (type===MKDIR) {
      requireThat(!entry.stat,'EXISTS')
      fs.mkdirSync(entry.file,{mode:0o700})
      return Buffer.from(entry.normalized)
    }
    if (type===CD || type===LIST) requireThat(entry.stat.isDirectory(),'NOT A DIRECTORY')
    if (type===CD) {
      legacyCwd=entry.normalized
      return Buffer.from(entry.normalized)
    }
    let source
    if (type===LIST) {
      source={data:Buffer.from(entries(entry).join('\n') || '(empty)')}
    } else if (type===READ) {
      requireThat(entry.stat.isFile(),'IS A DIRECTORY')
      requireThat(entry.stat.size<=0xffffffff,'TOO LARGE')
      source={fd:fs.openSync(entry.file,'r')}
    } else if (type===OPEN) source={...inspect(entry),edit:true}
    else fail('UNSUPPORTED')
    reader={...source,ver:source.ver || zero,token:token(),offset:0}
    return page()
  }

  function mediaPath(raw) {
    const entry=resolve(raw)
    requireThat(entry.stat.isFile(),'IS A DIRECTORY')
    return entry.file
  }
  // Hold the exact bytes shown in the confirmation prompt, even if the
  // laptop subsequently changes the file or reassigns a display alias.
  function questionFile(raw) {
    const entry=resolve(raw)
    requireThat(entry.stat.isFile(),'IS A DIRECTORY')
    requireThat(entry.stat.size<=2048,'LIMIT 2048 BYTES')
    const data=fs.readFileSync(entry.file)
    requireThat(data.length && data.length<=2048 && text(data),'ASCII TEXT ONLY')
    return {name:entry.normalized,data}
  }
  function saveAnswer(raw,answer) {
    const name=raw.toString('ascii')
    requireThat(safeName(name) && !name.startsWith('#') && /\.txt$/i.test(name),'Use NAME.txt')
    const entry=resolve(Buffer.from('/notes/'+name),true)
    requireThat(!entry.stat,'EXISTS')
    fs.writeFileSync(entry.file,answer,{flag:'wx',mode:0o600})
  }

  function cppSource(name,example) {
    requireThat(validTarget(name),'Invalid target')
    const raw=Buffer.from('/src/'+name+'.cpp')
    const entry=resolve(raw,true)
    if (!entry.stat) {
      requireThat(example,'Source not found')
      fs.writeFileSync(entry.file,example,{flag:'wx',mode:0o600})
    }
    const fresh=entry.stat ? entry : resolve(raw)
    requireThat(path.basename(fs.realpathSync.native(fresh.file))===name+'.cpp','Check target case')
    requireThat(fresh.stat.isFile() && fresh.stat.size<=16384,'C++ LIMIT 16 KIB')
    const source=fs.readFileSync(fresh.file)
    requireThat(source.length<=16384 && text(source),'ASCII TEXT ONLY')
    return source.toString('ascii')
  }
  return {cancel,expire,dispatch,mediaPath,questionFile,saveAnswer,cppSource,agent,
    resetCwd(){ legacyCwd='/' }}
}
