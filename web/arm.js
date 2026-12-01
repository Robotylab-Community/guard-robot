(() => {
 const ids=['base','shoulder','elbow'];
 const status=document.getElementById('armStatus');
 const report=s=>{if(status)status.textContent=s;};
 const visual=()=>{
   const val=n=>Number(document.getElementById(n+'Slider')?.value||90);
   const transforms={armBasePivot:`rotate(${val('base')-90} 130 225)`,armShoulderPivot:`rotate(${75-val('shoulder')} 150 130)`,armElbowPivot:`rotate(${110-val('elbow')} 330 130)`};
   Object.entries(transforms).forEach(([id,t])=>document.getElementById(id)?.setAttribute('transform',t));
 };
 ids.forEach((name,joint)=>{
   const slider=document.getElementById(name+'Slider');if(!slider)return;
   slider.disabled=true;slider.min=15;slider.max=165;slider.value=90;
   slider.addEventListener('input',()=>{document.getElementById(name+'Value').textContent=slider.value+'°';visual();});
   // Send only on deliberate completed change; never on page load/reconnect.
   slider.addEventListener('change',()=>RG.command({kind:'servo',joint,angle:Number(slider.value)})
     .then(()=>report('Command accepted; angle not measured. Other servo pulses OFF.'))
     .catch(e=>report(e.message)));
 });
 window.addEventListener('robot-status',e=>{
   ids.forEach((name,j)=>{const s=document.getElementById(name+'Slider');if(s){s.value=e.detail.motion.targets[j];s.disabled=false;document.getElementById(name+'Value').textContent=s.value+'°';}});visual();
   const c=document.getElementById('armConnectionStatus');if(c)c.textContent='Connected to P4';
 });
 const address=document.getElementById('armWsUrl');if(address){address.value=location.origin;address.readOnly=true;}
 document.getElementById('armWsConnect')?.addEventListener('click',()=>RG.connect().catch(e=>report(e.message)));
 document.querySelectorAll('[data-preset]').forEach(b=>{b.disabled=true;b.title='Preset angles have not been calibrated on this arm';});
 document.getElementById('gripOpenButton')?.addEventListener('click',()=>RG.command({kind:'servo',joint:3,angle:95}).then(()=>report('Open command 95 accepted')).catch(e=>report(e.message)));
 const close=document.getElementById('gripCloseButton');if(close){close.disabled=true;close.title='Closing angle/mechanism has not been calibrated';}
 visual();
})();
