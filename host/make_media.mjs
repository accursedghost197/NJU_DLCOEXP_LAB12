// Generate local VGA test signals. Leave users' existing media untouched.
import { execFileSync } from 'node:child_process'
import { lstatSync } from 'node:fs'
import { join } from 'node:path'
import { CD, filesystem, share } from './files.mjs'

filesystem().dispatch(CD,Buffer.from('/media'))
function generate(name,source,...args) {
  const file=join(share,'media',name)
  if (lstatSync(file,{throwIfNoEntry:false})) {
    console.log('Keeping',file)
    return
  }
  execFileSync('ffmpeg',['-nostdin','-n','-loglevel','error','-f','lavfi','-i',source,
    ...args,file],{windowsHide:true,stdio:'inherit'})
  console.log('Created',file)
}

generate('test.png','testsrc=size=320x180','-frames:v','1')
generate('demo.gif','testsrc=size=160x120:rate=10:duration=4','-loop','-1')
generate('clip.mp4','testsrc2=size=160x120:rate=20:duration=60','-c:v','mpeg4','-q:v','3')
