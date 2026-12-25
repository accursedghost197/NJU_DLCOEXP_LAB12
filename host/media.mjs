import { spawn } from 'node:child_process'
import { randomInt } from 'node:crypto'
import { extname } from 'node:path'
import { createInterface } from 'node:readline'

export const START=32, READY=33, HOLD=34, PIXELS=40
export const WAIT=0, SENT=1, END=2
const SIZE=160*120, PART=1200
// START quality bits. A DDR packet is either one 640-pixel scanline
// or two 320-pixel scanlines. Stored RGB444 is little endian, 0x0RGB.
export const MEDIUM=64, NATIVE=128, CLIP=192
// 256 visible samples plus 64 spare pixels per row keep the existing
// two-row UDP payload. Bit 12 carries coverage independently of RGB.
function packSprite(buf) {
  const out=Buffer.alloc(320*240*2)
  for (let y=0;y<240;++y) for (let x=0;x<256;++x) {
    const i=(256*y+x)*4, r=buf[i], g=buf[i+1], b=buf[i+2]
    if (buf[i+3]<128 || (r-b<28 && g>=215 && b>=185)) continue
    // Index the line by VGA X[7:0]. The box begins at screen X=384
    // and wraps to column zero at X=512, avoiding an FPGA subtractor.
    const column=(384+x)&255
    out.writeUInt16LE(0x1000 | ((r&240)<<4) | (g&240) | (b>>4), (320*y+column)*2)
  }
  return out
}
const HD_PART=1280
export function pack444(rgba) {
  const pixels=Buffer.allocUnsafe(rgba.length/2)
  for (let i=0,j=0;i<rgba.length;i+=4,j+=2) {
    const a=rgba[i+3]
    pixels[j]=((rgba[i+1]*a/255)&240) | ((rgba[i+2]*a/255)>>4)
    pixels[j+1]=(rgba[i]*a/255)>>4
  }
  return pixels
}
const formats=new Map([['.png','png_pipe'],['.jpg','jpeg_pipe'],['.jpeg','jpeg_pipe'],
  ['.bmp','bmp_pipe'],['.gif','gif'],['.mp4','mov'],['.mov','mov'],['.m4v','mov']])
function fail(reason) { throw Object.assign(new Error(reason),{reason}) }

// RGB332 with transparent pixels composited onto the black letterbox.
export function pack(rgba) {
  const pixels=Buffer.allocUnsafe(SIZE)
  for (let i=0,j=0;i<SIZE;++i,j+=4) {
    const a=rgba[j+3]
    pixels[i]=((rgba[j]*a/255)&224) | (((rgba[j+1]*a/255)&224)>>3) | ((rgba[j+2]*a/255)>>6)
  }
  return pixels
}

// Read a bounded FIFO, allowing stdout backpressure to stop the decoder when
// paused. GIFs use decoded presentation times, including disposal/compositing.
// For videos the fps filter samples source timestamps on the requested grid.
export function decodeMedia(file, fps, quality=0) {
  const clip=quality===CLIP
  const w=clip ? 256 : quality===NATIVE ? 640 : quality===MEDIUM ? 320 : 160
  const h=clip ? 240 : w*3/4
  const format=formats.get(extname(file).toLowerCase())
  if (!format || (fps && !['gif','mov'].includes(format))) fail('UNSUPPORTED MEDIA')
  const gif=!clip && format==='gif' && fps!==0
  const filters=[]
  if (fps && !gif) filters.push('fps='+fps)
  // The supplied sticker has white headroom. Keep its bottom edge and
  // original aspect ratio, trimming only the top of the scaled canvas.
  if (clip) filters.push('scale=256:272:force_original_aspect_ratio=decrease:reset_sar=1:flags=area',
    'format=rgba','pad=256:272:(ow-iw)/2:oh-ih:black@0','crop=256:240:0:32')
  else filters.push('scale='+w+':'+h+':force_original_aspect_ratio=decrease:reset_sar=1:flags=area',
    'format=rgba','pad='+w+':'+h+':(ow-iw)/2:(oh-ih)/2:black')
  if (gif) filters.push('showinfo=checksum=0')
  const args=['-nostdin','-nostats','-hide_banner','-loglevel',gif?'info':'error',
    '-protocol_whitelist','file','-threads','2','-filter_threads','1','-f',format]
  if (format==='gif') args.push('-ignore_loop','1','-min_delay','1')
  args.push('-i',file,'-map','0:v:0','-an','-sn','-dn','-vf',filters.join(','),
    '-fps_mode','passthrough','-threads','1','-pix_fmt','rgba')
  if (clip) args.push('-frames:v','497')
  if (!fps) args.push('-frames:v','1')
  args.push('-f','rawvideo','pipe:1')
  const child=spawn('ffmpeg',args,{windowsHide:true,stdio:['ignore','pipe','pipe']})
  const stamps=new Map(), queue=[]
  let closed=false, eof=false, error, unblock, signal, count=0
  const lines=createInterface({input:child.stderr})
  lines.on('line',line=>{
    if (!gif || !line.includes('showinfo')) return
    const match=line.match(/\bn:\s*(\d+).*?\bpts_time:\s*([0-9.e+-]+).*?\bduration_time:\s*([0-9.e+-]+)/)
    if (match) {
      stamps.set(+match[1],{pts:1000*Number(match[2]),duration:1000*Number(match[3]) || 100})
      signal?.()
    }
  })
  lines.on('close',()=>signal?.())
  child.on('error',()=>{error='FFMPEG UNAVAILABLE'; signal?.()})
  child.on('close',code=>{
    if (!closed && code!==0) error ||= 'DECODE FAILED'
    signal?.()
  })
  async function pump() {
    const buf=Buffer.allocUnsafe(w*h*4)
    let used=0
    for await (const chunk of child.stdout) {
      for (let start=0;start<chunk.length;) {
        const n=chunk.copy(buf,used,start,start+buf.length-used)
        used+=n
        start+=n
        if (used!==buf.length) continue
        if (queue.length>=6) await new Promise(resolve=>{unblock=resolve})
        if (closed) return
        const period=fps ? 1000/fps : 0
        let stamp={pts:count*period,duration:period}
        if (gif) {
          while (!stamps.has(count) && !closed && !error && !lines.closed)
            await new Promise(resolve=>{signal=resolve})
          if (closed) return
          stamp=stamps.get(count)
          if (!stamp) fail('GIF TIMING ERROR')
          stamps.delete(count)
        }
        queue.push({...stamp,pixels:clip ? packSprite(buf) : quality ? pack444(buf) : pack(buf)})
        ++count
        used=0
      }
    }
    if (!closed && (!count || used)) error ||= 'DECODE FAILED'
    eof=true
  }
  pump().catch(e=>{error=e.reason || 'DECODE FAILED'})
  return {
    queue, get error(){return error}, get eof(){return eof},
    shift(){const frame=queue.shift(); unblock?.(); unblock=undefined; return frame},
    close(){closed=true; unblock?.(); signal?.(); child.kill(); child.stdout.destroy(); lines.close()}
  }
}

export function pixelPacket(session,id,part,pixels) {
  const bytes=pixels.length===SIZE ? PART : HD_PART
  const count=pixels.length/bytes
  if (![16,120,480].includes(count) || part<0 || part>=count) fail('BAD FRAGMENT')
  const b=Buffer.alloc(24+bytes)
  b.write('L12N')
  b[4]=1; b[5]=PIXELS
  b.writeUInt16BE(2,6)
  b.writeUInt32BE(session,8)
  b.writeUInt32BE(id,12)
  b.writeUInt16BE(part,16)
  b.writeUInt16BE(count,18)
  b.writeUInt16BE(bytes,20)
  pixels.copy(b,24,part*bytes,(part+1)*bytes)
  return b
}

function response(status,delay=0,skipped=0,scheduled=false) {
  const reply=Buffer.alloc(8)
  reply[0]=status
  if (scheduled) reply[1]=1
  reply.writeUInt16BE(Math.max(0,Math.min(200,Math.floor(delay))),2)
  reply.writeUInt32BE(skipped,4)
  return reply
}

// A READY grants exactly one back buffer. Timers own no frame after cancel.
// A missing-parts bitmap can re-request a still without decoding it again.
export function player(files,send,{decode=decodeMedia,clock=()=>performance.now()}={}) {
  let current
  function cancel() {
    if (!current) return
    clearImmediate(current.timer)
    current.decoder.close()
    current=undefined
  }
  function burst(s,id,mask,pixels) {
    clearImmediate(s.timer)
    const wanted=i=>typeof mask==='number' ? (mask&(1<<i)) :
      (mask.readUInt32BE((i>>>5)*4)&(1<<(i&31)))
    let i=0, due=0
    function next() {
      if (s!==current) return
      // A 1 ms Windows timer can take 15.6 ms. Use the monotonic clock
      // only during the short burst, yielding to I/O between datagrams.
      if (performance.now()>=due) {
        while (i<s.parts && !wanted(i)) ++i
        if (i===s.parts) return
        send(pixelPacket(s.session,id,i++,pixels))
        due=performance.now()+(s.parts===16 ? 0.30 : 0.225)
      }
      if (i<s.parts) s.timer=setImmediate(next)
    }
    s.timer=setImmediate(next)
  }
  function dispatch(type,b,session) {
    if (type===START) {
      cancel()
      const quality=b[0]&192, fps=b[0]&63
      if (!b.length || (quality===CLIP && fps!==10) || ![0,10,20,30].includes(fps)) fail('BAD FPS')
      const file=files.mediaPath(b.subarray(1))
      const decoder=decode(file,fps,quality)
      const token=randomInt(1,0x80000000)
      current={session,token,decoder,clip:quality===CLIP,parts:quality===NATIVE ? 480 : quality ? 120 : 16,still:!fps,last:clock(),until:0,skipped:0}
      const out=Buffer.alloc(4)
      out.writeUInt32BE(token)
      return out
    }
    const s=current, now=clock()
    if (!s || session!==s.session || b.length<4 || b.readUInt32BE()!==s.token) fail('STALE STREAM')
    s.last=now
    if (s.decoder.error) {
      const why=s.decoder.error
      cancel()
      fail(why)
    }
    if (type===HOLD && b.length===5) {
      s.stalled=undefined
      if (b[4] && s.paused===undefined) s.paused=now
      if (!b[4] && s.paused!==undefined) {
        if (s.origin!==undefined) s.origin+=now-s.paused
        s.paused=undefined
      }
      return response(WAIT)
    }
    const retry=s.parts!==16 && b.length===8+4*Math.ceil(s.parts/32)
    if (type!==READY || (b.length!==10 && !retry)) fail('BAD READY')
    const id=b.readUInt32BE(4), mask=retry ? b.subarray(8) : b.readUInt16BE(8)
    if (!mask) fail('EMPTY MASK')
    if (s.paused!==undefined) return response(WAIT,20)
    if (retry) {
      if (s.id!==id || !s.image) fail('STALE FRAME')
      burst(s,id,mask,s.image)
      return response(SENT)
    }
    if (s.still && s.image && id===s.token) {
      burst(s,id,s.parts===16 ? mask : Buffer.alloc(4*Math.ceil(s.parts/32),255),s.image)
      return response(SENT)
    }
    if (id!==(s.id===undefined ? s.token:(s.id+1)>>>0) || mask!==65535) fail('STALE FRAME')
    const d=s.decoder
    // Preload in order. Display time is controlled by the board, so
    // neither slow transfers nor retransmissions may skip a frame.
    if (s.clip) {
      if (!d.queue.length) {
        if (!d.eof) return waitForDecoder()
        cancel()
        return response(END)
      }
      if (id-s.token>=496) { cancel(); fail('ANIMATION TOO LONG') }
      s.stalled=undefined
      s.id=id
      s.image=d.shift().pixels
      burst(s,id,Buffer.alloc(16,255),s.image)
      return response(SENT)
    }
    if (s.origin===undefined && d.queue.length) s.origin=now-d.queue[0].pts
    const elapsed=s.origin===undefined ? 0:now-s.origin
    function waitForDecoder() {
      s.stalled ??= now
      if (now-s.stalled>=10000) {
        cancel()
        fail('DECODE TIMEOUT')
      }
      return response(WAIT,3)
    }
    function scheduled(delay) {
      s.stalled=undefined
      return response(WAIT,delay,0,true)
    }
    if (!d.queue.length) {
      if (elapsed<s.until) return scheduled(s.until-elapsed)
      if (!d.eof) return waitForDecoder()
      cancel()
      return response(END)
    }
    if (d.queue[0].pts>elapsed+0.5) return scheduled(d.queue[0].pts-elapsed)
    while (d.queue.length>1 && d.queue[1].pts<=elapsed) { d.shift(); ++s.skipped }
    // A long stall can outlast the FIFO. Keep its last frame until the
    // decoder tells us whether a more recent frame (or EOF) follows.
    const first=d.queue[0]
    if (!s.still && !d.eof && d.queue.length===1 && first.pts+first.duration<=elapsed)
      return waitForDecoder()
    s.stalled=undefined
    const skipped=s.skipped
    s.skipped=0
    const frame=d.shift()
    s.id=id
    s.until=frame.pts+frame.duration
    if (s.still || s.parts!==16) s.image=frame.pixels
    burst(s,id,s.parts===16 ? mask : Buffer.alloc(4*Math.ceil(s.parts/32),255),frame.pixels)
    return response(SENT,0,skipped)
  }
  return {dispatch,cancel,expire(){if (current && clock()-current.last>10000) cancel()}}
}
