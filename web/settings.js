async function api(path,options={}){
 const res=await fetch('/api/'+path,{cache:'no-store',...options});
 if(!res.ok)throw Error(res.status===403?'会话已失效，请刷新页面':res.status===400?'请检查参数和输入源组合':'设备未能完成请求，请检查连接或设备日志');
 return res.json();
}
function configuration(){
 const dialog=$('settings'),form=$('prefs'),save=$('cfgSave'),reset=$('cfgReset');
 let caps,saved,defaults,loading=false,saving=false;
 const msg=text=>$('cfgMessage').textContent=text;
 const ids=['cfgInputs','cfgVideo','cfgUsb'];
 function busy(yes){
  save.disabled=reset.disabled=yes;
  for(const id of ids)$(id).disabled=yes;
 }
 function refresh(){
  const uvc=$('cfgSource').value==='uvc';
  $('cfgVideo').hidden=!caps.hdmi||uvc;
  $('refreshRow').hidden=!caps.edid||!caps.hdmi_present||uvc;
  $('cfgHz').disabled=$('refreshRow').hidden;
  $('cfgVideo').disabled=$('cfgVideo').hidden;
  const avc=caps.h264&&$('cfgCodec').value==='h264';
  $('codecRow').hidden=!caps.h264;
  $('jpegFields').hidden=$('cfgFps').disabled=$('cfgQuality').disabled=avc;
  $('avcFields').hidden=$('cfgAvcFps').disabled=$('cfgRate').disabled=!avc;
  $('cfgUsb').hidden=!caps.usb;
  $('qualityText').value=$('cfgQuality').value;
  $('inputHelp').textContent=uvc?'UVC 直接使用采集卡的 MJPEG。':
   $('cfgSource').value==='hdmi'?'仅用 HDMI IN，无信号时等待恢复。':
   caps.hdmi&&caps.uvc?'HDMI IN 无信号时回退到 UVC，恢复后自动切回。':'使用当前平台支持的输入源。';
 }
 function fill(c){
  $('cfgSource').value=c.video.source;
  $('cfgHz').value=String(c.hdmi.refresh);
  $('cfgCodec').value=c.video.codec;
  $('cfgQuality').value=c.video.jpeg_quality;
  $('cfgFps').value=c.video.fps;
  $('cfgAvcFps').value=c.video.h264_fps;
  $('cfgRate').value=c.video.h264_bitrate/1e6;
  $('cfgKeyboard').checked=c.usb.keyboard;
  $('cfgMouse').checked=c.usb.mouse;
  refresh();
 }
 function collect(){
  const source=$('cfgSource').value;
  const result={video:{...defaults?.video,source,codec:source==='uvc'?'mjpeg':$('cfgCodec').value}};
  if(!$('cfgVideo').hidden){
   if(result.video.codec==='h264')Object.assign(result.video,{h264_fps:+$('cfgAvcFps').value,h264_bitrate:+$('cfgRate').value*1e6});
   else Object.assign(result.video,{fps:+$('cfgFps').value,jpeg_quality:+$('cfgQuality').value});
   if(!$('cfgHz').disabled)result.hdmi={refresh:+$('cfgHz').value};
  }
  if(caps.usb)result.usb={keyboard:$('cfgKeyboard').checked,mouse:$('cfgMouse').checked};
  return result;
 }
 $('cfgOpen').onclick=async()=>{
  if(loading||saving)return;
  release();if(!$('metrics').hidden)$('toggleStats').click();
  loading=true;busy(true);dialog.showModal();$('cfgOpen').setAttribute('aria-expanded','true');msg('正在读取配置…');
  try{
   const [cap,c,video,usb,info]=await Promise.all(['capabilities','config','video/status','usb/status','info'].map(p=>api(p)));
   caps=cap;saved=c;defaults=null;
   for(const opt of $('cfgSource').options)opt.hidden=opt.value!=='auto'&&!cap[opt.value];
   $('cfgSource').options[0].textContent=cap.hdmi&&cap.uvc?'自动 · HDMI 优先':'自动';
   $('cfgLive').textContent=({hdmi:'HDMI IN',uvc:'UVC',none:'等待视频'})[video.active]+(caps.usb?(usb.configured?'  ·  USB 已连接':'  ·  USB 未连接'):'  ·  仅观看');
   $('accessHint').textContent=info.http.auth?'局域网访问 · 已启用密码':'局域网免登录 · 同网段设备可查看和控制';
   busy(false);fill(c);msg('更改视频参数会短暂中断画面。');
  }catch(e){msg(e.message)}
  finally{loading=false}
 };
 $('cfgQuality').oninput=()=>{$('qualityText').value=$('cfgQuality').value};
 $('cfgSource').onchange=$('cfgCodec').onchange=refresh;
 $('cfgHz').onchange=()=>msg('修改刷新率会触发 HDMI 重新协商，可能短暂黑屏。');
 $('cfgClose').onclick=()=>{if(!saving)dialog.close()};
 dialog.oncancel=e=>{if(saving)e.preventDefault()};
 dialog.onclose=()=>$('cfgOpen').setAttribute('aria-expanded','false');
 reset.onclick=async()=>{
  reset.disabled=save.disabled=true;
  try{defaults=await api('defaults');fill(defaults);msg('已填入默认值，点击保存后生效。')}
  catch(e){msg(e.message)}
  finally{reset.disabled=save.disabled=false}
 };
 form.onsubmit=async e=>{
  e.preventDefault();if(saving||loading||!saved)return;
  const data=collect();
  saving=true;busy(true);msg('正在保存并应用…');
  try{
   const actual=await api('config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});
   const next=actual.video.codec;
   dialog.close();release();
   if(location.search==='?codec='+next)location.reload();else location.replace('/?codec='+next);
  }catch(e){msg(e.message);busy(false);refresh();saving=false}
 };
}

