function monitor(){
 const diagnostics=new URLSearchParams(location.search).get('diagnostics')==='1';
 const panel=$('metrics'),button=$('toggleStats');
 let calls=0,dropBase=null,track=null;
 let bytes=0,rx=0,drawn=0,drops=0,ms=0,decoded=0,t0=performance.now();
 let ping=null,rtt=null,inflight=false;
 const fmt=(x,d=1)=>x==null?'—':x.toFixed(d);
 const set=(key,v)=>$(key).textContent=v;
 function update(s){
  const active=avcMode?s.avc:s.jpeg.fps?s.jpeg:s.sw;
  set('mIn',(s.hdmi.fps||s.uvc.fps)+' FPS');
  set('mOut',s.published.fps+' FPS');
  set('mCodec',avcMode?'@VIDEO_BACKEND@ · H.264':s.jpeg.fps?'@VIDEO_BACKEND@ · JPEG':s.sw.fps?'libjpeg':s.uvc.fps?'UVC · MJPEG':'—');
  set('mEnc',active.fps?active.fps+' FPS':'—');
  set('mConvert',active.convertMs?fmt(active.convertMs,2)+' ms':'—');
  set('mCost',active.fps?fmt(active.ms,2)+' ms':'—');
  set('mTx',fmt(s.tx.mbps)+' Mbps');
  set('mView',s.viewers+' 路');
  set('mH264',s.avc.fps?s.avc.fps+' FPS · '+fmt(s.avc.mbps)+' Mbps':'未启动');
 }
 async function sample(){
  if(panel.hidden||inflight||document.hidden)return;
  if(active()&&(ping===null||performance.now()-ping>3000)){ping=performance.now();put('T')}
  inflight=true;
  try{
   const res=await fetch('/api/stats',{cache:'no-store'});
   if(!res.ok)throw Error();
   update(await res.json());set('mState','最近 1 秒');
  }catch{set('mState','统计暂不可用')}
  finally{inflight=false}
 }
 function tick(){
  const now=performance.now(),sec=(now-t0)/1000;
  if(!panel.hidden){
   set('mRx',fmt(rx/sec)+' FPS');
   set('mDraw',fmt(drawn/sec)+' FPS');
   if(avcMode){
    set('mCalls',fmt(calls/sec)+' /s');
    const q=surface.getVideoPlaybackQuality?.();
    set('mVideoDrop',q&&track===surface&&dropBase!=null?Math.max(0,q.droppedVideoFrames-dropBase)+' 帧':'—');
    track=surface;dropBase=q?.droppedVideoFrames;
   }
   set('mRate',fmt(bytes*8/1e6/sec)+' Mbps');
   set('mRtt',rtt==null?'—':fmt(rtt)+' ms');
   set('mDecode',decoded?fmt(ms/decoded,2)+' ms':'—');
   set('mDrop',avcMode?'—':drops+' 帧');
   if(diagnostics)console.info('KVM_PERF',JSON.stringify({
    mode:avcMode?'h264':'mjpeg',receive:Math.round(rx/sec),composed:Math.round(drawn/sec),
    callbacks:Math.round(calls/sec),playback:$('fps').textContent,dropped:$('mVideoDrop').textContent,
    delayMs:avcMode&&surface.buffered?.length?Math.round(1000*(surface.buffered.end(surface.buffered.length-1)-surface.currentTime)):null
   }));
   sample();
  }
  t0=now;calls=bytes=rx=drawn=ms=decoded=drops=0;
 }
 setInterval(tick,1000);
 button.onclick=()=>{
  if(arm)release();
  panel.hidden=!panel.hidden;
  button.setAttribute('aria-expanded',String(!panel.hidden));
  if(!panel.hidden){dropBase=null;sample();}
 };
 $('closeStats').onclick=()=>button.click();
 return {
  mode(avc){
   $('drawLabel').textContent=avc?'送交合成':'绘制';
   $('jpegTime').hidden=$('jpegSkip').hidden=avc;
   $('avcCalls').hidden=$('avcDrop').hidden=!avc;
   $('fps').title=avc?'浏览器播放帧率（扣除报告的丢帧）':'Canvas 绘制帧率';
   if(diagnostics&&panel.hidden)button.click();
  },
  receive(n){bytes+=n;rx++},paint(n){calls++;drawn+=n},drop(){drops++},
  decode(elapsed){ms+=elapsed;decoded++},
  pong(){if(ping!==null){rtt=performance.now()-ping;ping=null}}
 };
}
