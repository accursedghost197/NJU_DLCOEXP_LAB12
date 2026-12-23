import assert from 'node:assert/strict'
import {createSocket} from 'node:dgram'
import {once} from 'node:events'
import {checkAddress,probe,demoFiles} from '../preflight.mjs'
import {host} from '../lab12d.mjs'
import {fileURLToPath} from 'node:url'

const wired=[{address:host,netmask:'255.255.255.252',internal:false}]
assert.equal(checkAddress({Ethernet:wired}).name,'Ethernet')
assert.ok(checkAddress({}).error)
assert.ok(checkAddress({Ethernet:wired,Other:wired}).error)
assert.ok(checkAddress({Ethernet:[{...wired[0],netmask:'255.255.255.0'}]}).error)
assert.deepEqual(demoFiles(fileURLToPath(new URL('./',import.meta.url))),
  {missing:['test.png','demo.gif','clip.mp4'],used:[]})
const addr='127.0.0.1', sock=createSocket('udp4')
sock.bind(0,addr)
await once(sock,'listening')
const {port}=sock.address()
try {
  assert.equal(await probe(addr,port),'EADDRINUSE')
} finally {
  await new Promise(resolve=>sock.close(resolve))
}
assert.equal(await probe(addr,port),null)
assert.equal(await probe(addr,port),null)
console.log('PASS preflight address, mask, missing media, occupied and released UDP ports')
