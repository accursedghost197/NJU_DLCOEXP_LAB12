// Convert a square RGBA cutout to the VGA ROMs. Palette slot zero passes
// through to the underlying tile. No runtime files or host connection needed.
import {execFileSync} from 'node:child_process'
import {writeFileSync} from 'node:fs'
import {resolve} from 'node:path'

const src=process.argv[2]
if (!src) throw Error('Usage: node firmware/pack_wallpaper.mjs cutout.png')
const pixels=execFileSync('ffmpeg',['-loglevel','error','-i',resolve(src),
  '-vf','scale=256:256:flags=area','-frames:v','1','-f','rawvideo','-pix_fmt','rgba','pipe:1'])
if (pixels.length!==256*256*4) throw Error('Incomplete frame')
const colors=new Map()
const frame=[]
for (let i=0;i<pixels.length;i+=4) {
  if (pixels[i+3]<128) { frame.push(null); continue }
  const rgb=[0,1,2].map(j=>pixels[i+j]/17)
  const key=rgb.map(Math.round).join(',')
  if (!colors.has(key)) colors.set(key,{rgb:rgb.map(Math.round),weight:0})
  const bin=colors.get(key)
  ++bin.weight
  frame.push(bin)
}
if (!colors.size || !frame.includes(null)) throw Error('Expected a nonempty transparent cutout')
// Weighted median cut over the native RGB444 colors, maximum 63 opaque entries.
function group(bins) {
  const ranges=[0,1,2].map(c=>{
    const levels=bins.map(b=>b.rgb[c])
    return Math.max(...levels)-Math.min(...levels)
  })
  const range=Math.max(...ranges)
  const weight=bins.reduce((s,b)=>s+b.weight,0)
  return {bins,axis:ranges.indexOf(range),weight,score:range*range*weight}
}
const groups=[group([...colors.values()])]
while (groups.length<63) {
  groups.sort((a,b)=>b.score-a.score)
  if (!groups[0].score) break
  const {bins,axis,weight}=groups.shift()
  bins.sort((a,b)=>a.rgb[axis]-b.rgb[axis])
  let sum=0,i=0
  while (sum*2<weight && i<bins.length-1) sum+=bins[i++].weight
  groups.push(group(bins.slice(0,i)),group(bins.slice(i)))
}
const palette=Array(64).fill(0)
groups.forEach(({bins,weight},i)=>{
  for (const b of bins) b.index=i+1
  for (const c of [0,1,2])
    palette[i+1]=palette[i+1]*16+Math.round(bins.reduce((s,b)=>s+b.rgb[c]*b.weight,0)/weight)
})
function write(name,words,width) {
  writeFileSync(new URL('../rtl/vga/'+name+'.mem',import.meta.url),
    words.map(v=>v.toString(16).padStart(width,'0')).join('\n')+'\n')
}
// Omit fully transparent 32x32 tiles. Each 16-tile bank uses three
// 16Kx2 block RAMs. Tile zero is shared by all empty regions.
const map=[], banks=Array(3*16384).fill(0)
let next=1
for (let ty=0;ty<8;ty++) for (let tx=0;tx<8;tx++) {
  const tile=[]
  for (let y=0;y<32;y++) for (let x=0;x<32;x++)
    tile.push(frame[(32*ty+y)*256+32*tx+x]?.index??0)
  if (!tile.some(Boolean)) { map.push(0); continue }
  if (next>=48) throw Error('Sprite exceeds 47 opaque tiles')
  map.push(next)
  for (let i=0;i<1024;i++) banks[next*1024+i]=tile[i]
  next++
}
write('mascot_map',map,2)
for (let i=0;i<3;i++) write('mascot'+(i||''),banks.slice(i*16384,(i+1)*16384),2)
write('mascot_palette',palette,3)
console.log(groups.length,'opaque colors,',frame.filter(Boolean).length,'opaque pixels')
