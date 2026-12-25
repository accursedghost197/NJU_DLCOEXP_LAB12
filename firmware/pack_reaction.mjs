// Encode the supplied 93-frame sticker into 4x4 RGB444 tiles and frame maps.
// node firmware/pack_reaction.mjs input.gif   (Node + FFmpeg)
import {execFileSync} from 'node:child_process'
import {writeFileSync} from 'node:fs'
import {resolve} from 'node:path'

const src=process.argv[2]
if (!src) throw Error('Expected a path to the original GIF')
const data=execFileSync('ffmpeg',['-v','error','-i',resolve(src),'-vf',
  'scale=80:84:flags=area','-vsync','0','-pix_fmt','rgb24','-f','rawvideo','pipe:1'],
  {maxBuffer:4*1024*1024})
if (data.length!==93*80*84*3) throw Error('Expected 93 frames')
const map=[], pixels=[]
// Provide a dedicated dictionary for the face and hand. The VGA scan
// position selects it directly, so the frame map still uses 9-bit indices.
for (let bank=0;bank<2;bank++) {
  const tiles=[], positions=[]
  for (let f=0;f<93;f++) {
    // The top 12 rows and corners are empty throughout this clip.
    for (let y=12;y<84;y+=4) {
      const inset=y<52 ? 8 : 0
      for (let x=inset;x<80-inset;x+=4) {
        if (Number(x<48 && y<52)!==bank) continue
        const tile=new Float32Array(64)
        let visible=false
        for (let j=0;j<16;j++) {
          const p=3*((84*f+y+(j>>2))*80+x+(j&3))
          const r=data[p],g=data[p+1],b=data[p+2]
          if (r-b<28 && g>=215) continue
          tile.set([r,g,b,170],j*4)
          visible=true
        }
        const offset=inset ? (y-12)*4+x/4-2 : 160+(y-52)*5+x/4
        const addr=320*f+offset
        map[addr]=0
        if (visible) positions.push(addr)
        if (visible) tiles.push(tile)
      }
    }
  }
  // Deterministic vector quantization. Weight high-contrast facial features
  // so repeated stretches of smooth shading don't crowd out eyes and fingers.
  const weights=tiles.map(t=>{
    let lo=255,hi=0
    for (let k=1;k<64;k+=4) if(t[k+2]) {lo=Math.min(lo,t[k]);hi=Math.max(hi,t[k])}
    return 1+(hi-lo)/80
  })
  const size=511
  const centers=[tiles[0]]
  const costs=new Float64Array(tiles.length).fill(Infinity)
  const ids=new Uint16Array(tiles.length)
  function assign(i,j) {
    let cost=0
    const a=tiles[i],b=centers[j],limit=costs[i]
    for (let k=0;k<64;k+=4) {
      const r=a[k]-b[k],g=a[k+1]-b[k+1],v=a[k+2]-b[k+2],w=a[k+3]-b[k+3]
      cost+=r*r+g*g+v*v+w*w
      if (cost>=limit) return
    }
    costs[i]=cost
    ids[i]=j
  }
  for (let j=0;j<size;j++) {
    let best=0
    for (let i=0;i<tiles.length;i++) {
      assign(i,j)
      if (costs[i]*weights[i]>costs[best]*weights[best]) best=i
    }
    if (j+1<size) centers.push(tiles[best])
  }
  for (let pass=0;pass<10;pass++) {
    const sums=centers.map(()=>new Float64Array(64)),counts=new Float64Array(size)
    for (let i=0;i<tiles.length;i++) {
      const j=ids[i],s=sums[j],t=tiles[i],w=weights[i]
      counts[j]+=w
      for (let k=0;k<64;k++) s[k]+=t[k]*w
    }
    for (let j=0;j<size;j++) if (counts[j]) centers[j]=sums[j].map(x=>x/counts[j])
    costs.fill(Infinity)
    for (let i=0;i<tiles.length;i++) {
      assign(i,ids[i])
      for (let j=0;j<size;j++) assign(i,j)
    }
  }
  // Zero means transparent. Undo premultiplication near silhouette edges.
  pixels.push(...Array(16).fill(0))
  for (const t of centers) for (let k=0;k<64;k+=4) {
    const a=t[k+3]
    const q=c=>Math.min(15,Math.round(t[k+c]*10/a))
    pixels.push(a<85 ? 0 : Math.max(1,(q(0)<<8)|(q(1)<<4)|q(2)))
  }
  positions.forEach((pos,i)=>{map[pos]=ids[i]+1})
}
function write(name,words,perLine=1) {
  const lines=[]
  for (let i=0;i<words.length;i+=perLine) {
    const line=words.slice(i,i+perLine).reverse().map(v=>v.toString(16).padStart(3,'0')).join('')
    lines.push(line)
  }
  writeFileSync(new URL('../rtl/vga/'+name+'.mem',import.meta.url),
    lines.join('\n')+'\n')
}
if (map.length!==320*93 || pixels.length!==16384 || map.includes(undefined)) throw Error('Unexpected ROM shape')
write('reaction_map',map)
write('reaction_tiles',pixels,16)
console.log(map.length,'tile indices,',pixels.length,'RGB444 entries')
