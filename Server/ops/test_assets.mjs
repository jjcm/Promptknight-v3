// Exercise both download formats against a local, in-memory R2 stand-in.
import {strict as assert} from 'node:assert';
import {timingSafeEqual,randomBytes} from 'node:crypto';
import {test} from 'node:test';
import origin from './assets.mjs';

if (!crypto.subtle.timingSafeEqual) crypto.subtle.timingSafeEqual = timingSafeEqual;
const secret=()=>randomBytes(32).toString('hex');

for (const [extension,mime] of [['zip','application/zip'],['tar.gz','application/gzip'],['pkd','application/octet-stream']]) {
  test('release reads, range requests and promotion for '+extension, async()=>{
    const object='release/'+secret()+'.'+extension, bytes=new Uint8Array([42,73,77,69,65]);
    const env={PUBLISH:secret(),GATEWAY:secret(),ASSETS:{
      async head(key) {assert.equal(key,object);return {size:bytes.length,httpEtag:'"example"'}},
      async get(key,options={}) {
        assert.equal(key,object);
        const range=options.range;
        return {body:range?bytes.slice(range.offset,range.offset+range.length):bytes}
      },
      async createMultipartUpload(key){assert.equal(key,object);return {uploadId:'local-test'}}
    }};
    const call=(role,method='GET',key=object,range='')=>{
      const headers={Authorization:'Bearer '+(env[role]??'')};
      if(range)headers.Range=range;
      return origin.fetch(new Request('https://assets.invalid/'+key,{method,headers}),env)
    };
    assert.equal((await call('none')).status,404);
    assert.equal((await call('GATEWAY','GET',object+'.tmp')).status,404);
    assert.equal((await call('GATEWAY','POST',object+'?op=begin')).status,404);
    assert.equal((await call('PUBLISH','POST',object+'?op=begin')).status,200);
    const head=await call('GATEWAY','HEAD');
    assert.equal(head.headers.get('Content-Type'),mime);
    assert.equal(head.headers.get('Content-Length'),String(bytes.length));
    assert.equal(head.body,null);
    const all=await call('PUBLISH');
    assert.deepEqual(new Uint8Array(await all.arrayBuffer()),bytes);
    const part=await call('GATEWAY','GET',object,'bytes=-2');
    assert.equal(part.status,206);
    assert.equal(part.headers.get('Content-Range'),'bytes 3-4/5');
    assert.deepEqual(new Uint8Array(await part.arrayBuffer()),bytes.slice(-2));
    assert.equal((await call('GATEWAY','GET',object,'bytes=12-')).status,416);
  });
}

test('only the gateway can retire exact generated media, never builds', async()=>{
  const deleted=[];
  const env={GATEWAY:secret(),PUBLISH:secret(),ASSETS:{async delete(key){deleted.push(key)}}};
  const drop=async (key,role='GATEWAY')=>origin.fetch(new Request('https://assets.invalid/'+key,
    {method:'DELETE',headers:{Authorization:'Bearer '+(env[role]||'')}}),env);
  const skin='skin/'+secret()+'.pns',photo='portrait/'+secret()+'.png';
  for(const key of [skin,photo]){
    for (const role of ['PUBLISH','none'])assert.equal((await drop(key,role)).status,404);
    for (const suffix of ['?op=abort','.tmp','/','?id=123'])assert.notEqual((await drop(key+suffix)).status,204);
  }
  for(const ext of ['zip','pkd','tar.gz']){
    const key='release/'+secret()+'.'+ext;
    for (const role of ['PUBLISH','GATEWAY'])assert.notEqual((await drop(key,role)).status,204);
  }
  assert.deepEqual(deleted,[]);
  for(const key of [skin,photo,skin])assert.equal((await drop(key)).status,204);
  assert.deepEqual(deleted,[skin,photo,skin]);
});
