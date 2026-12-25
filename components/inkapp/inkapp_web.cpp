// Files over Wi-Fi: http://<device>/files - upload books, photos, and apps from phone or computer
// to the Sticky's SD card, browse folders, delete. Apps as ZIP in /apps are installed automatically.
#include "inkapp.h"
#include "inkapp_sd.h"
#include "inkapp_web.h"
#include "inkapp_wifi.h"

#include <algorithm>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/json/json_util.h"

#if defined(USE_ESP32) && defined(USE_WEBSERVER)
#include "esphome/components/web_server_base/web_server_base.h"
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#ifdef USE_WIFI
#include <esp_wifi.h>
#endif
#define INK_WEB 1
#endif

namespace esphome {
namespace inkapp {

#ifdef INK_WEB
static const char *const TAG = "inkapp.web";

static const char PAGE[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Parchment OS · Files</title>
<style>
body{font:16px/1.45 system-ui,-apple-system,sans-serif;margin:0;background:#f4f4f2;color:#111}
header{background:#111;color:#fff;padding:14px 18px;display:flex;align-items:center;justify-content:space-between;gap:12px}
.mark{display:flex;align-items:center;gap:10px;font-weight:700;font-size:19px;letter-spacing:0.02em}
.badge{border:1px solid #fff;border-radius:7px;padding:2px 8px;font-size:12px;letter-spacing:0.08em}
.sub{font-size:13px;color:#d6d6d2;font-weight:400}
main{max-width:780px;margin:0 auto;padding:14px}
.card{background:#fff;border:2px solid #111;border-radius:12px;padding:14px;margin-bottom:14px}
.intro{margin:0 0 10px;font-size:14px;color:#333}
.path{font-weight:700;word-break:break-all}
.quick button,.row button,#drop button,.opts button{font:inherit;border:2px solid #111;background:#fff;border-radius:10px;padding:6px 12px;cursor:pointer}
.quick button{margin:4px 6px 4px 0}
button.solid{background:#111;color:#fff}
.opts{display:flex;flex-wrap:wrap;gap:14px;align-items:center;margin-top:12px;padding:10px 12px;background:#fafaf8;border:1px solid #bbb;border-radius:10px;font-size:14px}
.opts label{display:inline-flex;align-items:center;gap:6px;cursor:pointer}
.opts select{font:inherit;font-size:13px;padding:4px 8px;border:1px solid #111;border-radius:7px;background:#fff}
#prevBox{display:none;margin-top:12px;padding-top:12px;border-top:1px solid #ddd}
#prevBox.on{display:block}
#prevCanvas{max-width:100%;height:auto;border:1px solid #111;border-radius:8px;display:block;margin-top:8px}
.row{display:flex;align-items:center;gap:10px;padding:8px 2px;border-bottom:1px solid #ddd}
.row:last-child{border-bottom:0}.row .n{flex:1;word-break:break-all;cursor:default}.row .n.d{cursor:pointer;font-weight:600}
#todo .td{display:flex;align-items:center;gap:10px;padding:7px 2px;border-bottom:1px solid #ddd}
#todo .td input{width:22px;height:22px}
#todo .td span{flex:1;word-break:break-word}
#todo .td.done span{text-decoration:line-through;color:#777}
#todo .td button{font:inherit;border:2px solid #111;background:#fff;border-radius:10px;padding:2px 10px;cursor:pointer}
#todoNew{display:flex;gap:8px;margin-top:10px}
#todoNew input{flex:1;font:inherit;padding:7px 10px;border:2px solid #111;border-radius:10px}
#todoNew button,#todoBtns button{font:inherit;border:2px solid #111;background:#111;color:#fff;border-radius:10px;padding:6px 14px;cursor:pointer}
#todoBtns{margin-top:10px;display:flex;gap:8px;flex-wrap:wrap}#todoBtns button{background:#fff;color:#111}
.row .sz{color:#666;font-size:14px;white-space:nowrap}
.acts{display:flex;gap:6px}.acts button,.acts .btn{min-width:38px;text-align:center;text-decoration:none;color:#111;border:2px solid #111;background:#fff;border-radius:10px;padding:6px 10px;font:inherit}
#drop{border:2px dashed #111;border-radius:12px;padding:22px;text-align:center}
#drop.on{background:#e8e8e2}
#log div{padding:4px 0;font-size:15px}.err{color:#b00}
progress{width:100%;height:14px}
.card input[type=text],.card input[type=password],.card select{font:inherit;padding:6px 10px;border:2px solid #111;border-radius:10px;background:#fff;box-sizing:border-box}
.ai-grid{display:grid;grid-template-columns:150px 1fr auto;gap:8px;align-items:center;margin-top:8px}
.ai-grid input{width:100%}
.ai-grid button{font:inherit;font-size:13px;border:2px solid #111;background:#fff;border-radius:8px;padding:5px 10px;cursor:pointer}
@media(max-width:600px){.ai-grid{grid-template-columns:1fr}}
.ai-models{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:8px;margin-top:10px}
.ai-models label{display:flex;flex-direction:column;gap:3px;font-size:13px;color:#333}
.ai-models input{width:100%;font-size:14px}
.badge-ok{display:inline-block;padding:1px 7px;border:1px solid #111;border-radius:6px;background:#111;color:#fff;font-size:12px}
.badge-no{display:inline-block;padding:1px 7px;border:1px solid #999;border-radius:6px;color:#666;font-size:12px}
#aiSave{margin-top:10px;font:inherit;border:2px solid #111;background:#111;color:#fff;border-radius:10px;padding:7px 16px;cursor:pointer}
small{color:#555}
</style></head><body>
<header>
  <div class="mark"><span class="badge">PARCHMENT OS</span><span>Files on the SD card</span></div>
  <span class="sub">reTerminal Sticky</span>
</header>
<main>
<div class="card">
  <p class="intro">Manage <code>dashboard.json</code>, books, photos, and apps right on the SD card. Large photos are scaled down to fit the e-ink display before upload.</p>
  <div class="path" id="path">/</div><small id="status"></small>
  <div class="quick">
    <button onclick="go('/')">Card</button>
    <button onclick="go('/books')">Books</button>
    <button onclick="go('/photos')">Photos</button>
    <button onclick="go('/notes')">Notes</button>
    <button onclick="go('/apps')">Apps</button>
    <button onclick="newFolder()">+ Folder</button>
  </div>
</div>
<div class="card">
  <div id="drop">
    <b>Drop files here</b> <span>or</span> <button class="solid" onclick="document.getElementById('fileInput').click()">Choose files</button>
    <input type="file" id="fileInput" multiple hidden>
    <div><small>go into the folder above · EPUB, TXT, photos, Lua apps as ZIP (installed right away in &ldquo;Apps&rdquo;)</small></div>
  </div>
  <div class="opts">
    <label><input type="checkbox" id="resChk" checked onchange="preview()"> <span>Scale photos down automatically</span></label>
    <label><span>Max.:</span> <select id="resDim" onchange="preview()">
      <option value="800x480">800 × 480 (landscape)</option>
      <option value="480x800">480 × 800 (portrait)</option>
      <option value="800x800">800 × 800</option>
    </select></label>
    <label><input type="checkbox" id="resHq" onchange="preview()"> <span>Boost contrast</span></label>
  </div>
  <div id="prevBox">
    <small id="prevInfo"></small>
    <canvas id="prevCanvas"></canvas>
  </div>
  <progress id="prog" value="0" max="1" hidden></progress>
  <div id="log"></div>
</div>
<div class="card" id="todo"><b>To-do list</b> <small id="todoStatus"></small>
  <div id="todoList"></div>
  <div id="todoNew"><input id="todoInput" placeholder="New item …" maxlength="300"><button onclick="addTodo()">Add</button></div>
  <div id="todoBtns"><button onclick="cleanTodos()">Remove done</button></div>
</div>
<div class="card" id="aiCard">
  <b>Voice Notes AI Settings</b> <small id="aiStatus"></small>
  <p class="intro" style="margin-top:4px">API keys are stored only in this device&rsquo;s NVS flash and are never returned to the browser. Claude&rsquo;s Messages API does not accept raw audio, so Claude mode transcribes first using your saved OpenAI or Gemini key, then summarizes with Claude.</p>
  <div style="display:flex;gap:10px;align-items:center;flex-wrap:wrap">
    <label for="aiProv"><b>Provider:</b></label>
    <select id="aiProv">
      <option value="openai">OpenAI (STT + Summary)</option>
      <option value="gemini">Gemini (Single Audio Call)</option>
      <option value="claude">Claude (Summary + OpenAI/Gemini STT)</option>
    </select>
  </div>
  <div class="ai-grid">
    <span>OpenAI Key <span id="aiOkOpenai" class="badge-no">missing</span></span>
    <input type="password" id="aiKeyOpenai" placeholder="sk-… (leave blank to keep)" autocomplete="off">
    <button onclick="clearAiKey('openai')">Clear</button>
    <span>Gemini Key <span id="aiOkGemini" class="badge-no">missing</span></span>
    <input type="password" id="aiKeyGemini" placeholder="AIza… (leave blank to keep)" autocomplete="off">
    <button onclick="clearAiKey('gemini')">Clear</button>
    <span>Claude Key <span id="aiOkClaude" class="badge-no">missing</span></span>
    <input type="password" id="aiKeyClaude" placeholder="sk-ant-… (leave blank to keep)" autocomplete="off">
    <button onclick="clearAiKey('claude')">Clear</button>
  </div>
  <div class="ai-models">
    <label>OpenAI STT Model <input type="text" id="aiModOpenaiStt" list="dlOpenaiStt" placeholder="gpt-transcribe"></label>
    <label>OpenAI Summary Model <input type="text" id="aiModOpenai" list="dlOpenai" placeholder="gpt-5.6-luna"></label>
    <label>Gemini Model <input type="text" id="aiModGemini" list="dlGemini" placeholder="gemini-helium"></label>
    <label>Claude Model <input type="text" id="aiModClaude" list="dlClaude" placeholder="claude-sonnet-5-6"></label>
  </div>
  <datalist id="dlOpenaiStt">
    <option value="gpt-transcribe">
    <option value="gpt-live-transcribe">
    <option value="gpt-4o-transcribe">
    <option value="whisper-1">
  </datalist>
  <datalist id="dlOpenai">
    <option value="gpt-5.6-luna">
    <option value="gpt-5.6-terra">
    <option value="gpt-5.6-sol">
    <option value="gpt-5.4-mini">
    <option value="gpt-5-mini">
    <option value="gpt-4o-mini">
  </datalist>
  <datalist id="dlGemini">
    <option value="gemini-helium">
    <option value="gemini-4-hydrogen">
    <option value="gemini-4-neon">
    <option value="gemini-4-carbon">
    <option value="gemini-4-argon">
    <option value="gemini-3.5-transcribe">
  </datalist>
  <datalist id="dlClaude">
    <option value="claude-sonnet-5-6">
    <option value="claude-opus-5-6">
    <option value="claude-sonnet-5-5">
    <option value="claude-haiku-5-5">
    <option value="claude-sonnet-4-5">
  </datalist>
  <button id="aiSave" onclick="saveAi()">Save AI Settings</button>
</div>
<div class="card" id="calCard">
  <b>Calendar Feeds (Google &amp; iOS / iCloud)</b> <small id="calStatus"></small>
  <p class="intro" style="margin-top:4px">Paste your private <code>.ics</code> links here (stored strictly in device NVS flash, never returned to the browser). <code>webcal://</code> links from iPhone/iCloud are converted to <code>https://</code> automatically. <a href="/calendar"><b>Open dedicated phone setup &rarr;</b></a></p>
  <div class="ai-grid">
    <span>Google Calendar <span id="calOkGoogle" class="badge-no">missing</span></span>
    <input type="password" id="calUrlGoogle" placeholder="https://calendar.google.com/.../basic.ics" autocomplete="off">
    <button onclick="clearCal('google')">Clear</button>
    <span>iOS / iCloud <span id="calOkIcloud" class="badge-no">missing</span></span>
    <input type="password" id="calUrlIcloud" placeholder="webcal://p01-caldav.icloud.com/..." autocomplete="off">
    <button onclick="clearCal('icloud')">Clear</button>
  </div>
  <button id="calSave" onclick="saveCal()">Save Calendar Links</button>
</div>
<div class="card" id="list">…</div>
</main>
<script>
let dir='/';const $=i=>document.getElementById(i);
function fmtSize(b){return b>1048576?(b/1048576).toFixed(1)+' MB':b>1024?Math.round(b/1024)+' KB':b+' B'}
function log(t,isErr){const d=document.createElement('div');d.textContent=t;if(isErr)d.className='err';$('log').prepend(d)}
function pathJoin(a,b){return (a.endsWith('/')?a:a+'/')+b}
function isImage(f){return f&&((f.type&&f.type.startsWith('image/'))||/\.(jpe?g|png|webp|bmp)$/i.test(f.name))}

function resizeImage(f){
  return new Promise(res=>{
    if(!isImage(f)||!$('resChk').checked)return res(f);
    const [mw,mh]=$('resDim').value.split('x').map(Number);
    const hq=$('resHq').checked;
    const r=new FileReader();
    r.onload=ev=>{
      const img=new Image();
      img.onload=()=>{
        const s=Math.min(1,(mw||800)/img.width,(mh||480)/img.height);
        const tw=Math.max(1,Math.round(img.width*s));
        const th=Math.max(1,Math.round(img.height*s));
        const c=$('prevCanvas');c.width=tw;c.height=th;
        const ctx=c.getContext('2d');
        ctx.fillStyle='#ffffff';ctx.fillRect(0,0,tw,th);
        ctx.drawImage(img,0,0,tw,th);
        if(hq){
          const id=ctx.getImageData(0,0,tw,th),d=id.data;
          for(let i=0;i<d.length;i+=4){
            const lum=0.299*d[i]+0.587*d[i+1]+0.114*d[i+2];
            const v=Math.max(0,Math.min(255,(lum-128)*1.3+128));
            d[i]=d[i+1]=d[i+2]=v;
          }
          ctx.putImageData(id,0,0);
        }
        c.toBlob(b=>{
          const out=b||f;
          $('prevBox').classList.add('on');
          $('prevInfo').textContent=f.name+': '+img.width+'×'+img.height+' ('+fmtSize(f.size)+') → '+tw+'×'+th+' ('+fmtSize(out.size)+')';
          res(out);
        },'image/jpeg',0.85);
      };
      img.src=ev.target.result;
    };
    r.readAsDataURL(f);
  });
}

async function preview(){
  const files=$('fileInput').files;
  if(!files||!files.length){$('prevBox').classList.remove('on');return}
  for(const f of files){if(isImage(f)){await resizeImage(f);break}}
}

async function api(action,p,body){const r=await fetch('/files/api/'+action+'?path='+encodeURIComponent(p),{method:body===undefined&&action==='list'?'GET':'POST',body:body,headers:{'Content-Type':'application/octet-stream'}});let j;try{j=await r.json()}catch(e){j={ok:false,msg:'HTTP '+r.status}}return j}
async function go(d){dir=d;$('path').textContent=d;$('list').textContent='loading …';const j=await api('list',d);
 if(!j.ok){$('list').textContent=j.msg||'Error';return}
 $('status').textContent='Card: '+j.status;const L=$('list');L.innerHTML='';
 if(d!=='/'){const row=document.createElement('div');row.className='row';row.innerHTML='<span class="n d">‹ back</span>';row.onclick=()=>go(d.replace(/\/[^\/]+\/?$/,'')||'/');L.append(row)}
 if(!j.items.length){const row=document.createElement('div');row.className='row';row.innerHTML='<span class="n">empty</span>';L.append(row)}
 for(const e of j.items){const row=document.createElement('div');row.className='row';const n=document.createElement('span');n.className='n'+(e.d?' d':'');n.textContent=(e.d?'📁 ':'')+e.n;
  if(e.d)n.onclick=()=>go(pathJoin(d,e.n));const sz=document.createElement('span');sz.className='sz';sz.textContent=e.d?'':fmtSize(e.s);
  const p=pathJoin(d,e.n);const acts=document.createElement('span');acts.className='acts';
  if(!e.d&&/\.(txt|md|lua|json|log|csv|ini|ya?ml|xml|opf|ncx|css|js|x?html?|jpe?g|png|gif|bmp|pdf)$/i.test(e.n)){const v=document.createElement('a');v.textContent='👁';v.title='View';v.target='_blank';v.href='/files/api/view?path='+encodeURIComponent(p);v.className='btn';acts.append(v)}
  if(!e.d){const a=document.createElement('a');a.textContent='⇩';a.title='Download';a.href='/files/api/download?path='+encodeURIComponent(p);a.className='btn';acts.append(a)}
  const m=document.createElement('button');m.textContent='…';m.title='Rename, move, copy';m.onclick=()=>menu(e,p);acts.append(m);
  const b=document.createElement('button');b.textContent='✕';b.title='Delete';b.onclick=async()=>{if(!confirm('Delete "'+e.n+'"?'+(e.d?' The folder and everything in it will be deleted.':'')))return;const r=await api('delete',p,'');log((r.ok?'deleted: ':'Error: ')+e.n+(r.ok?'':' – '+r.msg),!r.ok);go(d)};acts.append(b);
  row.append(n,sz,acts);L.append(row)}}
async function apiTo(action,p,to){const r=await fetch('/files/api/'+action+'?path='+encodeURIComponent(p)+'&to='+encodeURIComponent(to),{method:'POST',body:'',headers:{'Content-Type':'application/octet-stream'}});let j;try{j=await r.json()}catch(x){j={ok:false,msg:'HTTP '+r.status}}return j}
async function menu(e,p){const choice=prompt('"'+e.n+'"\n1 = rename, 2 = move, 3 = copy','1');if(!choice)return;
 let to;if(choice==='1'){const n=prompt('New name',e.n);if(!n||n===e.n)return;to=pathJoin(dir,n)}
 else if(choice==='2'||choice==='3'){to=prompt('Target folder (e.g. /books)',dir);if(!to)return;to=pathJoin(to,e.n)}else return;
 const r=await apiTo(choice==='3'?'copy':'rename',p,to);log((r.ok?'✓ ':'✗ ')+e.n+': '+r.msg,!r.ok);go(dir)}
async function newFolder(){const n=prompt('Name of the new folder');if(!n)return;const r=await api('mkdir',pathJoin(dir,n),'');log(r.ok?'Folder created: '+n:'Error: '+r.msg,!r.ok);go(dir)}
function upload(f,dest){return new Promise(res=>{const x=new XMLHttpRequest();x.open('POST','/files/api/upload?path='+encodeURIComponent(dest));
 x.setRequestHeader('Content-Type','application/octet-stream');$('prog').hidden=false;
 x.upload.onprogress=e=>{if(e.lengthComputable){$('prog').max=e.total;$('prog').value=e.loaded}};
 x.upload.onload=()=>log('sent, Sticky is writing '+f.name+' to the card …');
 x.onload=()=>{let j;try{j=JSON.parse(x.responseText)}catch(e){j={ok:false,msg:'HTTP '+x.status}}res(j)};x.onerror=()=>res({ok:false,msg:'Connection lost'});x.send(f)})}
async function sendFiles(files){
  for(const raw of files){
    const f=await resizeImage(raw);
    const outName=isImage(raw)&&f!==raw?raw.name.replace(/\.(png|webp|bmp|jpe?g)$/i,'.jpg'):raw.name;
    const r=await upload(f,pathJoin(dir,outName));
    log((r.ok?'✓ ':'✗ ')+outName+': '+r.msg,!r.ok);
  }
  $('prog').hidden=true;go(dir);
}
$('fileInput').onchange=e=>{preview();sendFiles(e.target.files)};const D=$('drop');
D.ondragover=e=>{e.preventDefault();D.classList.add('on')};D.ondragleave=()=>D.classList.remove('on');
D.ondrop=e=>{e.preventDefault();D.classList.remove('on');sendFiles(e.dataTransfer.files)};
// ---------- To-do list: /notes/todos.txt, lines "[ ] Text" / "[x] Text"
let todos=[];const TP='/notes/todos.txt';
async function loadTodos(){try{const r=await fetch('/files/api/view?path='+encodeURIComponent(TP));
 const t=r.ok?await r.text():'';todos=t.split('\n').map(line=>line.replace('\r','')).filter(line=>line.trim()).map(line=>{const m=line.match(/^\s*\[([ xX])\]\s*(.*)$/);return m?{t:m[2].trim(),d:m[1]!==' '}:{t:line.trim(),d:false}}).filter(e=>e.t)}catch(e){todos=[]}renderTodos()}
function renderTodos(){const L=$('todoList');L.innerHTML='';if(!todos.length){L.textContent='No items yet.';return}
 todos.forEach((e,i)=>{const row=document.createElement('div');row.className='td'+(e.d?' done':'');const c=document.createElement('input');c.type='checkbox';c.checked=e.d;
  c.onchange=()=>{e.d=c.checked;saveTodos()};const s=document.createElement('span');s.textContent=e.t;const b=document.createElement('button');b.textContent='✕';b.title='Remove';
  b.onclick=()=>{todos.splice(i,1);saveTodos()};row.append(c,s,b);L.append(row)})}
async function saveTodos(){renderTodos();const body=todos.map(e=>(e.d?'[x] ':'[ ] ')+e.t).join('\n');
 const r=await fetch('/files/api/upload?path='+encodeURIComponent(TP),{method:'POST',body:body,headers:{'Content-Type':'application/octet-stream'}});
 let j;try{j=await r.json()}catch(x){j={ok:false,msg:'HTTP '+r.status}}$('todoStatus').textContent=j.ok?'saved – shows up on the Sticky (on the clock too, if pinned)':'Error: '+j.msg;if(j.ok&&dir==='/notes')go(dir)}
function addTodo(){const v=$('todoInput').value.replace(/[\r\n]+/g,' ').trim();if(!v)return;todos.unshift({t:v,d:false});$('todoInput').value='';saveTodos()}
function cleanTodos(){todos=todos.filter(e=>!e.d);saveTodos()}
$('todoInput').addEventListener('keydown',e=>{if(e.key==='Enter')addTodo()});
function setKeyBadge(id,ok){const el=$(id);el.textContent=ok?'saved':'missing';el.className=ok?'badge-ok':'badge-no'}
async function loadAi(){
  try{
    const r=await fetch('/files/api/ai');
    if(!r.ok)return;
    const j=await r.json();
    $('aiProv').value=j.provider||'openai';
    setKeyBadge('aiOkOpenai',!!j.openai_key);
    setKeyBadge('aiOkGemini',!!j.gemini_key);
    setKeyBadge('aiOkClaude',!!j.claude_key);
    $('aiModOpenaiStt').value=j.openai_stt_model||'gpt-transcribe';
    $('aiModOpenai').value=j.openai_model||'gpt-5.6-luna';
    $('aiModGemini').value=j.gemini_model||'gemini-helium';
    $('aiModClaude').value=j.claude_model||'claude-sonnet-5-6';
  }catch(e){}
}
async function saveAi(extra){
  const body=Object.assign({
    provider:$('aiProv').value,
    openai_key:$('aiKeyOpenai').value.trim(),
    gemini_key:$('aiKeyGemini').value.trim(),
    claude_key:$('aiKeyClaude').value.trim(),
    openai_stt_model:$('aiModOpenaiStt').value.trim(),
    openai_model:$('aiModOpenai').value.trim(),
    gemini_model:$('aiModGemini').value.trim(),
    claude_model:$('aiModClaude').value.trim()
  },extra||{});
  const r=await fetch('/files/api/ai',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  let j;try{j=await r.json()}catch(e){j={ok:false,msg:'HTTP '+r.status}}
  $('aiStatus').textContent=j.ok?'Saved':'Error: '+j.msg;
  if(j.ok){$('aiKeyOpenai').value='';$('aiKeyGemini').value='';$('aiKeyClaude').value='';loadAi()}
}
async function clearAiKey(which){
  if(!confirm('Remove saved '+which+' API key from this device?'))return;
  const x={};x['clear_'+which]=true;await saveAi(x);
}
async function loadCal(){
  try{
    const r=await fetch('/files/api/calendar');
    if(!r.ok)return;
    const j=await r.json();
    setKeyBadge('calOkGoogle',!!j.google_url);
    setKeyBadge('calOkIcloud',!!j.icloud_url);
  }catch(e){}
}
async function saveCal(extra){
  const body=Object.assign({
    google_url:$('calUrlGoogle').value.trim(),
    icloud_url:$('calUrlIcloud').value.trim()
  },extra||{});
  const r=await fetch('/files/api/calendar',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  let j;try{j=JSON.parse(await r.text())}catch(e){j={ok:false,msg:'HTTP '+r.status}}
  $('calStatus').textContent=j.ok?'Saved':'Error: '+j.msg;
  if(j.ok){$('calUrlGoogle').value='';$('calUrlIcloud').value='';loadCal()}
}
async function clearCal(which){
  if(!confirm('Remove saved '+which+' calendar URL from this device?'))return;
  const x={};x['clear_'+which]=true;await saveCal(x);
}
go('/');loadTodos();loadAi();loadCal();
</script></body></html>)HTML";

static const char CAL_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Parchment OS · Calendar Setup</title>
<style>
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#f7f7f5;color:#111;line-height:1.5}
header{background:#111;color:#fff;padding:16px 20px;display:flex;justify-content:space-between;align-items:center}
header .b{background:#fff;color:#111;padding:2px 8px;border-radius:6px;font-weight:800;font-size:12px;margin-right:8px}
main{max-width:560px;margin:18px auto;padding:0 14px 40px}
.card{background:#fff;border:2px solid #111;border-radius:14px;padding:18px;margin-bottom:14px}
h2{margin:0 0 8px;font-size:18px}
p.m{color:#444;font-size:14px;margin:4px 0 12px}
input{width:100%;padding:12px;border:2px solid #111;border-radius:10px;font-size:15px;margin-bottom:10px}
button{font:inherit;font-weight:700;padding:11px 16px;border-radius:10px;border:2px solid #111;background:#fff;color:#111;cursor:pointer}
button.p{background:#111;color:#fff;width:100%}
.row{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:8px 0;border-bottom:1px solid #e5e5e5}
.row:last-child{border-bottom:0}
.ok{background:#111;color:#fff;padding:2px 8px;border-radius:99px;font-size:12px;font-weight:700}
.no{border:1px solid #888;color:#666;padding:2px 8px;border-radius:99px;font-size:12px}
details{border:1px solid #ccc;border-radius:10px;padding:10px 12px;margin-top:10px;background:#fafaf8}
summary{font-weight:700;cursor:pointer}
ol{margin:8px 0 2px 18px;padding:0;font-size:14px}
li{margin-bottom:5px}
#msg{font-weight:700;font-size:14px;margin-top:10px;min-height:20px}
a{color:#111;font-weight:700}
</style></head><body>
<header><div><span class="b">PARCHMENT OS</span>Calendar Setup</div><a href="/files" style="color:#fff;font-size:13px">Files &amp; AI &rarr;</a></header>
<main>
<div class="card">
  <h2>Quick Add (Auto-Detect)</h2>
  <p class="m">Paste either a <b>Google Calendar</b> secret <code>.ics</code> address or an <b>iPhone / iCloud</b> <code>webcal://</code> link. We detect the provider and convert <code>webcal://</code> to <code>https://</code> automatically.</p>
  <input type="text" id="smart" placeholder="Paste Google or iCloud calendar URL here..." autocomplete="off" autocapitalize="none" spellcheck="false">
  <button class="p" onclick="quickSave()">Save Calendar Link</button>
  <div id="msg"></div>
</div>
<div class="card">
  <h2>Saved on Sticky</h2>
  <div class="row"><span><b>Google Calendar</b> <span id="bg" class="no">missing</span></span><button onclick="clr('google')">Clear</button></div>
  <div class="row"><span><b>iOS / iCloud</b> <span id="bi" class="no">missing</span></span><button onclick="clr('icloud')">Clear</button></div>
  <p class="m" style="margin:10px 0 0">Links stay strictly in device flash (NVS) and are never sent back to this page. After saving, open <b>Calendar</b> on the Sticky and tap <b>Sync</b>.</p>
</div>
<div class="card">
  <h2>Where to Copy Your Link</h2>
  <details open><summary>Google Calendar</summary>
    <ol>
      <li>Open <a href="https://calendar.google.com" target="_blank">calendar.google.com</a> (use desktop view on mobile).</li>
      <li>Tap the <b>gear icon &rarr; Settings</b>, then pick your calendar under <i>Settings for my calendars</i>.</li>
      <li>Scroll down to <b>Integrate calendar</b>.</li>
      <li>Copy <b>Secret address in iCal format</b> (ends in <code>basic.ics</code>).</li>
      <li>Paste it in the box above and tap <b>Save Calendar Link</b>.</li>
    </ol>
  </details>
  <details><summary>iPhone / iPad (iCloud Calendar)</summary>
    <ol>
      <li>Open the Apple <b>Calendar</b> app on your iPhone or iPad.</li>
      <li>Tap <b>Calendars</b> at the bottom, then tap <b>(i)</b> beside the calendar you want.</li>
      <li>Turn on <b>Public Calendar</b>, then tap <b>Share Link&hellip; &rarr; Copy</b>.</li>
      <li>Paste the <code>webcal://</code> or <code>https://</code> link above and tap <b>Save Calendar Link</b>.</li>
    </ol>
  </details>
</div>
</main>
<script>
const $=i=>document.getElementById(i);
function badge(id,ok){const e=$(id);e.textContent=ok?'saved':'missing';e.className=ok?'ok':'no'}
async function load(){
  try{const r=await fetch('/files/api/calendar');if(!r.ok)return;const j=await r.json();badge('bg',!!j.google_url);badge('bi',!!j.icloud_url)}catch(e){}
}
async function post(body,label){
  const r=await fetch('/files/api/calendar',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  let j;try{j=await r.json()}catch(e){j={ok:false,msg:'HTTP '+r.status}}
  $('msg').textContent=j.ok?('✓ '+label):('Error: '+j.msg);
  if(j.ok)load();
}
async function quickSave(){
  let u=$('smart').value.trim().replace(/^["']|["']$/g,'').replace(/\s+/g,'');
  if(!u){$('msg').textContent='Paste a calendar link first.';return}
  if(/^webcal:\/\//i.test(u))u='https://'+u.slice(9);
  if(!/^https?:\/\//i.test(u)){$('msg').textContent='Link must start with https:// or webcal://';return}
  const isApple=/icloud\.com|apple\.com/i.test(u);
  const body=isApple?{icloud_url:u}:{google_url:u};
  await post(body,(isApple?'iOS / iCloud':'Google')+' calendar saved! Open Calendar on Sticky -> Sync.');
  $('smart').value='';
}
async function clr(which){
  if(!confirm('Clear saved '+which+' calendar URL?'))return;
  const b={};b['clear_'+which]=true;await post(b,(which==='icloud'?'iOS / iCloud':'Google')+' cleared.');
}
load();
</script></body></html>)HTML";

class FileHandler : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override {
    char buf[AsyncWebServerRequest::URL_BUF_SIZE];
    StringRef u = request->url_to(buf);
    return (u.size() >= 6 && strncmp(u.c_str(), "/files", 6) == 0) ||
           u == "/calendar" || u == "/calendar/";
  }

  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override {
    if (index == 0) {
      this->upload_.clear();
      this->too_large_ = false;
      size_t free_mem = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
      size_t limit = free_mem > 1024 * 1024 ? std::min<size_t>(free_mem - 768 * 1024, 7 * 1024 * 1024) : 0;
      if (total > limit) {
        this->too_large_ = true;
        this->limit_ = limit;
      } else {
        this->upload_.reserve(total);
      }
    }
    if (!this->too_large_)
      this->upload_.append((const char *) data, len);
  }

  struct WifiPsBoost {
    bool restore{false};
    WifiPsBoost() {
#ifdef USE_WIFI
      if (wifi_power_save()) {
        esp_wifi_set_ps(WIFI_PS_NONE);
        this->restore = true;
      }
#endif
    }
    ~WifiPsBoost() {
#ifdef USE_WIFI
      if (this->restore && wifi_power_save())
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
#endif
    }
  };

  void handleAi_(AsyncWebServerRequest *request) {
    InkApp *app = inkapp_current();
    if (app == nullptr) {
      this->reply_(request, 503, false, "runtime not ready");
      return;
    }
    if (request->method() == HTTP_POST) {
      if (this->upload_.empty() || this->upload_.size() > 4096) {
        this->upload_.clear();
        this->reply_(request, 400, false, "invalid JSON payload");
        return;
      }
      JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(this->upload_.data()), this->upload_.size());
      this->upload_.clear();
      JsonObject o = doc.as<JsonObject>();
      if (o.isNull()) {
        this->reply_(request, 400, false, "could not parse JSON");
        return;
      }
      auto clean_str = [](const std::string &s, size_t max_len) {
        std::string r;
        r.reserve(std::min(s.size(), max_len));
        for (char c : s) {
          if ((unsigned char) c >= 0x20 && c != 0x7f && r.size() < max_len)
            r += c;
        }
        while (!r.empty() && r.back() == ' ') r.pop_back();
        size_t i = 0;
        while (i < r.size() && r[i] == ' ') i++;
        return i ? r.substr(i) : r;
      };
      if (o["provider"].is<const char *>()) {
        std::string p = clean_str(o["provider"].as<std::string>(), 16);
        if (p == "openai" || p == "gemini" || p == "claude")
          app->pref_set("ai_provider", p);
      }
      if (o["clear_openai"].as<bool>()) app->pref_set("ai_openai_key", "");
      else if (o["openai_key"].is<const char *>()) {
        std::string k = clean_str(o["openai_key"].as<std::string>(), 256);
        if (!k.empty()) app->pref_set("ai_openai_key", k);
      }
      if (o["clear_gemini"].as<bool>()) app->pref_set("ai_gemini_key", "");
      else if (o["gemini_key"].is<const char *>()) {
        std::string k = clean_str(o["gemini_key"].as<std::string>(), 256);
        if (!k.empty()) app->pref_set("ai_gemini_key", k);
      }
      if (o["clear_claude"].as<bool>()) app->pref_set("ai_claude_key", "");
      else if (o["claude_key"].is<const char *>()) {
        std::string k = clean_str(o["claude_key"].as<std::string>(), 256);
        if (!k.empty()) app->pref_set("ai_claude_key", k);
      }
      const char *model_keys[] = {"openai_stt_model", "openai_model", "gemini_model", "claude_model"};
      const char *pref_keys[] = {"ai_openai_stt_model", "ai_openai_model", "ai_gemini_model", "ai_claude_model"};
      for (int i = 0; i < 4; i++) {
        if (o[model_keys[i]].is<const char *>()) {
          std::string m = clean_str(o[model_keys[i]].as<std::string>(), 80);
          app->pref_set(pref_keys[i], m);
        }
      }
      this->reply_(request, 200, true, "AI settings saved");
      return;
    }
    std::string prov = app->pref_get("ai_provider");
    if (prov != "openai" && prov != "gemini" && prov != "claude") prov = "openai";
    std::string m_ostt = app->pref_get("ai_openai_stt_model");
    if (m_ostt.empty()) m_ostt = "gpt-transcribe";
    std::string m_o = app->pref_get("ai_openai_model");
    if (m_o.empty()) m_o = "gpt-5.6-luna";
    std::string m_g = app->pref_get("ai_gemini_model");
    if (m_g.empty()) m_g = "gemini-helium";
    std::string m_c = app->pref_get("ai_claude_model");
    if (m_c.empty()) m_c = "claude-sonnet-5-6";
    JsonDocument out;
    out["ok"] = true;
    out["provider"] = prov;
    out["openai_key"] = !app->pref_get("ai_openai_key").empty();
    out["gemini_key"] = !app->pref_get("ai_gemini_key").empty();
    out["claude_key"] = !app->pref_get("ai_claude_key").empty();
    out["openai_stt_model"] = m_ostt;
    out["openai_model"] = m_o;
    out["gemini_model"] = m_g;
    out["claude_model"] = m_c;
    std::string body;
    serializeJson(out, body);
    request->send(200, "application/json", body.c_str());
  }

  void handleCalendar_(AsyncWebServerRequest *request) {
    InkApp *app = inkapp_current();
    if (app == nullptr) {
      this->reply_(request, 503, false, "runtime unavailable");
      return;
    }
    if (request->method() == HTTP_POST) {
      if (this->upload_.empty() || this->upload_.size() > 4096) {
        this->upload_.clear();
        this->reply_(request, 400, false, "invalid JSON payload");
        return;
      }
      JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(this->upload_.data()), this->upload_.size());
      this->upload_.clear();
      JsonObject o = doc.as<JsonObject>();
      if (o.isNull()) {
        this->reply_(request, 400, false, "could not parse JSON");
        return;
      }
      auto clean_url = [](const std::string &in) -> std::string {
        std::string r;
        for (char c : in) {
          if ((unsigned char) c >= 0x20 && c != ' ' && c != '\t' && c != '\r' && c != '\n' && r.size() < 480)
            r += c;
        }
        if (r.size() >= 9) {
          std::string lo = r.substr(0, 9);
          for (char &ch : lo) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch + 32);
          if (lo == "webcal://") r = "https://" + r.substr(9);
        }
        return r;
      };
      if (o["clear_google"].as<bool>()) app->pref_set("cal_google_url", "");
      else if (o["google_url"].is<const char *>()) {
        std::string u = clean_url(o["google_url"].as<std::string>());
        if (!u.empty()) app->pref_set("cal_google_url", u);
      }
      if (o["clear_icloud"].as<bool>()) app->pref_set("cal_icloud_url", "");
      else if (o["icloud_url"].is<const char *>()) {
        std::string u = clean_url(o["icloud_url"].as<std::string>());
        if (!u.empty()) app->pref_set("cal_icloud_url", u);
      }
      this->reply_(request, 200, true, "Calendar links saved");
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    out["google_url"] = !app->pref_get("cal_google_url").empty();
    out["icloud_url"] = !app->pref_get("cal_icloud_url").empty();
    std::string body;
    serializeJson(out, body);
    request->send(200, "application/json", body.c_str());
  }

  void handleRequest(AsyncWebServerRequest *request) override {
    char buf[AsyncWebServerRequest::URL_BUF_SIZE];
    std::string u = request->url_to(buf).str();
    if (u == "/files" || u == "/files/") {
      request->send(200, "text/html; charset=utf-8", PAGE);
      return;
    }
    if (u == "/calendar" || u == "/calendar/") {
      request->send(200, "text/html; charset=utf-8", CAL_PAGE);
      return;
    }
    if (u == "/files/api/ai") {
      this->handleAi_(request);
      return;
    }
    if (u == "/files/api/calendar") {
      this->handleCalendar_(request);
      return;
    }
    std::string path = request->arg("path");
    if (path.empty() || path[0] != '/' || path.find("..") != std::string::npos) {
      this->reply_(request, 400, false, "invalid path");
      return;
    }
    while (path.size() > 1 && path.back() == '/')
      path.pop_back();
    if (u == "/files/api/download" || u == "/files/api/view") {
      WifiPsBoost ps_guard;
      this->download_(request, path, u == "/files/api/view");
      return;
    }
    int kind = 0;
    if (u == "/files/api/list")
      kind = 1;
    else if (u == "/files/api/rename")
      kind = 5;
    else if (u == "/files/api/copy")
      kind = 6;
    else if (u == "/files/api/upload")
      kind = 2;
    else if (u == "/files/api/delete")
      kind = 3;
    else if (u == "/files/api/mkdir")
      kind = 4;
    if (kind == 0) {
      this->reply_(request, 404, false, "unknown endpoint");
      return;
    }
    if (kind == 2 && this->too_large_) {
      this->reply_(request, 413, false,
                   "too large - max " + std::to_string(this->limit_ / (1024 * 1024)) + " MB currently fits");
      return;
    }
    WifiPsBoost ps_guard;
    static SdJob job;
    if (!job.done && job.kind != 0) {
      this->reply_(request, 503, false, "the Sticky is still busy with the previous job");
      return;
    }
    job = SdJob{};
    job.kind = kind;
    job.path = path;
    if (kind == 5 || kind == 6) {
      job.to = request->arg("to");
      if (job.to.empty() || job.to[0] != '/' || job.to.find("..") != std::string::npos) {
        this->reply_(request, 400, false, "invalid destination");
        return;
      }
    }
    if (kind == 2)
      job.data = std::move(this->upload_);
    this->upload_.clear();
    if (!sd_job_submit(&job)) {
      this->reply_(request, 503, false, "busy");
      return;
    }
    // Wait until the main loop finishes (writes happen in 64 KB chunks)
    uint32_t t0 = millis();
    while (!job.done && millis() - t0 < 180000)
      vTaskDelay(pdMS_TO_TICKS(30));
    if (!job.done) {
      this->reply_(request, 504, false, "timeout while writing");
      return;
    }
    job.data.clear();
    job.data.shrink_to_fit();
    if (kind == 1 && job.ok) {
      request->send(200, "application/json", job.msg.c_str());
      return;
    }
    this->reply_(request, job.ok ? 200 : 500, job.ok, job.msg);
  }

 protected:
  // Read file in 32 KB chunks via the main loop and stream it right back
  static const char *mime_(const std::string &name) {
    std::string e = name.substr(name.find_last_of('.') + 1);
    for (auto &c : e) c = tolower(c);
    if (e == "txt" || e == "md" || e == "lua" || e == "json" || e == "log" || e == "csv" || e == "ini" || e == "yaml" ||
        e == "yml" || e == "xml" || e == "opf" || e == "ncx" || e == "css" || e == "js")
      return "text/plain; charset=utf-8";
    if (e == "html" || e == "htm" || e == "xhtml") return "text/plain; charset=utf-8";   // display only, do not execute
    if (e == "jpg" || e == "jpeg") return "image/jpeg";
    if (e == "png") return "image/png";
    if (e == "gif") return "image/gif";
    if (e == "bmp") return "image/bmp";
    if (e == "pdf") return "application/pdf";
    return "application/octet-stream";
  }
  void download_(AsyncWebServerRequest *request, const std::string &path, bool inline_view = false) {
    static SdJob dj;
    httpd_req_t *r = *request;
    std::string name = path.substr(path.find_last_of('/') + 1);
    std::string cd = inline_view ? "inline; filename=\"" : "attachment; filename=\"";
    for (char c : name) cd += (c == '"' || (unsigned char) c < 0x20) ? '_' : c;
    cd += "\"";
    bool started = false;
    size_t off = 0;
    for (;;) {
      dj = SdJob{};
      dj.kind = 7;
      dj.path = path;
      dj.off = off;
      uint32_t t0 = millis();
      while (!sd_job_submit(&dj)) {
        if (millis() - t0 > 10000) break;
        vTaskDelay(pdMS_TO_TICKS(20));
      }
      while (!dj.done && millis() - t0 < 20000)
        vTaskDelay(pdMS_TO_TICKS(10));
      if (!dj.done || !dj.ok) {
        if (!started)
          this->reply_(request, 404, false, dj.done ? dj.msg : "timeout");
        else
          httpd_resp_send_chunk(r, nullptr, 0);
        return;
      }
      if (!started) {
        httpd_resp_set_type(r, inline_view ? mime_(name) : "application/octet-stream");
        httpd_resp_set_hdr(r, "Content-Disposition", cd.c_str());
        started = true;
      }
      if (!dj.data.empty() && httpd_resp_send_chunk(r, dj.data.data(), dj.data.size()) != ESP_OK)
        return;  // Browser aborted; the card releases itself after 8 s
      off += dj.data.size();
      if (off >= dj.total || dj.data.empty())
        break;
    }
    httpd_resp_send_chunk(r, nullptr, 0);
    ESP_LOGI(TAG, "Download %s (%u bytes)", path.c_str(), (unsigned) off);
  }

  void reply_(AsyncWebServerRequest *request, int code, bool ok, const std::string &msg) {
    std::string o = std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"msg\":\"";
    for (char c : msg) {
      if (c == '"' || c == '\\') o += '\\';
      if ((unsigned char) c >= 0x20) o += c;
    }
    o += "\"}";
    request->send(code, "application/json", o.c_str());
  }
  PsString upload_;
  bool too_large_{false};
  size_t limit_{0};
};
#endif

void web_register() {
#ifdef INK_WEB
  if (web_server_base::global_web_server_base == nullptr)
    return;
  web_server_base::global_web_server_base->add_handler(new FileHandler());
  ESP_LOGI(TAG, "Files over Wi-Fi at /files");
#endif
}

}  // namespace inkapp
}  // namespace esphome
