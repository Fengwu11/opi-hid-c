// One complete Annex B access unit per WebSocket message, no B-frames.
// Generate an ISO BMFF initialization segment, then one fragment per sample.
function avcMux(w,h,fps){
 const join=(...parts)=>{
  const out=new Uint8Array(parts.reduce((n,p)=>n+p.length,0));
  let offset=0;for(const p of parts){out.set(p,offset);offset+=p.length}return out;
 };
 const text=s=>new TextEncoder().encode(s),zeros=n=>new Uint8Array(n);
 const u32=(...values)=>Uint8Array.from(values.flatMap(x=>[x>>>24,x>>>16,x>>>8,x]));
 const u16=x=>Uint8Array.of(x>>>8,x);
 function box(tag,...parts){
  const size=parts.reduce((n,p)=>n+p.length,8);
  return join(u32(size),text(tag),...parts);
 }
 const full=(tag,flags,...parts)=>box(tag,u32(flags),...parts);
 const matrix=u32(65536,0,0,0,65536,0,0,0,0x40000000);
 const scale=fps*1000;
 let seq=0,sps,pps;
 function init(){
  const avcc=box('avcC',[1,...sps.slice(1,4),255,225],u16(sps.length),sps,[1],u16(pps.length),pps);
  const avc1=box('avc1',zeros(6),u16(1),zeros(16),u16(w),u16(h),
    u32(0x480000,0x480000,0),u16(1),zeros(32),u16(24),u16(65535),avcc);
  const stbl=box('stbl',full('stsd',0,u32(1),avc1),full('stts',0,u32(0)),
    full('stsc',0,u32(0)),full('stsz',0,u32(0,0)),full('stco',0,u32(0)));
  const dinf=box('dinf',full('dref',0,u32(1),full('url ',1)));
  const minf=box('minf',full('vmhd',1,zeros(8)),dinf,stbl);
  const mdia=box('mdia',full('mdhd',0,u32(0,0,scale,0,0x55c40000)),
    full('hdlr',0,u32(0),text('vide'),zeros(12),text('KVM\0')),minf);
  const tkhd=full('tkhd',7,u32(0,0,1,0,0),zeros(16),matrix,u32(w*65536,h*65536));
  const mvhd=full('mvhd',0,u32(0,0,scale,0,65536),u16(256),zeros(10),matrix,zeros(24),u32(2));
  const mvex=box('mvex',full('trex',0,u32(1,1,1000,0,0)));
  return join(box('ftyp',text('iso6'),u32(1),text('iso6isomavc1mp41')),
    box('moov',mvhd,box('trak',tkhd,mdia),mvex));
 }
 return data=>{
  const bytes=new Uint8Array(data),parts=[];
  let key=false,begin=-1;
  function add(end){
   if(begin<0||end<=begin)return;
   const nal=bytes.subarray(begin,end),type=nal[0]&31;
   if(type===7){sps=nal.slice();return}
   if(type===8){pps=nal.slice();return}
   if(type===5)key=true;
   if(type===1||type===5||type===6)parts.push(u32(nal.length),nal);
  }
  for(let i=2;i<bytes.length;i++){
   if(bytes[i]!==1||bytes[i-1]||bytes[i-2])continue;
   add(i-(i>=3&&bytes[i-3]===0?3:2));begin=i+1;
  }
  add(bytes.length);
  if(!parts.length||(!seq&&(!sps||!pps||!key)))throw Error('缺少 H.264 关键帧');
  const prefix=seq?null:init(),sample=join(...parts);
  const ts=seq*1000;
  const moof=offset=>box('moof',full('mfhd',0,u32(seq+1)),box('traf',
    full('tfhd',0x020000,u32(1)),full('tfdt',0x01000000,u32(Math.floor(ts/4294967296),ts)),
    full('trun',0x701,u32(1,offset,1000,sample.length,key?0x02000000:0x01010000))));
  const fragment=join(moof(moof(0).length+8),box('mdat',sample));
  seq++;
  return {prefix,fragment,codec:'avc1.'+Array.from(sps.slice(1,4),x=>x.toString(16).padStart(2,'0')).join('')};
 };
}

function avcPlayer(w,h,fps,draw,fail){
 const mux=avcMux(w,h,fps),video=document.createElement('video'),media=new MediaSource();
 const url=URL.createObjectURL(media);
 let closed=false,buffer,codec,callback,starting=false;
 let sampleTime=0,received=0,pace=1;
 const lead=Math.min(0.045,Math.max(0.032,4/fps));
 const queue=[];
 // Let the browser composite the decoder output directly. A delayed JS
 // callback no longer prevents the corresponding frame from being shown.
 video.muted=true;video.playsInline=true;video.disablePictureInPicture=true;
 video.setAttribute('aria-label','HDMI 实时画面');
 screenEl.insertBefore(video,cv);video.src=url;
 function pump(){
  if(closed||media.readyState!=='open'||!codec)return;
  try{
   if(!buffer){
    const type='video/mp4; codecs="'+codec+'"';
    if(!MediaSource.isTypeSupported(type))throw Error('浏览器不支持此 H.264 格式');
    buffer=media.addSourceBuffer(type);
    buffer.onupdateend=pump;
    buffer.onerror=()=>{if(!closed)fail('视频分片解码失败')};
   }
   if(buffer.updating)return;
   const ranges=buffer.buffered;
   if(ranges.length){
    const end=ranges.end(ranges.length-1);
    if(end-video.currentTime>0.55)video.currentTime=Math.max(0,end-0.12);
    if(video.currentTime-ranges.start(0)>8){buffer.remove(0,video.currentTime-4);return}
    // The encoder advertises a ceiling. Follow the arrival rate instead
    // of repeatedly starving MSE when capture falls below that ceiling.
    if(starting && fps>=30){
     const now=performance.now(),elapsed=now-sampleTime;
     if(elapsed>=220){
      const ratio=received*1000/(fps*elapsed);
      pace=0.6*pace+0.4*Math.min(1.05,Math.max(0.5,ratio));
      const correction=Math.max(-0.1,Math.min(0.1,(end-video.currentTime-lead)*3));
      const rate=Math.round(Math.max(0.5,Math.min(1.15,pace+correction))*100)/100;
      if(Math.abs(video.playbackRate-rate)>0.009)video.playbackRate=rate;
      sampleTime=now;received=0;
     }
    }
    if(!starting && end>=lead){starting=true;sampleTime=performance.now();received=0;video.play().catch(()=>{if(!closed)fail('浏览器未能播放视频')})}
   }
   if(queue.length)buffer.appendBuffer(queue.shift());
  }catch(e){fail(e.message)}
 }
 media.onsourceopen=pump;
 video.onerror=()=>{if(!closed)fail('H.264 播放错误')};
 let previous=0;
 function frame(now,meta){
  if(closed)return;
  callback=video.requestVideoFrameCallback(frame);
  const delta=previous && meta.presentedFrames>previous?meta.presentedFrames-previous:1;
  previous=meta.presentedFrames;
  if(video.readyState>=2)draw(video,video.videoWidth,video.videoHeight,delta);
 }
 callback=video.requestVideoFrameCallback(frame);
 return {
  element:video,
  push(data){
   if(closed)return;
   const packet=mux(data);received++;
   if(packet.prefix){codec=packet.codec;queue.push(packet.prefix)}
   if(queue.length>fps*2)throw Error('浏览器播放积压');
   queue.push(packet.fragment);pump();
  },
  stop(){
   closed=true;video.cancelVideoFrameCallback(callback);
   video.pause();video.removeAttribute('src');video.load();video.remove();URL.revokeObjectURL(url);queue.length=0;
  }
 };
}
