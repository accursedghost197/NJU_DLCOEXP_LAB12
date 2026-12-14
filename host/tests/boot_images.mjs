// Export the SDK examples as byte-addressed stimulus for the RMII peer.
// None of these bytes are initialized into the FPGA application BRAMs.
import fs from 'node:fs'
import { crc32 } from 'node:zlib'
import { compile } from '../build.mjs'

const files={cppSource:(_,source)=>source.toString('ascii')}
const images=[]
for (const name of ['demo','ok','loop']) {
  const app=await compile(files,name).result
  const bytes=Buffer.concat([app.header,...app.segments])
  if (bytes.length>1024) throw Error('Example too large for simulation slot')
  images.push(bytes)
}
// Replace only the first instruction of OK for the two fault-injection tests.
for (const op of [0x00000067,0x00002023]) {
  const bytes=Buffer.from(images[1])
  bytes.writeUInt32LE(op,44)
  bytes.writeUInt32BE(op,8)
  bytes.writeUInt32BE(crc32(bytes.subarray(44,44+bytes.readUInt32BE(16))),32)
  bytes.writeUInt32BE(crc32(bytes.subarray(0,40)),40)
  images.push(bytes)
}
const hex=images.map((data,i)=>'@'+(i*1024).toString(16)+'\n'+
  [...data].map(x=>x.toString(16).padStart(2,'0')).join(' ')).join('\n')
fs.writeFileSync(new URL('../../sim/boot_images.mem',import.meta.url),hex+'\n')
