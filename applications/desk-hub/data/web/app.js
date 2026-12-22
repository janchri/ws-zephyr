'use strict';
let templates=[];const emptyTemplate='-- Name: My App\nreturn {render=function() return {} end}';
const $=id=>document.getElementById(id);
let wifiAvailable=false, wifiState=null, wifiBusy=false, wifiConnecting=false, wifiTimer=null, wifiRefresh=null;
let selected=0, apps=[], dirty=false, firmwareAvailable=false, firmwareBusy=false, firmwareState=null, firmwareRefresh=null;
let hubCfg={city:'Munich',lat:'48.137',lon:'11.575',stop_id:'de:09162:8',stop_name:'DONNERSBERGERBR.',team_id:87,tz:'CET',cards:'desk,transit,bundesliga,pomodoro,hydration',focus_min:25,break_min:5,hydrate_min:45,auto_rotate:30,auto_home:true,ai_provider:'off',ai_url:'',ai_model:'',ai_has_key:false,ai_enabled:false,standby_app:'standby',standby_idle_min:0,standby_update_sec:60,standby_wifi_off:true,standby_avatar:true,standby_clock:true,standby_battery:true};
const AI_PRESETS={
  off:{url:'',model:'',needKey:false,help:'Built-in companion animations only. No AI calls are made.'},
  gemini:{url:'https://generativelanguage.googleapis.com/v1beta/openai/chat/completions',model:'gemini-2.5-flash-lite',needKey:true,help:'Free tier via Google AI Studio (aistudio.google.com). Create a free API key; no server hosting needed.'},
  groq:{url:'https://api.groq.com/openai/v1/chat/completions',model:'openai/gpt-oss-120b',needKey:true,help:'Free tier via console.groq.com/keys. Fast, creative responses; create a free API key, no hosting needed. Check console.groq.com/docs/models for enabled models.'},
  openrouter:{url:'https://openrouter.ai/api/v1/chat/completions',model:'meta-llama/llama-3.2-3b-instruct:free',needKey:true,help:'Free and paid models via openrouter.ai. Paste your OpenRouter API key; no hosting needed.'},
  openai:{url:'https://api.openai.com/v1/chat/completions',model:'gpt-4.1-nano',needKey:true,help:'Uses OpenAI API billing (platform.openai.com, separate from ChatGPT Plus). No hosting needed.'},
  lmstudio:{url:'http://127.0.0.1:1234/v1/chat/completions',model:'local-model',needKey:false,help:'100% free & local on your PC with LM Studio or Ollama — no account or API key needed. For ESP32, replace 127.0.0.1 with your PC LAN IP.'},
  custom:{url:'',model:'',needKey:false,help:'Any OpenAI-compatible /v1/chat/completions endpoint (HTTPS or local HTTP). API key is optional.'}
};
function message(text,error=false){$('message').textContent=text;$('message').classList.toggle('error',error)}
function profMsg(text,error=false){$('prof-message').textContent=text;$('prof-message').classList.toggle('error',error)}
function aiMsg(text,error=false){$('ai-message').textContent=text;$('ai-message').classList.toggle('error',error)}
function memMsg(text,error=false){$('mem-message').textContent=text;$('mem-message').classList.toggle('error',error)}
let memDirty=false;
function updateMemBytes(){const n=new TextEncoder().encode($('mem-text').value).length;const el=$('mem-bytes');el.textContent=`${n.toLocaleString()} / 2,048 B`;el.classList.toggle('error',n>2048)}
$('mem-text').addEventListener('input',()=>{memDirty=true;updateMemBytes()});
async function loadMemory(name){
  if(!name)return;
  $('mem-file').textContent=`${name}.md`;
  try{
    $('mem-text').value=await api(`/api/memories/${encodeURIComponent(name)}.md`);
    memDirty=false;updateMemBytes();memMsg('');
  }catch(e){memMsg('Could not load memory: '+e.message,true)}
}
async function saveMemory(andTest=false){
  const name=compState.active;if(!name)return;
  const text=$('mem-text').value;const bytes=new TextEncoder().encode(text).length;
  if(bytes>2048)return memMsg(`Memory is ${bytes} bytes (max 2048).`,true);
  try{
    await api(`/api/memories/${encodeURIComponent(name)}.md`,{method:'PUT',body:text});
    memDirty=false;
    if(!andTest){memMsg(`Saved ${name}.md. Applies on the next AI beat.`);return}
    memMsg(`Saved ${name}.md. Asking companion AI…`);
    const r=JSON.parse(await api('/api/ai/test',{method:'POST'}));
    if(r.ok){
      const b1=[r.act||r.mood,r.choreo||r.move,r.target&&r.target!=='center'?'@'+r.target:'',r.x?`x=${r.x}`:'',r.emote&&r.emote!=='none'?r.emote:''].filter(Boolean).join(' · ');
      const b2=[r.next_act||r.next_mood,r.next_choreo||r.next_move,r.next_target&&r.next_target!=='center'?'@'+r.next_target:'',r.next_x?`x=${r.next_x}`:'',r.next_emote&&r.next_emote!=='none'?r.next_emote:''].filter(Boolean).join(' · ');
      const dr=r.bond!=null?` (bond ${r.bond} · energy ${r.energy} · curiosity ${r.curiosity})`:'';
      memMsg(`${fmtPet(r.companion||name)} [${b1}]: "${r.caption}"${r.next_caption?` → [${b2}]: "${r.next_caption}"`:''}${dr}`);
    }else memMsg(r.error||'AI test failed.',true);
  }catch(e){let msg=e.message;try{msg=JSON.parse(msg).error||msg}catch{}memMsg(msg,true)}
}
$('mem-save').onclick=()=>saveMemory(false);
$('mem-test').onclick=()=>saveMemory(true);
$('mem-reset').onclick=async()=>{
  const name=compState.active;if(!name||!confirm(`Reset ${name}.md back to its default personality?`))return;
  try{
    $('mem-text').value=await api(`/api/memories/${encodeURIComponent(name)}.md`,{method:'DELETE'});
    memDirty=false;updateMemBytes();memMsg(`Reset ${name}.md to default.`);
  }catch(e){memMsg(e.message,true)}
};
async function api(path,options={}){const read=!options.method||options.method==='GET';for(let attempt=0;;attempt++){try{const response=await fetch(path,{...options,headers:{'X-Desk-Hub':'1',...options.headers}});const text=await response.text();if(!response.ok){const error=new Error(text||`HTTP ${response.status}`);error.httpStatus=response.status;throw error}return text}catch(error){if(!read||attempt>=2||(error.httpStatus&&error.httpStatus!==503&&error.httpStatus!==409))throw error;await new Promise(resolve=>setTimeout(resolve,150*(attempt+1)))}}}
function changed(){dirty=true}
$('source').addEventListener('input',changed);$('name').addEventListener('input',changed);
async function refresh(){apps=JSON.parse(await api('/api/apps'));const library=$('library');library.replaceChildren();for(const app of apps){const button=document.createElement('button');button.classList.toggle('active',app.id===selected);button.textContent=app.used?app.name:'Empty slot';const small=document.createElement('small');small.textContent=`Slot ${app.id+1}${app.used?'':' · Create an app'}`;button.append(small);button.onclick=()=>select(app.id);library.append(button)}}
function setSource(source){const lines=source.split('\n');$('name').value=lines[0].startsWith('-- Name: ')?lines.shift().slice(9):'My App';$('source').value=lines.join('\n')}
async function select(slot){if(dirty&&!confirm('Discard unsaved changes?'))return;try{const starter=templates.find(template=>template.file==='desk.lua');const source=apps[slot].used?await api(`/api/apps/${slot}`):starter?await api(`/api/library/${starter.file}`):emptyTemplate;selected=slot;setSource(source);dirty=false;await refresh();message(apps[slot].used?'Ready to edit.':'Empty slot. Save to create your app.')}catch(error){message(error.message,true)}}
function source(){const name=$('name').value.trim()||'My App';if(!/^[\x20-\x7e]+$/.test(name)||/["\\]/.test(name))throw new Error('Use a simple app name without quotes or backslashes.');return `-- Name: ${name}\n${$('source').value}`}
async function save(run=false){try{const value=source();if(new TextEncoder().encode(value).length>32768)throw new Error('App exceeds the 32768-byte limit.');await api(`/api/apps/${selected}`,{method:'PUT',body:value});dirty=false;await refresh();if(run)await api(`/api/run/${selected}`,{method:'POST'});message(run?'Saved. Running on the device. Hold L+R to return to Apps.':'Saved on your hub.')}catch(error){message(error.message,true)}}
$('save').onclick=()=>save();$('run').onclick=()=>save(true);
$('delete').onclick=async()=>{if(!confirm('Delete this saved app? Download a copy first if you want to keep it.'))return;try{await api(`/api/apps/${selected}`,{method:'DELETE'});dirty=false;await refresh();await select(selected);message('App deleted.')}catch(error){message(error.message,true)}};
$('download').onclick=()=>{try{const url=URL.createObjectURL(new Blob([source()],{type:'text/plain'}));const a=document.createElement('a');a.href=url;a.download=`desk-hub-${selected+1}.lua`;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000)}catch(error){message(error.message,true)}};
const CARD_ALIAS={clock:'desk',weather:'desk',match:'bundesliga',matchday:'bundesliga',conway:'game_of_life',tamagotchi:'pocket_pet'};
function enabledCardIds(){
  const raw=String(hubCfg.cards||'').split(',').map(s=>CARD_ALIAS[s.trim()]||s.trim()).filter(Boolean);
  return [...new Set(raw)];
}
function renderAppChoices(){
  const enabled=new Set(enabledCardIds());
  const box=$('prof-cards');box.replaceChildren();
  for(const t of templates){
    const id=t.file.replace(/\.lua$/i,'');
    if(id==='standby'&&!enabled.has(id))continue;
    const lbl=document.createElement('label');lbl.className='card-chip';
    const cb=document.createElement('input');cb.type='checkbox';cb.value=id;
    cb.checked=enabled.size?enabled.has(id):true;
    lbl.append(cb,' ',t.name);box.append(lbl);
  }
  const sel=$('comp-scene'), cur=sel.value||'dashboard';
  sel.replaceChildren(new Option('Living Home (Enabled apps)','dashboard'));
  for(const t of templates)sel.add(new Option(t.name,t.file.replace(/\.lua$/i,'')));
  sel.add(new Option('Solo Companion','standalone'));
  sel.value=[...sel.options].some(o=>o.value===cur)?cur:'dashboard';
  const ssel=$('stby-app');
  if(ssel){
    const want=hubCfg.standby_app||'standby';
    ssel.replaceChildren();
    for(const t of templates)ssel.add(new Option(`${t.name} (${t.file})`,t.file.replace(/\.lua$/i,'')));
    if(![...ssel.options].some(o=>o.value===want))ssel.add(new Option(`${want} (${want}.lua)`,want));
    ssel.value=want;
  }
}
async function loadTemplates(){
  templates=JSON.parse(await api('/api/library'));
  templates.sort((a,b)=>a.name.localeCompare(b.name));
  $('example').replaceChildren(new Option('Choose an app or card',''));
  for(const template of templates){const option=document.createElement('option');option.value=template.file;option.textContent=template.name;$('example').append(option)}
  renderAppChoices();
}
$('example').onchange=async()=>{const file=$('example').value;if(!file)return;if(dirty&&!confirm('Replace your unsaved source?'))return;try{setSource(await api(`/api/library/${file}`));dirty=true;message('Loaded from library. Save it to install in this slot.')}catch(error){message(error.message,true)}$('example').value=''};

function switchTab(tab){
  for(const other of ['hub','settings','studio']){$(other).hidden=other!==tab;$(other+'-tab').setAttribute('aria-selected',String(other===tab))}
  if(tab==='settings'){stopPreview();loadConfig();refreshSystem();if(firmwareAvailable)refreshFirmware();if(wifiAvailable)openWifiSettings()}
  else if(tab==='hub'){clearTimeout(wifiTimer);openHub()}
  else{stopPreview();clearTimeout(wifiTimer)}
}
for(const tab of ['hub','settings','studio'])$(tab+'-tab').onclick=()=>switchTab(tab);
function switchStudio(sub){
  for(const k of ['apps','cards','comp']){$('studio-'+k).hidden=k!==sub;$('studio-'+k+'-btn').classList.toggle('active',k===sub)}
  if(sub==='cards')refreshCards();
}
$('studio-apps-btn').onclick=()=>switchStudio('apps');
$('studio-cards-btn').onclick=()=>switchStudio('cards');
$('studio-comp-btn').onclick=()=>switchStudio('comp');
window.addEventListener('beforeunload',event=>{if(dirty||compDirty||memDirty||cardDirty){event.preventDefault();event.returnValue=''}});
$('source').addEventListener('keydown',event=>{if(event.key==='Tab'){event.preventDefault();const input=event.target;input.setRangeText('  ',input.selectionStart,input.selectionEnd,'end');dirty=true}});

function applyConfigToForm(c){
  hubCfg={...hubCfg,...c};
  $('prof-city').value=hubCfg.city||'Munich';
  $('prof-lat').value=hubCfg.lat||'48.137';
  $('prof-lon').value=hubCfg.lon||'11.575';
  $('prof-tz').value=hubCfg.tz||'CET';
  $('prof-team').value=String(hubCfg.team_id||87);
  $('prof-stop').value=hubCfg.stop_name||'DONNERSBERGERBR.';
  $('prof-focus').value=String(hubCfg.focus_min||25);
  $('prof-break').value=String(hubCfg.break_min||5);
  $('prof-hydr').value=String(hubCfg.hydrate_min||45);
  const rot=Number(hubCfg.auto_rotate??30);
  $('prof-rotate').value=String(rot>0&&rot<30?30:rot);
  $('prof-autohome').checked=hubCfg.auto_home!==false;
  if($('prof-battery'))$('prof-battery').checked=!!hubCfg.battery_mode;
  if($('sys-ntp'))$('sys-ntp').value=hubCfg.ntp_server||'';
  if($('stby-idle'))$('stby-idle').value=String(hubCfg.standby_idle_min||0);
  if($('stby-update'))$('stby-update').value=String(hubCfg.standby_update_sec??60);
  if($('stby-wifi'))$('stby-wifi').checked=hubCfg.standby_wifi_off!==false;
  if($('stby-avatar'))$('stby-avatar').checked=hubCfg.standby_avatar!==false;
  if($('stby-clock'))$('stby-clock').checked=hubCfg.standby_clock!==false;
  if($('stby-battery'))$('stby-battery').checked=hubCfg.standby_battery!==false;
  renderAppChoices();
  syncAiForm(hubCfg.ai_provider||'off',false);
}
function syncAiForm(provider,applyPreset=false){
  const p=AI_PRESETS[provider]?provider:'off';
  const preset=AI_PRESETS[p];
  $('ai-provider').value=p;
  $('ai-fields').hidden=p==='off';
  $('ai-test').hidden=p==='off';
  $('ai-help').textContent=preset.help;
  $('ai-clear-key').hidden=!hubCfg.ai_has_key;
  $('ai-key-wrap').hidden=p==='lmstudio';
  if(applyPreset){
    if(preset.url)$('ai-url').value=preset.url;else if(p==='custom'&&!$('ai-url').value)$('ai-url').value='';
    if(preset.model)$('ai-model').value=preset.model;
  }else{
    $('ai-url').value=hubCfg.ai_url||preset.url||'';
    $('ai-model').value=hubCfg.ai_model||preset.model||'';
  }
  $('ai-key').value='';
  $('ai-key').placeholder=hubCfg.ai_has_key?'Saved on hub (leave blank to keep)':(preset.needKey?'Paste API key':'Optional API key');
}
function readConfigFromForm(){
  const cards=[...$('prof-cards').querySelectorAll('input[type=checkbox]:checked')].map(c=>c.value);
  return {
    city:$('prof-city').value.trim()||'Munich',
    lat:$('prof-lat').value.trim()||'48.137',
    lon:$('prof-lon').value.trim()||'11.575',
    stop_id:hubCfg.stop_id||'de:09162:8',
    stop_name:($('prof-stop').value.trim()||'DONNERSBERGERBR.').toUpperCase().slice(0,24),
    team_id:Number($('prof-team').value)||87,
    tz:$('prof-tz').value||'CET',
    cards:cards.length?cards.join(','):(templates[0]?.file.replace(/\.lua$/i,'')||'desk'),
    focus_min:Math.max(1,Math.min(90,Number($('prof-focus').value)||25)),
    break_min:Math.max(1,Math.min(30,Number($('prof-break').value)||5)),
    hydrate_min:Math.max(5,Math.min(180,Number($('prof-hydr').value)||45)),
    auto_rotate:(()=>{const v=Number($('prof-rotate').value)||0;return v<=0?0:Math.max(30,Math.min(300,v))})(),
    auto_home:$('prof-autohome').checked?1:0,
    battery_mode:$('prof-battery')?.checked?1:0,
  };
}
async function loadConfig(){try{applyConfigToForm(JSON.parse(await api('/api/config')))}catch{}}
async function saveConfig(applyNow=true){
  const c=readConfigFromForm();
  try{
    const updated=JSON.parse(await api('/api/config',{method:'PUT',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(c).toString()}));
    applyConfigToForm(updated);
    if(applyNow)await api('/api/run/home',{method:'POST'});
    profMsg(applyNow?'Saved! Living Home is updating on your Desk Hub.':'Desk profile saved.');
    startPreview($('comp-source').value||undefined);
  }catch(e){profMsg(e.message,true)}
}
$('prof-save').onclick=()=>saveConfig(true);
$('prof-save-only').onclick=()=>saveConfig(false);
$('ai-provider').onchange=()=>{syncAiForm($('ai-provider').value,true);aiMsg('')};
$('ai-save').onclick=async()=>{
  const provider=$('ai-provider').value||'off';
  const body=new URLSearchParams({ai_provider:provider,ai_url:$('ai-url').value.trim(),ai_model:$('ai-model').value.trim()});
  const key=$('ai-key').value.trim();
  if(key)body.set('ai_key',key);
  try{
    const updated=JSON.parse(await api('/api/config',{method:'PUT',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body.toString()}));
    applyConfigToForm(updated);
    await api('/api/run/home',{method:'POST'});
    aiMsg(updated.ai_enabled?`AI active (${updated.ai_provider} · ${updated.ai_model}). Companions will improvise when online.`:provider==='off'?'Companion AI turned off. Using built-in patterns.':'Saved. Add an API key (or pick Local LM Studio) to enable AI.');
  }catch(e){aiMsg(e.message,true)}
};
$('ai-clear-key').onclick=async()=>{
  try{
    const updated=JSON.parse(await api('/api/config',{method:'PUT',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'ai_clear_key=1'}));
    applyConfigToForm(updated);
    aiMsg('Saved API key cleared from Desk Hub.');
  }catch(e){aiMsg(e.message,true)}
};
$('ai-test').onclick=async()=>{
  aiMsg('Asking companion AI…');
  try{
    const r=JSON.parse(await api('/api/ai/test',{method:'POST'}));
    if(r.ok){
      const b1=[r.act||r.mood,r.choreo||r.move,r.target&&r.target!=='center'?'@'+r.target:'',r.x?`x=${r.x}`:'',r.emote&&r.emote!=='none'?r.emote:''].filter(Boolean).join(' · ');
      const b2=[r.next_act||r.next_mood,r.next_choreo||r.next_move,r.next_target&&r.next_target!=='center'?'@'+r.next_target:'',r.next_x?`x=${r.next_x}`:'',r.next_emote&&r.next_emote!=='none'?r.next_emote:''].filter(Boolean).join(' · ');
      const dr=r.bond!=null?` (bond ${r.bond} · energy ${r.energy} · curiosity ${r.curiosity})`:'';
      aiMsg(`${fmtPet(r.companion||'buddy')} [${b1}]: "${r.caption}"${r.next_caption?` → [${b2}]: "${r.next_caption}"`:''}${dr}`);
    }else aiMsg(r.error||'AI test failed.',true);
  }catch(e){let msg=e.message;try{msg=JSON.parse(msg).error||msg}catch{}aiMsg(msg,true)}
};
async function launchHome(){try{await api('/api/run/home',{method:'POST'});compMsg('Living Home is running on your Desk Hub.')}catch(e){compMsg(e.message,true)}}
$('home-run').onclick=launchHome;$('header-home').onclick=launchHome;

$('prof-city-btn').onclick=async()=>{
  const q=$('prof-city').value.trim();if(!q)return;
  try{
    const r=await fetch(`https://geocoding-api.open-meteo.com/v1/search?name=${encodeURIComponent(q)}&count=1`);
    const d=await r.json();const loc=d.results?.[0];
    if(!loc)return profMsg(`No city found for "${q}".`,true);
    $('prof-city').value=loc.name;$('prof-lat').value=Number(loc.latitude).toFixed(3);$('prof-lon').value=Number(loc.longitude).toFixed(3);
    profMsg(`Found ${loc.name}${loc.country?', '+loc.country:''} (${$('prof-lat').value}, ${$('prof-lon').value}). Click Save & apply to Hub.`);
    startPreview($('comp-source').value||undefined);
  }catch(e){profMsg('City lookup failed: '+e.message,true)}
};
$('prof-stop-btn').onclick=async()=>{
  const q=$('prof-stop').value.trim();if(!q)return;
  try{
    const r=await fetch(`https://www.mvg.de/api/bgw-pt/v3/locations?query=${encodeURIComponent(q)}&locationTypes=STATION`);
    const list=await r.json();const st=list.find(x=>x.globalId&&x.name);
    if(!st)return profMsg('No Munich MVG station found for "'+q+'".',true);
    const norm=s=>String(s||'').replace(/ä/g,'ae').replace(/ö/g,'oe').replace(/ü/g,'ue').replace(/Ä/g,'Ae').replace(/Ö/g,'Oe').replace(/Ü/g,'Ue').replace(/ß/g,'ss');
    hubCfg.stop_id=st.globalId;hubCfg.stop_name=norm(st.name).toUpperCase().slice(0,20);$('prof-stop').value=hubCfg.stop_name;
    profMsg(`Found MVG stop ${st.name} (${st.globalId}). Click Save & apply to Hub.`);
    startPreview($('comp-source').value||undefined);
  }catch(e){profMsg('MVG lookup failed: '+e.message,true)}
};
for(const id of ['prof-team','prof-focus','prof-hydr','prof-tz'])$(id).onchange=()=>startPreview($('comp-source').value||undefined);

function wifiMessage(text,error=false){$('wifi-message').textContent=text;$('wifi-message').classList.toggle('error',error)}
function wifiButtons(){const enabled=wifiAvailable&&wifiState?.enabled&&!wifiConnecting,canConfigure=enabled&&(wifiState?.sta_enabled!==false||wifiState?.ap_mode);$('wifi-fields').disabled=!canConfigure;$('wifi-scan').disabled=!canConfigure||wifiBusy||!!wifiState?.scanning;$('wifi-connect').disabled=!canConfigure||wifiBusy||!!wifiState?.scanning;$('wifi-networks').disabled=!canConfigure||wifiBusy||!!wifiState?.scanning}
function showWifi(state){wifiState=state;$('wifi-state').textContent=!state.enabled?'Wi-Fi is off. Enable it in Settings on the device.':state.ap_mode?'Desk-Hub-Setup is on. Scan for a network or save its credentials, then select STA mode on the device to connect.':state.sta_enabled===false?'Wi-Fi is on. Select STA or AP mode in device Settings.':state.connected?`Connected${state.ssid?' to '+state.ssid:''}.`:'Wi-Fi is on. Choose a network to connect.';
const picker=$('wifi-networks'), chosen=picker.value;picker.replaceChildren(new Option(state.scanning?'Scanning…':state.networks.length?'Choose a nearby network':'No networks found. Scan again or enter a network name.',''));
for(const network of [...state.networks].sort((a,b)=>b.rssi-a.rssi)){const option=new Option(`${network.ssid} · ${network.rssi} dBm · ${network.security}`,network.ssid);option.disabled=!network.connectable;option.dataset.open=String(network.security==='Open');picker.add(option)}picker.value=chosen;
if(state.scanning)wifiMessage('Scanning for nearby networks…');else if(state.scan_error)wifiMessage('The Wi-Fi scan failed or timed out. Try scanning again.',true);else if(!wifiConnecting)wifiMessage(state.networks.length?`${state.networks.length} nearby networks found.`:'');wifiButtons()}
async function fetchWifiState(){clearTimeout(wifiTimer);try{showWifi(JSON.parse(await api('/api/wifi')));if(wifiState.scanning&&!wifiConnecting)wifiTimer=setTimeout(refreshWifi,1000)}catch(error){wifiState=null;wifiButtons();wifiMessage('Cannot reach Wi-Fi settings. '+error.message,true)}}
function refreshWifi(){if(!wifiRefresh)wifiRefresh=fetchWifiState().finally(()=>{wifiRefresh=null});return wifiRefresh}
async function requestWifiScan(){if(!wifiState?.enabled||(wifiState.sta_enabled===false&&!wifiState.ap_mode)||wifiState.scanning||wifiBusy||wifiConnecting)return;wifiBusy=true;wifiButtons();wifiMessage('Starting Wi-Fi scan…');try{await api('/api/wifi/scan',{method:'POST'});await refreshWifi()}catch(error){wifiMessage(error.message,true)}finally{wifiBusy=false;wifiButtons()}}
async function openWifiSettings(){await refreshWifi();if(wifiState?.enabled&&(wifiState.sta_enabled!==false||wifiState.ap_mode)&&!wifiState.scanning&&!wifiState.networks.length)await requestWifiScan()}
$('wifi-scan').onclick=requestWifiScan;
$('wifi-networks').onchange=()=>{const option=$('wifi-networks').selectedOptions[0];if(!option?.value)return;$('ssid').value=option.value;$('password').value='';$('password').disabled=option.dataset.open==='true';if(!$('password').disabled)$('password').focus()};
$('ssid').oninput=()=>{$('wifi-networks').value='';$('password').disabled=false};
$('wifi-form').onsubmit=async event=>{event.preventDefault();if(wifiBusy||wifiConnecting||wifiState?.scanning||!wifiState?.enabled||(wifiState?.sta_enabled===false&&!wifiState?.ap_mode))return;const ssid=$('ssid').value,password=$('password').disabled?'':$('password').value;const bytes=new TextEncoder();if(!ssid||bytes.encode(ssid).length>32)return wifiMessage('Network names must contain 1–32 bytes.',true);if(password&&(bytes.encode(password).length<8||bytes.encode(password).length>63))return wifiMessage('Passwords must contain 8–63 bytes, or be empty for an open network.',true);wifiBusy=true;wifiButtons();clearTimeout(wifiTimer);wifiMessage('Saving network…');try{const result=await api('/api/wifi/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({ssid,password}).toString()});wifiConnecting=!wifiState?.ap_mode;$('password').value='';wifiMessage(result)}catch(error){wifiMessage('Could not confirm the connection change. '+error.message+' If the hub disconnected, reopen it at its new address or join Desk-Hub-Setup.',true)}finally{wifiBusy=false;wifiButtons()}};

function firmwareMessage(text,error=false){$('firmware-message').textContent=text;$('firmware-message').classList.toggle('error',error)}
function sysMsg(text,error=false){$('sys-message').textContent=text;$('sys-message').classList.toggle('error',error)}
function stbyMsg(text,error=false){if($('stby-message')){$('stby-message').textContent=text;$('stby-message').classList.toggle('error',error)}}
function readStandbyForm(){
  return {
    standby_app:($('stby-app')?.value||'standby').trim(),
    standby_idle_min:Number($('stby-idle')?.value||0),
    standby_update_sec:Number($('stby-update')?.value??60),
    standby_wifi_off:$('stby-wifi')?.checked?1:0,
    standby_avatar:$('stby-avatar')?.checked?1:0,
    standby_clock:$('stby-clock')?.checked?1:0,
    standby_battery:$('stby-battery')?.checked?1:0,
  };
}
async function saveStandby(runNow=false){
  const s=readStandbyForm();
  try{
    const updated=JSON.parse(await api('/api/config',{method:'PUT',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(s).toString()}));
    applyConfigToForm(updated);
    if(runNow){
      await api('/api/run/standby',{method:'POST'});
      stbyMsg(updated.standby_wifi_off?'Entering Standby. Wi-Fi turns off on the board — press any button on Desk Hub to wake.':'Entering Standby on Desk Hub. Press any button to wake.');
    }else{
      stbyMsg('Standby settings saved.');
    }
  }catch(e){stbyMsg(e.message,true)}
}
if($('stby-save'))$('stby-save').onclick=()=>saveStandby(false);
if($('stby-run'))$('stby-run').onclick=()=>saveStandby(true);
if($('stby-preview'))$('stby-preview').onclick=()=>{
  const id=$('stby-app')?.value||'standby';
  $('comp-scene').value=id;
  switchTab('hub');
};
if($('stby-edit'))$('stby-edit').onclick=async()=>{
  const id=$('stby-app')?.value||'standby';
  switchTab('studio');
  switchStudio('cards');
  await refreshCards();
  await selectCard('library',id);
};
async function refreshSystem(){
  try{
    const s=JSON.parse(await api('/api/system'));
    const up=`${Math.floor(s.uptime_sec/3600)}h ${Math.floor((s.uptime_sec%3600)/60)}m`;
    const net=s.connected?`${s.ip||'no IP'}${s.ssid?' ('+s.ssid+(s.rssi?`, ${s.rssi} dBm`:'')+')':''}`:s.ap_mode?'AP 192.168.0.1':'Offline';
    const clk=s.clock_synced?`${s.utc} (synced ${s.clock_age_sec}s ago)`:`${s.utc||'unset'} (not yet synced)`;
    const fs=s.fs_total_kb?`${s.fs_free_kb.toLocaleString()} / ${s.fs_total_kb.toLocaleString()} KiB free`:'unavailable';
    const bat=s.battery_available?`${(s.battery_mv/1000).toFixed(2)} V${s.battery_pct>=0?` (${s.battery_pct}%)`:''}`:'unavailable';
    $('sys-state').textContent=`v${s.version} · Up ${up} · Battery: ${bat} · Net: ${net} · Clock: ${clk} · Storage: ${fs}`;
  }catch(e){$('sys-state').textContent='Diagnostics unavailable: '+e.message}
}
$('sys-refresh').onclick=refreshSystem;
$('sys-sync').onclick=async()=>{
  sysMsg('Syncing clock with SNTP…');
  try{
    const r=JSON.parse(await api('/api/clock/sync',{method:'POST'}));
    sysMsg(`Clock synced: ${r.utc}`);
    await refreshSystem();
  }catch(e){let msg=e.message;try{msg=JSON.parse(msg).error||msg}catch{}sysMsg(msg,true)}
};
$('sys-ntp-save').onclick=async()=>{
  try{
    const updated=JSON.parse(await api('/api/config',{method:'PUT',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({ntp_server:$('sys-ntp').value.trim()}).toString()}));
    applyConfigToForm(updated);
    sysMsg(updated.ntp_server?`Custom NTP server set to ${updated.ntp_server}.`:'Using default SNTP servers (pool.ntp.org + fallbacks).');
  }catch(e){sysMsg(e.message,true)}
};
function firmwareButtons(){const state=firmwareState;const safe=state&&state.confirmed&&state.next_boot==='normal';$('firmware-upload').disabled=firmwareBusy||!safe;$('firmware-confirm').disabled=firmwareBusy||!state||state.confirmed||state.next_boot==='test';$('firmware-reboot').disabled=firmwareBusy||!state;$('firmware-file').disabled=firmwareBusy||!safe;$('firmware-refresh').disabled=firmwareBusy}
async function fetchFirmwareState(){try{firmwareState=JSON.parse(await api('/api/firmware'));const state=firmwareState;const description=state.next_boot==='test'?'Update staged. Restart to test it.':state.next_boot==='revert'?'Test firmware. Restart will revert unless you keep it.':state.confirmed?'Confirmed firmware.':'Initial firmware is unconfirmed. Keep it before uploading updates.';$('firmware-state').textContent=`Version ${state.version} · ${description}`;$('firmware-reboot').textContent=state.next_boot==='test'?'Restart and test':state.next_boot==='revert'?'Restart and revert':'Restart';firmwareButtons()}catch(error){firmwareState=null;firmwareMessage('Cannot reach firmware status. Wait for boot, then refresh. '+error.message,true)}finally{firmwareButtons()}}
function refreshFirmware(){if(!firmwareRefresh)firmwareRefresh=fetchFirmwareState().finally(()=>{firmwareRefresh=null});return firmwareRefresh}
$('firmware-upload').onclick=async()=>{const file=$('firmware-file').files[0];if(!file)return firmwareMessage('Choose a signed firmware image first.',true);if(!firmwareState||file.size>firmwareState.max_upload)return firmwareMessage('The firmware file is too large.',true);firmwareBusy=true;firmwareButtons();$('firmware-progress').hidden=false;firmwareMessage('Uploading to the inactive firmware slot…');try{const result=await new Promise((resolve,reject)=>{const xhr=new XMLHttpRequest();xhr.open('PUT','/api/firmware');xhr.setRequestHeader('X-Desk-Hub','1');xhr.setRequestHeader('Content-Type','application/octet-stream');xhr.timeout=300000;xhr.upload.onprogress=event=>{if(event.lengthComputable)$('firmware-progress').value=event.loaded/event.total*100};xhr.onload=()=>xhr.status>=200&&xhr.status<300?resolve(xhr.responseText):reject(new Error(xhr.responseText||`HTTP ${xhr.status}`));xhr.onerror=()=>reject(new Error('Upload connection failed. Reconnect and check firmware status.'));xhr.ontimeout=()=>reject(new Error('Upload timed out. Reconnect and check firmware status.'));xhr.send(file)});firmwareMessage(result)}catch(error){firmwareMessage(error.message,true)}finally{firmwareBusy=false;await refreshFirmware();firmwareButtons()}};
$('firmware-confirm').onclick=async()=>{if(!confirm('Keep this firmware permanently? Automatic rollback will end.'))return;firmwareBusy=true;firmwareButtons();try{firmwareMessage(await api('/api/firmware/confirm',{method:'POST'}))}catch(error){firmwareMessage(error.message,true)}finally{firmwareBusy=false;await refreshFirmware()}};
$('firmware-reboot').onclick=async()=>{if(!confirm($('firmware-reboot').textContent+' now?'))return;firmwareBusy=true;firmwareButtons();try{firmwareMessage(await api('/api/firmware/reboot',{method:'POST'}));setTimeout(()=>{firmwareBusy=false;refreshFirmware()},20000)}catch(error){firmwareMessage(error.message,true);firmwareBusy=false;firmwareButtons()}};
$('firmware-refresh').onclick=refreshFirmware;

let dataBusy=false;
function dataMsg(text,error=false){if($('data-message')){$('data-message').textContent=text;$('data-message').classList.toggle('error',error)}}
async function decodeDataBundle(file){
  const buf=await file.arrayBuffer(), u8=new Uint8Array(buf);
  let text;
  if(u8.length>=2&&u8[0]===0x1f&&u8[1]===0x8b){
    if(typeof DecompressionStream==='undefined')throw new Error('Browser does not support gzip decompression.');
    text=await new Response(new Blob([u8]).stream().pipeThrough(new DecompressionStream('gzip'))).text();
  }else text=new TextDecoder().decode(u8);
  const bundle=JSON.parse(text);
  if(!bundle||bundle.format!=='desk-hub-data-v1')throw new Error('Not a valid Desk Hub data bundle (.json.gz).');
  return bundle;
}
if($('data-upload'))$('data-upload').onclick=async()=>{
  const file=$('data-file')?.files?.[0];
  if(!file)return dataMsg('Choose a desk-hub-data.json.gz bundle first.',true);
  if(dataBusy)return;
  dataBusy=true;$('data-upload').disabled=true;$('data-file').disabled=true;
  const prog=$('data-progress');prog.hidden=false;prog.value=0;
  try{
    dataMsg('Reading data bundle…');
    const bundle=await decodeDataBundle(file);
    const items=[];
    for(const [name,content] of Object.entries(bundle.apps||{}))items.push({label:`apps/${name}`,get:`/api/library/${encodeURIComponent(name)}`,put:`/api/library/${encodeURIComponent(name)}`,content});
    for(const [name,content] of Object.entries(bundle.lib||{}))items.push({label:`lib/${name}`,get:`/api/lib/${encodeURIComponent(name)}`,put:`/api/lib/${encodeURIComponent(name)}`,content});
    for(const [name,content] of Object.entries(bundle.avatars||{}))items.push({label:`avatars/${name}`,get:`/api/avatars/${encodeURIComponent(name)}`,put:`/api/avatars/${encodeURIComponent(name)}`,content});
    if($('data-memories')?.checked){
      for(const [name,content] of Object.entries(bundle.memories||{}))items.push({label:`memories/${name}`,get:`/api/memories/${encodeURIComponent(name)}`,put:`/api/memories/${encodeURIComponent(name)}`,content});
    }
    if(typeof bundle.web==='string')items.push({label:'index.html',get:'/index.html',put:'/api/web',content:bundle.web});
    let updated=0, skipped=0, webUpdated=false;
    for(let i=0;i<items.length;i++){
      const it=items[i];
      dataMsg(`Checking ${it.label} (${i+1}/${items.length})…`);
      let remote=null;
      try{remote=await api(it.get)}catch(e){if(e.httpStatus!==404)throw e}
      if(remote===it.content){skipped++}
      else{
        dataMsg(`Uploading ${it.label} (${i+1}/${items.length})…`);
        await api(it.put,{method:'PUT',headers:{'Content-Type':'text/plain; charset=utf-8'},body:it.content});
        updated++;if(it.put==='/api/web')webUpdated=true;
      }
      prog.value=((i+1)/Math.max(1,items.length))*100;
    }
    compCache.clear();cardCache.clear();rigSrc=null;
    try{await loadTemplates()}catch{}
    dataMsg(updated?`Updated ${updated} file${updated===1?'':'s'} (${skipped} unchanged).${webUpdated?' Reload the page to use the updated website.':''}`:`All ${skipped} files are already up to date.`);
  }catch(e){dataMsg('Data upload failed: '+e.message,true)}
  finally{dataBusy=false;$('data-upload').disabled=false;$('data-file').disabled=false}
};

let previousError='';setInterval(async()=>{if(firmwareBusy||dataBusy)return;try{const error=await api('/api/status');if(error&&error!==previousError){message('Device: '+error,true);compMsg('Device: '+error,true)}previousError=error}catch{}},2000);

// Live Fengari preview & Companion management
let compState={active:'',calm:false,avatars:[]}, compCache=new Map(), compLua=null, compTimer=null, compPaused=false, compPreset='desk', compLoadId=0, fengariLoad=null, compDirty=false;
const STANDALONE_MOODS=[['idle','Idle'],['cheer','Cheer'],['sad','Sad'],['worried','Worried'],['rain','Rain'],['hurry','Hurry'],['panic','Panic'],['alert','Alert'],['sleep','Sleep']];
const COMP_GLUE=""/*__PREVIEW_SHIM__*/;
const CARD_STARTER=`-- Name: My Card
-- Living Home card (also runs standalone in any App Slot).
local D = hub.draw
local count = 0
return {
  id = "my_card",
  pill = function() return "CARD" end,
  on_select = function(ctx) count = count + 1; ctx.trigger_pet() end,
  state = function(want_ai)
    return {tag = "mc:" .. count, mood = "idle", caption = "Taps: " .. count, ext = want_ai and ("taps=" .. count) or nil}
  end,
  draw = function(ctx)
    ctx.add_text("MY CARD", 10, 10, 3)
    ctx.add_text("Press Select: " .. count, 10, 50, 2)
  end,
}
`;
const cardCache=new Map();
let rigSrc=null;

function compMsg(t,err=false){$('comp-message').textContent=t;$('comp-message').classList.toggle('error',err);if($('studio-comp-msg')){$('studio-comp-msg').textContent=t;$('studio-comp-msg').classList.toggle('error',err)}}
function stopPreview(){clearInterval(compTimer);compTimer=null}
function ensureFengari(){if(window.fengari)return Promise.resolve(true);if(!fengariLoad)fengariLoad=new Promise(res=>{const s=document.createElement('script');s.src='https://cdn.jsdelivr.net/npm/fengari-web@0.1.4/dist/fengari-web.js';s.onload=()=>res(!!window.fengari);s.onerror=()=>res(false);document.head.appendChild(s)});return fengariLoad}
function fmtPet(id){return id.replace(/[_-]+/g,' ').replace(/\b\w/g,c=>c.toUpperCase())}
function renderCompList(){const el=$('comp-list');el.replaceChildren();for(const name of compState.avatars){const b=document.createElement('button');b.classList.toggle('active',name===compState.active);b.textContent=fmtPet(name);const s=document.createElement('small');s.textContent=name===compState.active?'Active buddy':'Pick';b.append(s);b.onclick=()=>selectCompanion(name);el.append(b)}$('comp-calm').textContent=compState.calm?'Calm mode':'Lively mode';$('comp-calm').classList.toggle('primary',compState.calm)}
function presetsForScene(scene){
  if(scene==='standalone')return STANDALONE_MOODS;
  if(scene==='dashboard'){
    const ids=enabledCardIds().filter(id=>templates.some(t=>t.file===id+'.lua'));
    const list=ids.map(id=>[id,templates.find(t=>t.file===id+'.lua')?.name||fmtPet(id)]);
    list.push(['select','Select'],['pet','Tap to Pet ♥']);
    return list;
  }
  return [['select','Select'],['pet','Tap to Pet ♥']];
}
function renderPresets(){const scene=$('comp-scene').value, list=presetsForScene(scene);const stateful=scene==='standalone'||scene==='dashboard';if(stateful&&!list.some(p=>p[0]===compPreset))compPreset=list[0][0];const el=$('comp-presets');el.replaceChildren();for(const [id,lbl] of list){const b=document.createElement('button');b.type='button';b.textContent=lbl;b.classList.toggle('active',stateful&&id===compPreset&&id!=='select'&&id!=='pet');b.onclick=()=>{if(stateful&&id!=='select'&&id!=='pet')compPreset=id;renderPresets();if(compLua){compLua.call('SET_MOOD',[id]);compLua.tick()}};el.append(b)}}
const COMP_STARTER=`-- Name: My Companion
-- Hybrid rig skin powered by firmware hub.rig + hub.draw.
local D,R=hub.draw,hub.rig
local P={x=50,vx=0,lift=0,squash=1,lean=0,head=0,arm_l=0,arm_r=0,extra=0,stride=0,facing=1,face=0,frame=0,ai=false,mood="idle"}
R.reset(0)
local function step(e,ctx) if e=="tick" then R.step(P,ctx) end end
local function draw_rig(opts)
  opts=opts or {}; local cols,ground=opts.cols or 100,opts.ground or 37
  if not opts.no_floor then D.span(ground,1,cols) end
  local bx,by=P.x+P.lean*2,ground-7-P.lift
  local rx,ry=6.5/math.sqrt(P.squash),6.0*P.squash
  D.oval(bx,by,rx,ry)
  D.line(bx-rx,by,bx-rx-4,by-P.arm_l*5,0.8); D.line(bx+rx,by,bx+rx+4,by-P.arm_r*5,0.8)
  local ex=bx+(P.facing>=0 and 1 or -1)
  if P.face==4 or P.face==7 then D.span(by-1,ex-3,ex-1,"0"); D.span(by-1,ex+1,ex+3,"0")
  else D.rect(ex-3,by-2,ex-2,by,"0"); D.rect(ex+2,by-2,ex+3,by,"0") end
  D.span(by+2,ex-2,ex+2,"0")
end
local function draw_into(g,opts) opts=opts or {}; local ground=opts.ground or (#g-6)
  D.load(g); draw_rig({cols=opts.cols or #g[1],ground=ground,no_floor=opts.no_floor,no_props=opts.no_props}); R.draw_prop(ground); D.store(g); return g end
local function draw(opts) opts=opts or {}; local cols,scale,x0,y0=opts.cols or 100,opts.scale or 4,opts.x or 0,opts.y or 24
  local rows=opts.rows or math.min(60,(hub.height-y0-20)//scale); local ground=opts.ground or (rows-6)
  D.begin(cols,rows); draw_rig({cols=cols,ground=ground,no_floor=opts.no_floor,no_props=opts.no_props}); R.draw_prop(ground)
  return {type="grid",x=x0,y=y0,cols=cols,rows=rows,scale=scale,cells=D.cells()} end
return {name="My Companion",interval=100,step=step,draw=draw,draw_into=draw_into,draw_rig=draw_rig,
  set_mood=function(m,t) R.set_mood(m,t) end, anchor=function() return {x=math.floor(P.x+0.5)} end,
  caption=function() return R.caption("Hello from hub.rig!") end,
  render=function(e) step(e); return {draw(),{text="MY COMPANION",x=8,y=2},{text=R.caption("Hello from hub.rig!"),x=120,y=2,width=hub.width-128,align="right"}} end}
`;
function updateCompBytes(){const n=new TextEncoder().encode($('comp-source').value).length;const el=$('comp-bytes');el.textContent=`${n.toLocaleString()} / 32,768 B`;el.classList.toggle('error',n>32768)}
$('comp-source').addEventListener('input',()=>{compDirty=true;updateCompBytes()});
$('comp-id').addEventListener('input',()=>{compDirty=true});
$('comp-source').addEventListener('keydown',event=>{if(event.key==='Tab'){event.preventDefault();const i=event.target;i.setRangeText('  ',i.selectionStart,i.selectionEnd,'end');compDirty=true}});

function initCompLua(){if(compLua)return compLua;const {lua,lauxlib,lualib,to_luastring,to_jsstring}=window.fengari;const L=lauxlib.luaL_newstate();lualib.luaL_openlibs(L);const buf=to_luastring(COMP_GLUE);lauxlib.luaL_loadbufferx(L,buf,buf.length,to_luastring('g'),null);lua.lua_pcall(L,0,0,0);
  const cv=$('comp-canvas'), ctx=cv.getContext('2d'), FONTS=[14,18,24,40]; ctx.setTransform(2,0,0,2,0,0);
  const call=(fn,args)=>{lua.lua_getglobal(L,to_luastring(fn));for(const a of args){if(typeof a==='number')lua.lua_pushnumber(L,a);else lua.lua_pushstring(L,to_luastring(String(a)))}return lua.lua_pcall(L,args.length,0,0)===lua.LUA_OK};
  const err=()=>{lua.lua_getglobal(L,to_luastring('ERR'));const e=lua.lua_isnil(L,-1)?null:to_jsstring(lua.lua_tostring(L,-1));lua.lua_pop(L,1);return e};
  const fnum=k=>{lua.lua_getfield(L,-1,to_luastring(k));const v=lua.lua_isnumber(L,-1)?lua.lua_tonumber(L,-1):null;lua.lua_pop(L,1);return v};
  const fstr=k=>{lua.lua_getfield(L,-1,to_luastring(k));const v=lua.lua_isstring(L,-1)?to_jsstring(lua.lua_tostring(L,-1)):null;lua.lua_pop(L,1);return v};
  const tick=()=>{const now=new Date(),p=n=>String(n).padStart(2,'0');call('SET_CLK',[now.getUTCFullYear(),now.getUTCMonth()+1,now.getUTCDate(),now.getUTCHours(),now.getUTCMinutes(),now.getUTCSeconds(),`${p(now.getUTCHours())}:${p(now.getUTCMinutes())}:${p(now.getUTCSeconds())}`,`${now.getUTCFullYear()}-${p(now.getUTCMonth()+1)}-${p(now.getUTCDate())}`]);call('TICK',[]);
    const e=err();if(e){stopPreview();$('comp-preview-status').textContent='Lua error: '+e;return}
    lua.lua_getglobal(L,to_luastring('RES'));if(!lua.lua_istable(L,-1)){lua.lua_pop(L,1);return}
    ctx.fillStyle='#fff';ctx.fillRect(0,0,400,272);const n=Math.min(lua.lua_rawlen(L,-1),80);
    for(let i=1;i<=n;i++){lua.lua_rawgeti(L,-1,i);if(lua.lua_istable(L,-1)){const ty=fstr('type')||'label',x=fnum('x')||0,y=fnum('y')||0;
      if(ty==='grid'){const sc=fnum('scale')||4,c=fnum('cols')||0,r=fnum('rows')||0,cells=fstr('cells');if(cells&&c&&r){ctx.fillStyle='#000';for(let j=0;j<Math.min(c*r,cells.length);j++)if(cells.charCodeAt(j)===49)ctx.fillRect(x+(j%c)*sc,y+Math.floor(j/c)*sc,sc,sc)}}
      else if(ty==='rect'){ctx.fillStyle=fnum('inverse')?'#fff':'#000';ctx.fillRect(x,y,fnum('width')||1,fnum('height')||1)}
      else if(ty==='label'){const txt=fstr('text');if(txt!=null){const fs=FONTS[Math.max(1,Math.min(4,fnum('scale')||1))-1],w=fnum('width')??400,al=fstr('align')||'left';ctx.font=(fs>=40?'700 ':'')+fs+'px system-ui,sans-serif';ctx.textAlign=al;ctx.fillStyle=fnum('inverse')?'#fff':'#000';ctx.fillText(txt,x+(al==='center'?w/2:al==='right'?w:0),y+fs*.86);ctx.textAlign='left'}}
    }lua.lua_pop(L,1)}lua.lua_pop(L,1)};
  compLua={call,tick,err};return compLua}

let liveMatchCache=null, liveWxCache=null;
async function ensureCardModules(names){
  for(const n of ['dashboard','ai']){if(!cardCache.has(n))cardCache.set(n,await api(`/api/lib/${encodeURIComponent(n)}.lua`))}
  for(const n of names){if(!cardCache.has(n))cardCache.set(n,await api(`/api/library/${encodeURIComponent(n)}.lua`))}
}
async function fetchLiveWeatherRaw(){try{
  const lat=encodeURIComponent($('prof-lat').value.trim()||'48.137'),lon=encodeURIComponent($('prof-lon').value.trim()||'11.575');
  const r=await fetch(`https://api.open-meteo.com/v1/forecast?latitude=${lat}&longitude=${lon}&current=temperature_2m,weather_code,is_day&hourly=temperature_2m,weather_code&forecast_days=1&timezone=auto`);
  if(r.ok)liveWxCache=await r.text();return liveWxCache}catch{return liveWxCache}}
async function fetchLiveMatchRaw(){try{
  const r1=await fetch('https://api.openligadb.de/getmatchdata/bl1');if(!r1.ok)return liveMatchCache;
  const t1=await r1.text();let raw=t1;
  try{const d1=JSON.parse(t1);if(d1?.[0]?.leagueSeason&&d1?.[0]?.group?.groupOrderID){
    const r2=await fetch(`https://api.openligadb.de/getmatchdata/bl1/${d1[0].leagueSeason}/${d1[0].group.groupOrderID}`);
    if(r2.ok)raw=await r2.text()}}catch{}
  liveMatchCache=raw;return liveMatchCache}catch{return liveMatchCache}}
async function fetchLiveTransitRaw(){try{
  const r=await fetch(`https://www.mvg.de/api/bgw-pt/v3/departures?globalId=${encodeURIComponent(hubCfg.stop_id||'de:09162:8')}&limit=10&transportTypes=BUS,SBAHN,UBAHN,TRAM`);
  return r.ok?await r.text():null}catch{return null}}

async function startPreview(overrideSrc){const id=++compLoadId;stopPreview();renderPresets();const name=$('comp-id').value.trim()||compState.active;
  if(!name){$('comp-preview-status').textContent='No companions installed in /data/avatars/.';return}
  let src=overrideSrc;
  try{if(src==null){if(!compCache.has(name))compCache.set(name,await api(`/api/avatars/${encodeURIComponent(name)}.lua`));src=compCache.get(name);if(id!==compLoadId)return;$('comp-id').value=name;$('comp-source').value=src;compDirty=false;updateCompBytes()}}
  catch(e){if(id===compLoadId)$('comp-preview-status').textContent='Load error: '+e.message;return}
  const bytes=new TextEncoder().encode(src).length;
  $('comp-preview-status').textContent='Loading live preview…';
  if(!await ensureFengari()){if(id===compLoadId)$('comp-preview-status').textContent=`${fmtPet(name)} (${bytes} B) · Browser preview needs internet, device works offline.`;return}
  try{const vm=initCompLua();
    if(!rigSrc){rigSrc=await api('/api/lib/rig.lua');if(id!==compLoadId)return}
    vm.call('SET_RIG',[rigSrc]);
    vm.call('REG',[name,src]);vm.call('SET_ACT',[name]);
    const scene=$('comp-scene').value;
    let bootSrc=src, warmed=0;
    if(scene!=='standalone'){
      const needed=scene==='dashboard'?enabledCardIds().filter(k=>templates.some(t=>t.file===k+'.lua')):[scene];
      if(!needed.length&&templates.length)needed.push(templates[0].file.replace(/\.lua$/i,''));
      await ensureCardModules(needed);if(id!==compLoadId)return;
      for(const mod of [...needed,'dashboard','ai'])vm.call('REG_CARD',[mod,cardCache.get(mod)]);
      vm.call('SET_CFG',[Number($('prof-focus').value)||25,Number($('prof-hydr').value)||45,$('prof-stop').value.trim()||hubCfg.stop_name||'DONNERSBERGERBR.',hubCfg.stop_id||'de:09162:8',$('prof-city').value.trim()||'Munich',$('prof-tz').value||'CET',Number($('prof-team').value)||87,needed.join(','),scene==='dashboard'?30:0]);
      const st=readStandbyForm();
      vm.call('SET_STANDBY_CFG',[st.standby_app,st.standby_idle_min,st.standby_update_sec,st.standby_wifi_off,st.standby_avatar,st.standby_clock,st.standby_battery]);
      vm.call('CLEAR_FEEDS',[]);
      if(needed.includes('desk')){const lw=await fetchLiveWeatherRaw();if(id!==compLoadId)return;if(lw){vm.call('SET_FEED',['open-meteo.com',lw]);warmed+=2}}
      if(needed.includes('bundesliga')){const lm=await fetchLiveMatchRaw();if(id!==compLoadId)return;if(lm){vm.call('SET_FEED',['openligadb.de',lm]);warmed+=2}}
      if(needed.includes('transit')){const lt=await fetchLiveTransitRaw();if(id!==compLoadId)return;if(lt){vm.call('SET_FEED',['mvg.de',lt]);warmed+=2}}
      bootSrc=scene==='dashboard'?'return hub.module.load("dashboard").app()':cardCache.get(scene);
    }
    vm.call('BOOT',[bootSrc]);
    const e=vm.err();if(e){$('comp-preview-status').textContent='Lua error: '+e;return}
    if(scene==='standalone')vm.call('SET_MOOD',[compState.calm?'calm':compPreset]);
    else if(scene==='dashboard'&&compPreset&&compPreset!=='select'&&compPreset!=='pet')vm.call('SET_MOOD',[compPreset]);
    for(let k=0;k<warmed;k++)vm.tick();
    vm.tick();
    if(!vm.err()){$('comp-preview-status').textContent=`Previewing ${fmtPet(name)} · 400×272 e-paper`;
      if(!compPaused)compTimer=setInterval(()=>vm.tick(),100)}}catch(e){if(id===compLoadId)$('comp-preview-status').textContent='Preview error: '+e.message}}

async function openHub(){try{await loadConfig();compState=JSON.parse(await api('/api/avatars'));renderCompList();if(compState.active){$('comp-id').value=compState.active;await loadMemory(compState.active);await startPreview()}}catch(e){compMsg(e.message,true)}}
async function selectCompanion(name){if(compDirty&&!confirm('Discard unsaved companion edits in Studio?'))return;if(memDirty&&!confirm('Discard unsaved memory.md edits?'))return;try{compState=JSON.parse(await api('/api/avatars',{method:'PUT',body:`active=${encodeURIComponent(name)}`}));renderCompList();$('comp-id').value=name;compMsg(`Active companion set to ${fmtPet(name)}.`);await loadMemory(name);await startPreview()}catch(e){compMsg(e.message,true)}}
async function saveCompanion(run=false){const id=$('comp-id').value.trim();if(!/^[A-Za-z0-9_-]{1,31}$/.test(id))return compMsg('Use a companion ID with 1–31 letters, digits, _ or -.',true);
  const src=$('comp-source').value;const bytes=new TextEncoder().encode(src).length;if(bytes>32768)return compMsg(`Companion is ${bytes} bytes (max 32768).`,true);
  try{await api(`/api/avatars/${encodeURIComponent(id)}.lua`,{method:'PUT',body:src});compCache.set(id,src);compDirty=false;
    compState=JSON.parse(await api('/api/avatars',{method:'PUT',body:`active=${encodeURIComponent(id)}`}));renderCompList();
    if(run)await api('/api/run/home',{method:'POST'});
    compMsg(run?`Saved ${id}.lua and running Living Home.`:`Saved ${id}.lua on your hub.`);await startPreview(src)}catch(e){compMsg(e.message,true)}}
let selectedCard='', selectedCardDir='library', cardDirty=false;
function cardMsg(t,err=false){$('card-msg').textContent=t;$('card-msg').classList.toggle('error',err)}
function updateCardBytes(){const n=new TextEncoder().encode($('card-source').value).length;const el=$('card-bytes');el.textContent=`${n.toLocaleString()} / 32,768 B`;el.classList.toggle('error',n>32768)}
$('card-source').addEventListener('input',()=>{cardDirty=true;updateCardBytes()});
$('card-id').addEventListener('input',()=>{cardDirty=true});
$('card-dir').addEventListener('change',()=>{cardDirty=true});
$('card-source').addEventListener('keydown',e=>{if(e.key==='Tab'){e.preventDefault();const i=e.target;i.setRangeText('  ',i.selectionStart,i.selectionEnd,'end');cardDirty=true}});
async function refreshCards(){
  try{
    const [appItems, libFiles]=await Promise.all([api('/api/library').then(JSON.parse), api('/api/lib').then(JSON.parse)]);
    const items=[
      ...appItems.map(x=>({dir:'library', id:x.file.replace(/\.lua$/i,''), label:x.name, sub:'apps/'+x.file})).sort((a,b)=>a.id.localeCompare(b.id)),
      ...libFiles.map(f=>({dir:'lib', id:f.replace(/\.lua$/i,''), label:fmtPet(f.replace(/\.lua$/i,'')), sub:'lib/'+f})).sort((a,b)=>a.id.localeCompare(b.id)),
    ];
    const lib=$('card-library');lib.replaceChildren();
    for(const it of items){
      const b=document.createElement('button');b.classList.toggle('active',it.id===selectedCard&&it.dir===selectedCardDir);b.textContent=it.label;
      const s=document.createElement('small');s.textContent=it.sub;b.append(s);
      b.onclick=()=>selectCard(it.dir,it.id);lib.append(b);
    }
    if(!selectedCard&&items.length){const def=items.find(x=>x.id==='desk')||items[0];await selectCard(def.dir,def.id)}
  }catch(e){cardMsg(e.message,true)}
}
async function selectCard(dir,id){
  if(cardDirty&&!confirm('Discard unsaved script edits?'))return;
  try{
    const src=await api(`/api/${dir}/${encodeURIComponent(id)}.lua`);
    selectedCard=id;selectedCardDir=dir;$('card-dir').value=dir;$('card-id').value=id;$('card-source').value=src;
    cardCache.set(id,src);if(dir==='lib'&&id==='rig')rigSrc=src;
    cardDirty=false;updateCardBytes();cardMsg(`Loaded ${dir==='lib'?'lib':'apps'}/${id}.lua.`);
    const key=(dir==='lib'?'lib/':'apps/')+id+'.lua';
    for(const b of $('card-library').children)b.classList.toggle('active',b.querySelector('small')?.textContent===key);
  }catch(e){cardMsg(e.message,true)}
}
async function saveCard(run=false){
  const dir=$('card-dir').value==='lib'?'lib':'library';
  const id=$('card-id').value.trim();if(!/^[A-Za-z0-9_-]{1,31}$/.test(id))return cardMsg('Use a file ID with 1–31 letters, digits, _ or -.',true);
  const src=$('card-source').value;const bytes=new TextEncoder().encode(src).length;if(bytes>32768)return cardMsg(`Script is ${bytes} bytes (max 32768).`,true);
  try{
    await api(`/api/${dir}/${encodeURIComponent(id)}.lua`,{method:'PUT',body:src});
    selectedCard=id;selectedCardDir=dir;cardCache.set(id,src);if(dir==='lib'&&id==='rig')rigSrc=src;cardDirty=false;
    await refreshCards();if(dir==='library')await loadTemplates();
    if(run)await api('/api/run/home',{method:'POST'});
    cardMsg(run?`Saved ${id}.lua and running Living Home.`:`Saved ${id}.lua on your hub.`);
  }catch(e){cardMsg(e.message,true)}
}
$('card-new').onclick=()=>{if(cardDirty&&!confirm('Discard unsaved script edits?'))return;$('card-dir').value='library';$('card-id').value='my_card';$('card-source').value=CARD_STARTER;cardDirty=true;updateCardBytes();cardMsg('New card starter ready. Edit, click Save script, then enable it in My Hub.')};
$('card-save').onclick=()=>saveCard(false);
$('card-save-run').onclick=()=>saveCard(true);
$('card-preview-btn').onclick=()=>{
  const dir=$('card-dir').value, id=$('card-id').value.trim(), src=$('card-source').value;
  if(id){cardCache.set(id,src);if(dir==='lib'&&id==='rig')rigSrc=src}
  switchTab('hub');
};
$('card-download').onclick=()=>{const id=$('card-id').value.trim()||'script';const url=URL.createObjectURL(new Blob([$('card-source').value],{type:'text/plain'}));const a=document.createElement('a');a.href=url;a.download=`${id}.lua`;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000)};
$('card-delete').onclick=async()=>{
  const dir=$('card-dir').value==='lib'?'lib':'library', id=$('card-id').value.trim();
  if(!id||!confirm(`Delete ${dir==='lib'?'lib':'apps'}/${id}.lua from your hub?`))return;
  try{
    await api(`/api/${dir}/${encodeURIComponent(id)}.lua`,{method:'DELETE'});
    cardCache.delete(id);if(dir==='lib'&&id==='rig')rigSrc=null;selectedCard='';cardDirty=false;
    await refreshCards();if(dir==='library')await loadTemplates();
    cardMsg(`Deleted ${id}.lua.`);
  }catch(e){cardMsg(e.message,true)}
};

$('comp-new').onclick=()=>{if(compDirty&&!confirm('Discard unsaved companion edits?'))return;$('comp-id').value='my_pet';$('comp-source').value=COMP_STARTER;compDirty=true;updateCompBytes();compMsg('New companion template ready. Edit and click Save companion.')};
$('comp-preview-btn').onclick=()=>{switchTab('hub');startPreview($('comp-source').value)};
$('comp-save').onclick=()=>saveCompanion(false);
$('comp-save-run').onclick=()=>saveCompanion(true);
$('comp-download').onclick=()=>{const id=$('comp-id').value.trim()||'companion';const url=URL.createObjectURL(new Blob([$('comp-source').value],{type:'text/plain'}));const a=document.createElement('a');a.href=url;a.download=`${id}.lua`;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000)};
$('comp-delete').onclick=async()=>{const id=$('comp-id').value.trim();if(!id||!confirm(`Delete companion ${id}.lua from your hub?`))return;try{await api(`/api/avatars/${encodeURIComponent(id)}.lua`,{method:'DELETE'});compCache.delete(id);compDirty=false;compState=JSON.parse(await api('/api/avatars'));renderCompList();$('comp-id').value=compState.active||'';compMsg(`Deleted ${id}.lua.`);await startPreview()}catch(e){compMsg(e.message,true)}};
$('comp-calm').onclick=async()=>{try{compState=JSON.parse(await api('/api/avatars',{method:'PUT',body:`calm=${compState.calm?0:1}`}));renderCompList();compMsg(compState.calm?'Switched to Calm mode.':'Switched to Lively mode.');if(compLua){compLua.call('SET_MOOD',[compState.calm?'calm':'lively']);compLua.tick()}}catch(e){compMsg(e.message,true)}};
$('comp-run').onclick=async()=>{try{await api('/api/run/companions',{method:'POST'});compMsg('Running Solo Companion on device. Left/Right switches buddy, Select toggles Calm/Lively, hold L+R for menu.')}catch(e){compMsg(e.message,true)}};
$('comp-scene').onchange=()=>startPreview($('comp-source').value||undefined);
$('comp-pause').onclick=()=>{compPaused=!compPaused;$('comp-pause').textContent=compPaused?'Play':'Pause';if(compPaused)stopPreview();else if(compLua)compTimer=setInterval(()=>compLua.tick(),100)};
$('comp-step').onclick=()=>{compPaused=true;$('comp-pause').textContent='Play';stopPreview();if(compLua)compLua.tick()};
$('comp-restart').onclick=()=>{compPaused=false;$('comp-pause').textContent='Pause';startPreview($('comp-source').value||undefined)};

(async()=>{try{
  const device=JSON.parse(await api('/api/device'));
  firmwareAvailable=!!device.firmware;$('firmware-controls').hidden=!firmwareAvailable;
  if(firmwareAvailable)await refreshFirmware();else $('firmware-state').textContent='Firmware upload requires the ESP32 MCUboot build.';
  wifiAvailable=!!device.wifi;
  if(wifiAvailable){await refreshWifi();if(location.hash==='#settings')await openWifiSettings()}
  else $('wifi-state').textContent='Wi-Fi settings are unavailable in the simulator.';
  await loadTemplates();await refresh();await select(apps.find(app=>app.used)?.id??0);
  if(location.hash==='#settings')switchTab('settings');
  else if(location.hash==='#studio'||location.hash==='#apps')switchTab('studio');
  else await openHub();
}catch(error){compMsg('Cannot reach Desk Hub: '+error.message,true);message('Cannot reach Desk Hub: '+error.message,true)}})();
