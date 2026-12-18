// Only --live uses the logged-in model. Never use the user's shared directory.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { setTimeout as delay } from 'node:timers/promises'
import { filesystem,CD } from '../files.mjs'
import { ASK,POLL,questions } from '../codex.mjs'

const root=fs.mkdtempSync(fileURLToPath(new URL('../../../lab12-agent-test-',import.meta.url)))
const dir=path.join(root,'notes')
fs.mkdirSync(dir)
const seed=path.join(dir,'seed.txt'), out=path.join(dir,'out.txt')
fs.writeFileSync(seed,'BLUE47')
const files=filesystem(root)
async function live() {
  const qa=questions(files)
  async function ask(question) {
    const id=qa.dispatch(ASK,Buffer.from('/notes\0'+question))
    let answer=''
    for (;;) {
      await delay(120)
      const b=qa.dispatch(POLL,Buffer.concat([id,Buffer.of(answer.length>>8,answer.length&255,1)]))
      if (!b[0]) continue
      answer+=b.subarray(1)
      if (b[0]===1) { console.log(answer); return answer }
    }
  }
  try {
    await ask('Read seed.txt and copy its code to out.txt. Remember the nickname Orion for my next question.')
    assert.equal(fs.readFileSync(out,'ascii').trim(),'BLUE47')
    await ask('Append the nickname I gave you to that output file, keeping the code.')
    assert.match(fs.readFileSync(out,'ascii'),/BLUE47\s*Orion/i)
    console.log('PASS real agent read, create, implicit follow-up and edit')
  } finally { qa.close() }
}

try {
  if (process.argv.includes('--live')) await live()
  else {
    files.dispatch(CD,Buffer.from('/notes'))
    const {invoke,cwd}=files.agent()
    assert.equal(cwd,'/notes')
    assert.deepEqual(invoke('list_dir',{path:'.'}).entries,['seed.txt'])
    for (const name of ['../out.txt','/out.txt','a/../out','a\\out','a:v','.git/config','NUL','a\0b','']) {
      assert.throws(()=>invoke('write_text',{path:name,text:'x'}),/DENIED/)
    }
    assert.throws(()=>files.agent('/../notes'),/DENIED/)
    const write=text=>invoke('write_text',{path:'seed.txt',text})
    assert.throws(()=>write('yellow'),/READ FILE/)
    assert.equal(invoke('read_text',{path:'seed.txt'}).text,'BLUE47')
    fs.writeFileSync(seed,'local')
    assert.throws(()=>write('yellow'),/CONFLICT/)
    assert.equal(fs.readFileSync(seed,'ascii'),'local')
    invoke('read_text',{path:'seed.txt'})
    write('yellow')
    assert.equal(fs.readFileSync(seed,'ascii'),'yellow')
    assert.throws(()=>write('x'.repeat(16385)),/ASCII ONLY/)
    assert.throws(()=>write('é'),/ASCII ONLY/)
    invoke('make_dir',{path:'child'})
    invoke('write_text',{path:'child/new.txt',text:'hello'})
    assert.equal(fs.readFileSync(path.join(dir,'child/new.txt'),'ascii'),'hello')
    fs.linkSync(seed,out)
    assert.throws(()=>invoke('read_text',{path:'out.txt'}),/DENIED/)
    files.resetCwd()
    assert.equal(files.agent().cwd,'/')
    console.log('PASS cwd, directory boundaries, conflict checks, hard links, mkdir and ASCII edits')
  }
} finally {
  for (const name of [seed,out,path.join(dir,'child/new.txt')]) if (fs.existsSync(name)) fs.unlinkSync(name)
  if (fs.existsSync(path.join(dir,'child'))) fs.rmdirSync(path.join(dir,'child'))
  fs.rmdirSync(dir)
  fs.rmdirSync(root)
}
