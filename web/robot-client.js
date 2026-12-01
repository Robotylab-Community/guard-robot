(() => {
  const RG = window.RG = {connected:false, updating:false};
  let key=sessionStorage.getItem('robotKey')||'';
  let queue=Promise.resolve(),held=null,loopTimer=null;
  const $=id=>document.getElementById(id);
  const message=t=>{if($('robotConnection'))$('robotConnection').textContent=t;};
  RG.request=async (path,body,timeout=5000)=>{
    if(!/^https?:$/.test(location.protocol))throw Error('Open this page from the robot IP');
    const ctrl=new AbortController(),timer=setTimeout(()=>ctrl.abort(),timeout);
    try {
      const r=await fetch(path,{method:body===undefined?'GET':'POST',headers:{'X-Robot-Key':key,...(body===undefined?{}:{'Content-Type':'application/json'})},body:body===undefined?undefined:JSON.stringify(body),signal:ctrl.signal,cache:'no-store'});
      const data=await r.json();if(!r.ok)throw Error(data.error||r.statusText);return data;
    }finally{clearTimeout(timer);}
  };
  RG.command=body=>{
    if(!RG.connected || RG.updating)return Promise.reject(Error('Connect first; no control during update'));
    // Serialize commands so a stop is sent after the final outstanding movement.
    const result=queue.catch(()=>{}).then(()=>RG.request('/api/control',body));
    queue=result;return result;
  };
  RG.stop=()=>{
    held=null;clearTimeout(loopTimer);
    return RG.command({kind:'stop'}).catch(e=>message(e.message));
  };
  RG.drive=async direction=>{
    if(!RG.connected||RG.updating)return message('Connect first');
    held=direction;
    const tick=async()=>{
      if(held!==direction)return;
      try {await RG.command({kind:'car',direction,speed:Number($('speedSlider')?.value||25)});}
      catch(e){held=null;message(e.message);return;}
      if(held===direction)loopTimer=setTimeout(tick,150);
    };
    clearTimeout(loopTimer);tick();
  };
  RG.connect=async()=>{
    key=$('robotKey')?.value.trim()||key;
    try {
      const data=await RG.request('/api/status');RG.connected=true;
      sessionStorage.setItem('robotKey',key);message('Connected · '+data.project+' · '+data.version);
      window.dispatchEvent(new CustomEvent('robot-status',{detail:data}));return data;
    }catch(e){RG.connected=false;message(e.message);throw e;}
  };
  document.addEventListener('DOMContentLoaded',()=>{
    if($('robotKey'))$('robotKey').value=key;
    $('robotConnect')?.addEventListener('click',()=>RG.connect().catch(()=>{}));
    $('robotStop')?.addEventListener('click',RG.stop);
    $('robotRelease')?.addEventListener('click',()=>{
      RG.stop();RG.command({kind:'release'}).then(()=>message('Servo pulses OFF; support arm')).catch(e=>message(e.message));
    });
    $('savedRobotPhoto')?.addEventListener('click',()=>window.open('/shared.jpg?t='+Date.now(),'_blank'));
    $('robotUpdate')?.addEventListener('click',async()=>{
      const file=$('robotFirmware').files[0];if(!file)return message('Choose robotguard_web_ota.bin');
      if(!file.name.endsWith('.bin')||file.size>6160384||file.size<288)return message('Invalid application .bin size');
      try {
        await RG.stop();const state=await RG.request('/api/status');
        if(state.motion.active.some(Boolean)||state.motion.direction)return message('Support arm and press Release before update');
        if(!RG.connected)throw Error('Connect first');
        RG.updating=true;message('Uploading firmware. Keep robot powered.');
        const ctrl=new AbortController(),timeout=setTimeout(()=>ctrl.abort(),190000);
        let response;
        try {response=await fetch('/api/update',{method:'POST',headers:{'X-Robot-Key':key,'Content-Type':'application/octet-stream'},body:file,signal:ctrl.signal});}
        finally{clearTimeout(timeout);}
        const result=await response.json();if(!response.ok)throw Error(result.error||'Update rejected');
        RG.connected=false;message('Update accepted. Robot is restarting. Reopen its IP and connect to check version.');
      }catch(e){message('Update: '+e.message+'. If connection was lost, check the running version before retrying.');}
      finally{RG.updating=false;}
    });
    const directions={Forward:1,Backward:2,Left:3,Right:4};
    document.querySelectorAll('[data-car-command]').forEach(b=>{
      const d=directions[b.dataset.carCommand];
      if(!d){b.addEventListener('click',RG.stop);return;}
      b.style.touchAction='none';
      b.addEventListener('pointerdown',e=>{e.preventDefault();b.setPointerCapture(e.pointerId);RG.drive(d);});
      b.addEventListener('pointerup',RG.stop);b.addEventListener('pointercancel',RG.stop);b.addEventListener('lostpointercapture',()=>{if(held)RG.stop();});
      b.addEventListener('keydown',e=>{if((e.key===' '||e.key==='Enter')&&!e.repeat){e.preventDefault();RG.drive(d);}});
      b.addEventListener('keyup',e=>{if(e.key===' '||e.key==='Enter'){e.preventDefault();RG.stop();}});
    });
  });
  window.addEventListener('blur',()=>{if(held)RG.stop();});
  document.addEventListener('visibilitychange',()=>{if(document.hidden&&held)RG.stop();});
  window.addEventListener('pagehide',()=>{
    if(!RG.connected)return;
    held=null;clearTimeout(loopTimer);
    fetch('/api/control',{method:'POST',keepalive:true,headers:{'X-Robot-Key':key,'Content-Type':'application/json'},body:'{"kind":"stop"}'}).catch(()=>{});
  });
})();
