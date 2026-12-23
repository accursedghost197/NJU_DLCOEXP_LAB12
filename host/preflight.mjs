// Offline rehearsal checks. No adapter changes, board traffic or demo file writes.
import {networkInterfaces} from 'node:os'
import {spawnSync} from 'node:child_process'
import {createSocket} from 'node:dgram'
import {lstatSync} from 'node:fs'
import {join} from 'node:path'
import {fileURLToPath,pathToFileURL} from 'node:url'
import {share} from './files.mjs'
import {host,CONTROL,MEDIA} from './lab12d.mjs'

const root=fileURLToPath(new URL('../',import.meta.url))

export function checkAddress(interfaces) {
  const matches=Object.entries(interfaces).flatMap(([name,rows])=>
    rows.filter(r=>r.address===host && !r.internal).map(r=>({name,mask:r.netmask})))
  if (matches.length!==1) return {error:'Expected one wired adapter at '+host+'/30'}
  if (matches[0].mask!=='255.255.255.252')
    return {error:matches[0].name+' expected mask 255.255.255.252'}
  return matches[0]
}

// Test the two exclusive local binds exactly as lab12d does. No datagrams sent.
export function probe(address,port) {
  return new Promise(resolve=>{
    const socket=createSocket('udp4')
    socket.once('error',e=>{socket.close(()=>resolve(e.code))})
    socket.bind(port,address,()=>socket.close(()=>resolve(null)))
  })
}

export function demoFiles(dir) {
  const missing=[],used=[]
  const stat=p=>lstatSync(p,{throwIfNoEntry:false})
  const ready=stat(dir)?.isDirectory()
  for (const name of ['test.png','demo.gif','clip.mp4']) {
    const folder=join(dir,'media')
    const s=ready && stat(folder)?.isDirectory() && stat(join(folder,name))
    if (!s?.isFile?.() || !s.size) missing.push(name)
  }
  for (const [folder,name] of [['notes','labtest'],['notes','reply.txt'],['src','greet.cpp']]) {
    if (ready && stat(join(dir,folder))?.isDirectory() && stat(join(dir,folder,name)))
      used.push(folder+'/'+name)
  }
  return {missing,used}
}

async function main() {
  const check=(ok,label)=>{
    console.log(ok?'[OK]':'[CHECK]',label)
    if (!ok) process.exitCode=1
  }
  const nic=checkAddress(networkInterfaces())
  check(!nic.error,nic.error || nic.name+' '+host+'/30')
  if (!nic.error) for (const port of [CONTROL,MEDIA]) {
    const error=await probe(host,port)
    check(!error,'UDP '+port+(error?' '+error+' (lab12d already running?)':' available'))
  } else console.log('[SKIP] UDP bind until wired address is configured')

  const options={cwd:root,windowsHide:true,encoding:'utf8',timeout:15000}
  const scale=spawnSync('ffmpeg',['-hide_banner','-h','filter=scale'],options)
  check(scale.status===0 && scale.stdout.includes('reset_sar'),'FFmpeg scale reset_sar')
  const {missing,used}=demoFiles(share)
  check(!missing.length,missing.length?'Missing or empty '+missing.join(', ')+' - see node host/make_media.mjs':'Demo media present')
  if (used.length) console.log('[NOTE] Pick fresh demo names for '+used.join(', '))
  const sh=['/bin/sh','-c','export PATH="$(pwd)/../../tmp/lab12-toolchain/usr/bin:/usr/bin:/bin"; command -v riscv64-unknown-elf-g++ && command -v riscv64-unknown-elf-objdump']
  const tools=process.platform==='win32'?spawnSync('wsl.exe',['-d','Ubuntu','--exec',...sh],options):spawnSync(sh[0],sh.slice(1),options)
  check(tools.status===0,'RV32 compiler and objdump on SDK path')
  if (process.argv.includes('--agent')) {
    const cli=spawnSync(process.execPath,['host/codex.mjs','--check-agent'],{...options,stdio:'inherit',timeout:80000})
    check(cli.status===0,'Agent startup')
  } else console.log('[SKIP] Agent (add --agent for an empty thread check)')
  console.log('Verify board connectivity separately with net connect and net probe.')
}
if (process.argv[1] && pathToFileURL(process.argv[1]).href===import.meta.url) await main()
