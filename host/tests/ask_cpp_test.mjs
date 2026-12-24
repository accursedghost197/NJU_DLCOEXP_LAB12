import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { filesystem } from '../files.mjs'
import { ASK,APPLY,POLL,questions } from '../codex.mjs'

const root=fs.mkdtempSync(fileURLToPath(new URL('../../../lab12-ask-cpp-',import.meta.url)))
const dir=path.join(root,'src')
fs.mkdirSync(dir)
const file=path.join(dir,'a.cpp')
const old='#include "io.h"\nint main(){int a;std::cin>>a;std::cout<<a;}'
const good='#include "io.h"\nint main(){unsigned sw=read_switches();print_int(((sw>>2)&15)+((sw>>6)&15));return 0;}'
fs.writeFileSync(file,old)
const files=filesystem(root)
let agent,finish
const qa=questions(files,(_,done,tools)=>{
  agent=tools.agent
  finish=()=>done(null,'Check the changes.')
  return ()=>{}
})
const start=()=>qa.dispatch(ASK,Buffer.from('/src\0Fix a.cpp'))
const read=()=>agent.invoke('read_text',{path:'a.cpp'}).text
const write=text=>agent.invoke('write_text',{path:'a.cpp',text})
const review=id=>qa.dispatch(POLL,Buffer.concat([id,Buffer.of(0,0,3)]))
try {
  const id=start()
  assert.equal(read(),old)
  assert.throws(()=>write('#include <iostream>\nint main(){}'),/Only io.h/)
  await assert.rejects(write(old),/No std or keyboard/)
  await assert.rejects(write('int main(){ missing(); }'),/Build failed/)
  assert.match((await write(good)).compiled,/RV32I OK/)
  assert.equal(read(),good)
  finish()
  const b=review(id)
  assert.equal(b[0],4)
  assert.match(b.toString(),/Edit \/src\/a.cpp .*RV32I OK/)
  assert.equal(fs.readFileSync(file,'utf8'),old)
  qa.dispatch(APPLY,id)
  assert.equal(fs.readFileSync(file,'utf8'),good)
  const bad=start()
  read()
  assert.throws(()=>write('#include <iostream>'),/Only io.h/)
  finish()
  assert.throws(()=>review(bad),/C\+\+ check failed/)
  start()
  read()
  const work=write(good)
  qa.cancel()
  await assert.rejects(work,/Cancelled|EXPIRED/)
  assert.equal(fs.readFileSync(file,'utf8'),good)
  console.log('PASS ASK staged C++ compile, retry, review, approval, failure and cancellation')
} finally {
  qa.close()
  fs.unlinkSync(file)
  fs.rmdirSync(dir)
  fs.rmdirSync(root)
}
