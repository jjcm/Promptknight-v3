// Private origin. R2 has no public binding. The game and browsers use only the game server.
// The release publisher and the VPS use different capabilities.
const reply = (status, body = null) => new Response(body, {status});
function allowed(req,secret) {
  if (!secret || secret.length < 40) return false;
  const enc = new TextEncoder(), a=enc.encode(req.headers.get("Authorization") || ''), b=enc.encode("Bearer "+secret);
  return a.byteLength===b.byteLength && crypto.subtle.timingSafeEqual(a,b);
}
export default {
  async fetch(request, env) {
    const url = new URL(request.url), key=url.pathname.slice(1), method=request.method;
    const reading = method==='GET' || method==='HEAD';
    const build = /^release\/[a-f0-9]{64}\.(?:zip|tar\.gz|pkd)$/.test(key);
    const skin = /^skin\/[a-f0-9]{64}\.pns$/.test(key);
    const photo = /^portrait\/[a-f0-9]{64}\.png$/.test(key);
    if(!build && !skin && !photo) return reply(404);
    if(!((build && allowed(request,env.PUBLISH)) || ((!build || reading) && allowed(request,env.GATEWAY)))) return reply(404);
    const store=env.ASSETS;
    if (reading) {
      let object = await store.head(key);
      if (!object) return reply(404);
      const n=object.size;
      const headers=new Headers({'ETag':object.httpEtag,'Content-Length':String(n),'Accept-Ranges':'bytes','Cache-Control':'private, no-store',
        'Content-Type':photo?'image/png':build?(key.endsWith('.pkd')?'application/octet-stream':key.endsWith('.zip')?'application/zip':'application/gzip'):'application/octet-stream'});
      if (method==='HEAD') return new Response(null,{headers});
      const range=request.headers.get('Range');
      let options, status=200;
      if (range) {
        const m=/^bytes=(\d*)-(\d*)$/.exec(range);
        if (!m || (!m[1] && !m[2])) return reply(416);
        const offset=m[1]?Number(m[1]):Math.max(0,n-Number(m[2]));
        const end=m[1]&&m[2]?Math.min(n-1,Number(m[2])):n-1;
        if(offset>end || offset>=n) return new Response(null,{status:416,headers:{'Content-Range':'bytes */'+n}});
        options={range:{offset,length:end-offset+1}};
        headers.set('Content-Range','bytes '+offset+'-'+end+'/'+n);
        headers.set('Content-Length',String(end-offset+1));
        status=206;
      }
      object=await store.get(key,options);
      if(!object || !object.body) return reply(404);
      return new Response(object.body,{headers,status});
    }
    // Only the authenticated game gateway may retire a generated skin or
    // portrait. Releases and update patches have no delete operation.
    if ((skin || photo) && method==='DELETE' && !url.search) {
      await store.delete(key);
      return reply(204);
    }
    const op=url.searchParams.get('op');
    const size=Number(request.headers.get('content-length'));
    if(!build && method==='PUT' && size>0 && size<=(photo?2:44)*1024**2) {
      await store.put(key, request.body, {sha256:key.split('/')[1].split('.')[0]});
      return reply(201);
    }
    if(!build) return reply(405);
    if(op==='begin' && method==='POST') {
      const upload=await store.createMultipartUpload(key);
      return Response.json({id:upload.uploadId});
    }
    const id=url.searchParams.get('id');
    if(!id) return reply(400);
    const upload=store.resumeMultipartUpload(key,id);
    if(op==='part' && method==='PUT' && size>0 && size<=64*1024**2) {
      const n=Number(url.searchParams.get('number'));
      if(!Number.isInteger(n)||n<=0||n>200) return reply(400);
      return Response.json(await upload.uploadPart(n,request.body));
    }
    if(op==='finish' && method==='POST' && size>0 && size<=65536) {
      const result=await upload.complete(await request.json());
      return Response.json({size:result.size});
    }
    if(op==='abort' && method==='POST') {await upload.abort();return reply(204);}
    return reply(405);
  }
};
