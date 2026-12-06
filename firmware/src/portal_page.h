#pragma once
// The setup page served at 192.168.4.1. Self-contained: the phone has no internet while it's on the
// Stick's access point, so address search and the test go through the Stick (/join, /status,
// /search, /test in settings.cpp). {{TOKENS}} are filled in by settings.cpp.

static const char kPortalPage[] PROGMEM = R"HTML(<!doctype html>
<html lang=en><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>StickS3 Commute</title>
<style>
:root{--bg:#120f1d;--card:#1d1930;--line:#2f2948;--field:#141124;--text:#f1eefb;--dim:#9b94b8;--amber:#ffb703;--ok:#4ade80;--bad:#f87171}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:16px/1.4 -apple-system,system-ui,sans-serif;padding-bottom:110px}
header{position:relative;height:150px;overflow:hidden;background:linear-gradient(#2b1d4a,#5b2c5f 55%,#c2546b 80%,#f29e5a)}
header svg{position:absolute;left:0;right:0;bottom:0;width:100%;height:110px}
header h1{position:absolute;left:20px;top:18px;margin:0;font-size:22px}
header p{position:absolute;left:20px;top:48px;margin:0;color:#f6dfe8;font-size:14px}
main{max-width:460px;margin:-18px auto 0;padding:0 14px;position:relative}
section{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px;margin-bottom:14px}
h2{display:flex;align-items:center;gap:8px;margin:0 0 4px;font-size:13px;letter-spacing:1.2px;text-transform:uppercase;color:var(--amber)}
h2 b{display:grid;place-items:center;width:22px;height:22px;border-radius:50%;background:var(--amber);color:#1a1300;font-size:12px;letter-spacing:0}
.hint{margin:0 0 12px;color:var(--dim);font-size:14px}
label{display:block;font-size:13px;color:var(--dim);margin:12px 0 6px}
input{width:100%;font:inherit;color:var(--text);background:var(--field);border:1px solid var(--line);border-radius:10px;padding:12px;min-width:0}
input:focus{outline:none;border-color:var(--amber)}
button{font:inherit;cursor:pointer}
.btn{border:1px solid var(--line);background:#2a2440;color:var(--text);border-radius:10px;padding:12px 14px;font-weight:600;white-space:nowrap}
.btn:disabled{opacity:.5}
.row{display:flex;gap:8px}
.nets{display:grid;gap:6px;max-height:212px;overflow:auto}
.net{display:flex;align-items:center;gap:10px;width:100%;text-align:left;color:var(--text);background:var(--field);border:1px solid var(--line);border-radius:10px;padding:11px 12px}
.net span:first-child{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.net.on{border-color:var(--amber);background:#2a2138}
.bars{display:flex;align-items:flex-end;gap:2px;height:14px}
.bars i{width:3px;background:#4a4466;border-radius:1px}
.bars i:nth-child(1){height:4px}.bars i:nth-child(2){height:7px}.bars i:nth-child(3){height:10px}.bars i:nth-child(4){height:14px}
.b1 i:nth-child(-n+1),.b2 i:nth-child(-n+2),.b3 i:nth-child(-n+3),.b4 i{background:var(--text)}
.lock{font-size:12px;opacity:.7}
.saved{font-size:11px;color:#7fd99a;border:1px solid #7fd99a55;border-radius:6px;padding:0 5px}
.pw{position:relative;flex:1}.pw input{padding-right:58px}
.pw button{position:absolute;right:4px;top:4px;bottom:4px;font-size:13px;color:var(--dim);background:none;border:0;padding:0 10px}
.msg{font-size:14px;min-height:20px;margin-top:8px;color:var(--dim)}
.ok{color:var(--ok)}.bad{color:var(--bad)}
.place{border-top:1px solid var(--line);padding-top:14px;margin-top:14px}
.place:first-of-type{border:0;margin-top:4px;padding-top:0}
.ph{display:flex;align-items:center;gap:10px}
.ph .ic{flex:none;width:40px;height:40px;border-radius:12px;display:grid;place-items:center;font-size:20px;background:var(--field);border:1px solid var(--line)}
.ph input{font-weight:600}
.res{display:grid;gap:6px;margin-top:8px}
.res button{text-align:left;color:var(--text);background:var(--field);border:1px solid var(--line);border-radius:10px;padding:10px 12px}
.res button small{display:block;color:var(--dim);font-size:13px}
.pick{display:flex;align-items:center;gap:8px;margin-top:8px;font-size:14px}
.pick a{color:var(--amber);margin-left:auto;white-space:nowrap}
details{margin-top:10px}summary{color:var(--dim);font-size:13px;cursor:pointer}
.trip{display:none;margin-top:12px;padding:12px;border-radius:12px;background:var(--field);border:1px solid var(--line)}
.trip b{font-size:22px}
.bar{position:fixed;left:0;right:0;bottom:0;padding:16px 14px calc(12px + env(safe-area-inset-bottom));background:linear-gradient(rgba(18,15,29,0),var(--bg) 40%)}
.bar button{display:block;width:100%;max-width:460px;margin:auto;font-weight:700;font-size:17px;color:#1a1300;background:var(--amber);border:0;border-radius:14px;padding:15px}
.bar button:disabled{opacity:.5}
.empty{color:var(--dim);font-size:14px;padding:4px 2px}
</style>
<header>
<h1>StickS3 Commute</h1><p>Set up your Stick in a minute</p>
<svg viewBox="0 0 400 110" preserveAspectRatio="none" aria-hidden=true>
<path d="M0 70h20v-22h14v22h10v-34h12v34h16v-14h18v14h40v-26h12v26h110v-18h16v18h20v-30h14v30h18v-12h16v12h34V110H0z" fill="#2a1b3d" opacity=.8 />
<g stroke="#ffb703" stroke-width="2" fill="none"><path d="M90 18v62M310 18v62"/><path d="M0 64Q45 40 90 18Q200 74 310 18Q355 40 400 64"/></g>
<rect y="78" width="400" height="5" fill="#ffb703"/><rect y="83" width="400" height="27" fill="#1a1530"/>
<g fill="#ffd166" opacity=.7><rect x="30" y="92" width="26" height="2" rx="1"/><rect x="150" y="98" width="40" height="2" rx="1"/><rect x="270" y="93" width="30" height="2" rx="1"/></g>
</svg>
</header>
<main><form id=f method=post action=/save autocomplete=off>

<section>
<h2><b>1</b>Wi-Fi</h2><p class=hint>Pick your home network. The Stick only works on 2.4 GHz.</p>
<div class=nets id=nets></div>
<label for=ssid>Network name</label><input id=ssid name=ssid required autocapitalize=none value="{{SSID}}">
<label for=pass>Password</label>
<div class=row><div class=pw><input id=pass name=pass type=password placeholder="{{PASSHINT}}"><button type=button id=eye>Show</button></div>
<button type=button class=btn id=join>Connect</button></div>
<div class=msg id=wmsg></div>
</section>

<section>
<h2><b>2</b>Places</h2><p class=hint>Give each place a label (shown on the Stick) and search for its address.</p>
<div class=place data-k=home>
<div class=ph><div class=ic>&#127968;</div><input name=hname maxlength=16 placeholder="Label, e.g. Home" value="{{HNAME}}"></div>
<div class=row style="margin-top:8px"><input class=q type=search placeholder="Search address or place"><button type=button class="btn go">Search</button></div>
<div class=res></div><div class=pick></div>
<details><summary>Or paste coordinates</summary><input name=home class=ll placeholder="38.6781, -9.1712" value="{{HOME}}" style="margin-top:8px"></details>
</div>
<div class=place data-k=work>
<div class=ph><div class=ic>&#127970;</div><input name=wname maxlength=16 placeholder="Label, e.g. Work" value="{{WNAME}}"></div>
<div class=row style="margin-top:8px"><input class=q type=search placeholder="Search address or place"><button type=button class="btn go">Search</button></div>
<div class=res></div><div class=pick></div>
<details><summary>Or paste coordinates</summary><input name=work class=ll placeholder="38.7075, -9.1364" value="{{WORK}}" style="margin-top:8px"></details>
</div>
</section>

<section>
<h2><b>3</b>Worker</h2><p class=hint>Your Cloudflare Worker address.</p>
<input id=url name=url type=url required autocapitalize=none placeholder="https://sticks3-commute.you.workers.dev" value="{{URL}}">
<details{{TOKOPEN}}><summary>Device token (optional)</summary>
<label for=token>Only if you set DEVICE_TOKEN on the Worker</label><input id=token name=token autocapitalize=none value="{{TOKEN}}"></details>
<button type=button class=btn id=test style="width:100%;margin-top:12px">Test the trip</button>
<div class=trip id=trip></div>
</section>

<div class=bar><button id=go>Save and restart</button></div>
</form></main>
<script>
const NETS={{NETS}};
const $=(s,r=document)=>r.querySelector(s),$$=(s,r=document)=>[...r.querySelectorAll(s)];
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const qs=o=>Object.entries(o).map(([k,v])=>k+'='+encodeURIComponent(v)).join('&');
const worker=()=>({url:$('#url').value.trim(),token:$('#token').value.trim()});

// Wi-Fi list
const nets=$('#nets');
nets.innerHTML=NETS.length?NETS.map(n=>`<button type=button class=net data-s="${esc(n.s)}"><span>${esc(n.s)}</span>${n.k?'<span class=saved>saved</span>':n.l?'<span class=lock>&#128274;</span>':''}<span class="bars b${n.b}"><i></i><i></i><i></i><i></i></span></button>`).join(''):'<div class=empty>No networks found. Type the name below.</div>';
const mark=()=>$$('.net').forEach(b=>b.classList.toggle('on',b.dataset.s===$('#ssid').value));
const known=s=>NETS.some(n=>n.k&&n.s===s);
const hint=()=>{$('#pass').placeholder=known($('#ssid').value)?'Saved. Leave empty to use it':'Password'};
$$('.net').forEach(b=>b.onclick=()=>{$('#ssid').value=b.dataset.s;mark();hint();if(!known(b.dataset.s))$('#pass').focus()});
$('#ssid').oninput=()=>{mark();hint()};mark();hint();
$('#eye').onclick=()=>{const p=$('#pass'),t=p.type==='password';p.type=t?'text':'password';$('#eye').textContent=t?'Hide':'Show'};

let online=false;
function wifiState(s){const m=$('#wmsg');online=s.state==='ok';
 m.className='msg '+(online?'ok':s.state==='fail'?'bad':'');
 m.textContent=online?'✓ Connected to '+s.ssid:s.state==='fail'?'Couldn’t join '+s.ssid+'. Check the name and password.':s.state==='trying'?'Connecting to '+s.ssid+'…':'Connect so you can search addresses and test.'}
async function poll(n=0){try{const s=await(await fetch('/status')).json();wifiState(s);if(s.state==='trying'&&n<30)setTimeout(()=>poll(n+1),1000)}catch(e){if(n<30)setTimeout(()=>poll(n+1),1500)}}
$('#join').onclick=async()=>{const b=$('#join');b.disabled=true;
 try{await fetch('/join',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:qs({ssid:$('#ssid').value,pass:$('#pass').value})});wifiState({state:'trying',ssid:$('#ssid').value})}catch(e){}
 setTimeout(()=>{b.disabled=false;poll()},1500)};
poll();

// Places
const ll=v=>{const m=String(v).replace(/[^0-9.,-]/g,'').split(','),a=+m[0],o=+m[1];return m.length===2&&m[0]&&m[1]&&Math.abs(a)<=90&&Math.abs(o)<=180&&(a||o)?[a,o]:null};
function showPick(p,text){const c=ll($('.ll',p).value),k=$('.pick',p);
 if(!$('.ll',p).value.trim()){k.innerHTML='<span class=bad>Not set yet</span>';return}
 k.innerHTML=c?`<span class=ok>✓</span><span>${esc(text||c[0].toFixed(5)+', '+c[1].toFixed(5))}</span><a target=_blank href="https://maps.google.com/?q=${c[0]},${c[1]}">Map</a>`:'<span class=bad>Paste it as “latitude, longitude”</span>'}
$$('.place').forEach(p=>{
 const q=$('.q',p),res=$('.res',p),other=$$('.place').find(x=>x!==p);
 const search=async()=>{if(q.value.trim().length<3){res.innerHTML='<div class=empty>Type at least 3 letters.</div>';return}
  if(!online){res.innerHTML='<div class="empty bad">Connect Wi-Fi in step 1 first.</div>';return}
  if(!worker().url){res.innerHTML='<div class="empty bad">Fill in the Worker address in step 3 first.</div>';return}
  res.innerHTML='<div class=empty>Searching…</div>';
  const near=ll($('.ll',other).value);
  try{const r=await(await fetch('/search?'+qs({q:q.value.trim(),near:near?near.join(','):'',...worker()}))).json();
   if(r.error){res.innerHTML=`<div class="empty bad">${esc(r.error)}</div>`;return}
   if(!r.results.length){res.innerHTML='<div class=empty>Nothing found. Try adding the town.</div>';return}
   res.innerHTML=r.results.map((x,i)=>`<button type=button data-i=${i}>${esc(x.name)}<small>${esc(x.address)}</small></button>`).join('');
   $$('button',res).forEach(b=>b.onclick=()=>{const x=r.results[b.dataset.i];$('.ll',p).value=x.lat+', '+x.lon;res.innerHTML='';showPick(p,x.address||x.name)})
  }catch(e){res.innerHTML='<div class="empty bad">The Stick didn’t answer. Try again.</div>'}};
 $('.go',p).onclick=search;q.onkeydown=e=>{if(e.key==='Enter'){e.preventDefault();search()}};
 $('.ll',p).oninput=()=>showPick(p);showPick(p)});

// Test
$('#test').onclick=async()=>{const t=$('#trip'),b=$('#test');t.style.display='block';
 if(!online){t.innerHTML='<span class=bad>Connect Wi-Fi in step 1 first.</span>';return}
 const h=ll($('[name=home]').value),w=ll($('[name=work]').value);
 if(!h||!w){t.innerHTML='<span class=bad>Set both places first.</span>';return}
 b.disabled=true;t.textContent='Asking your Worker…';
 try{const r=await(await fetch('/test?'+qs({home:h.join(','),work:w.join(','),hn:$('[name=hname]').value,wn:$('[name=wname]').value,...worker()}))).json();
  if(r.error&&r.min==null){t.innerHTML=`<span class=bad>${esc(r.error)}</span>`}
  else{const src={tomtom:'live traffic (TomTom)',osrm:'no traffic data',straight:'straight line, no route'}[r.source]||r.source;
   t.innerHTML=`<div style="color:var(--dim);font-size:14px">${esc(r.from)} &rsaquo; ${esc(r.to)}</div><b>${r.min!=null?r.min+' min':'?'}</b> &middot; ${r.km} km<div style="color:var(--dim);font-size:13px">${src}${r.delay_min>0?' &middot; +'+r.delay_min+' min delay':''}</div>`}
 }catch(e){t.innerHTML='<span class=bad>The Stick didn’t answer. Try again.</span>'}
 b.disabled=false};

$('#f').onsubmit=e=>{if(!ll($('[name=home]').value)||!ll($('[name=work]').value)){if(!confirm('One of the places isn’t set. Save anyway?')){e.preventDefault();return}}
 $('#go').disabled=true;$('#go').textContent='Saving…'};
</script>
</html>)HTML";

static const char kPortalSaved[] PROGMEM = R"HTML(<!doctype html><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>Saved</title>
<body style="margin:0;min-height:100vh;display:grid;place-items:center;background:#120f1d;color:#f1eefb;font:17px/1.5 system-ui;text-align:center;padding:24px">
<div><div style="font-size:54px;color:#4ade80">&#10003;</div><h2 style="margin:6px 0">Saved</h2>
<p style="color:#9b94b8;max-width:300px">The Stick is restarting and will join <b style="color:#f1eefb">{{SSID}}</b>.
You can switch your phone back to your usual Wi-Fi.</p></div>)HTML";
