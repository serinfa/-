// ============================================================================
//  휴대폰 전용 지상국 화면 (http://192.168.4.1/m)
//  휴대폰 브라우저로 http://192.168.4.1 에 접속하면 자동으로 이 화면이 열립니다.
//  크롬 메뉴 → "홈 화면에 추가" 하면 앱처럼 아이콘으로 실행할 수 있습니다.
// ============================================================================
#pragma once

static const char MOBILE_HTML[] = R"rawliteral(<!doctype html>
<html lang="ko"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0f1419">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'%3E%3Crect width='64' height='64' rx='14' fill='%230f1419'/%3E%3Crect x='22' y='14' width='20' height='36' rx='4' fill='%234fa3ff'/%3E%3Crect x='6' y='26' width='14' height='12' fill='%233fb950'/%3E%3Crect x='44' y='26' width='14' height='12' fill='%233fb950'/%3E%3C/svg%3E">
<title>CanSat</title>
<style>
:root{--bg:#0f1419;--card:#1a2129;--line:#2a333d;--tx:#e6edf3;--mut:#8b98a5;--acc:#4fa3ff;--ok:#3fb950;--bad:#f85149;--warn:#d29922}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;height:100%;background:var(--bg);color:var(--tx);font:15px/1.4 system-ui,-apple-system,"Malgun Gothic",sans-serif}
header{position:fixed;top:0;left:0;right:0;z-index:5;display:flex;gap:6px;align-items:center;padding:8px 12px;padding-top:max(8px,env(safe-area-inset-top));background:var(--bg);border-bottom:1px solid var(--line)}
.dot{width:10px;height:10px;border-radius:50%;background:var(--bad);flex:none}
.dot.ok{background:var(--ok)}
.pill{padding:2px 8px;border-radius:99px;border:1px solid var(--line);font-size:12px;color:var(--mut);white-space:nowrap}
.pill.ok{color:var(--ok);border-color:var(--ok)}.pill.bad{color:var(--bad);border-color:var(--bad)}
#st{font-weight:700;font-size:13px}
.sp{flex:1}
main{padding:56px 12px 84px}
.tab{display:none}.tab.on{display:block}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:12px;margin-bottom:10px}
.k{color:var(--mut);font-size:12px}
.v{font-weight:600;font-variant-numeric:tabular-nums}
.huge{font-size:56px;font-weight:800;line-height:1;font-variant-numeric:tabular-nums}
.big{font-size:26px;font-weight:700;font-variant-numeric:tabular-nums}
.u{font-size:15px;color:var(--mut);margin-left:3px;font-weight:400}
.g2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.g3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
canvas{width:100%;display:block}
button,select{font:inherit;color:var(--tx);background:#24303c;border:1px solid var(--line);border-radius:10px;padding:12px;min-height:46px}
button:active{background:#2f3d4b}
.btn{width:100%}
.pri{background:var(--acc);border-color:var(--acc);color:#fff;font-weight:700;font-size:17px}
.row{display:flex;gap:8px;margin-top:8px}.row>*{flex:1}
#img{width:100%;aspect-ratio:4/3;background:#000;border-radius:10px;display:block;object-fit:contain}
#img.max{position:fixed;inset:0;width:100vw;height:100vh;aspect-ratio:auto;z-index:20;border-radius:0}
nav{position:fixed;bottom:0;left:0;right:0;z-index:5;display:flex;background:#141a21;border-top:1px solid var(--line);padding-bottom:env(safe-area-inset-bottom)}
nav button{flex:1;border:0;border-radius:0;background:none;color:var(--mut);font-size:12px;padding:8px 0 10px;min-height:58px}
nav button b{display:block;font-size:20px;font-weight:400}
nav button.on{color:var(--acc)}
a{color:var(--acc)}
.arrow{font-size:40px;display:inline-block;transition:transform .3s}
</style></head><body>
<header>
<span class="dot" id="dot"></span><b id="name" style="font-size:14px">CanSat</b><span id="st" class="pill">STANDBY</span>
<span class="sp"></span>
<span class="pill" id="sens">센서</span><span class="pill" id="pkt">#0</span>
</header>
<main>
<!-- 요약 -->
<section class="tab on" id="t0">
<div class="card">
<div class="k">고도 (지상 기준)</div>
<div><span class="huge" id="alt">--</span><span class="u">m</span></div>
<div class="g3" style="margin-top:10px">
<div><div class="k">수직속도</div><div class="v" id="vs">--</div></div>
<div><div class="k">최고고도</div><div class="v" id="maxalt">--</div></div>
<div><div class="k">기압</div><div class="v" id="press">--</div></div>
</div></div>
<div class="g2">
<div class="card"><div class="k">온도</div><div class="big" id="temp">--</div></div>
<div class="card"><div class="k">습도</div><div class="big" id="hum">--</div></div>
</div>
<div class="card"><div class="k">자세 — Roll <span class="v" id="roll">--</span> · Pitch <span class="v" id="pitch">--</span> · <span class="v" id="acc">--</span></div>
<canvas id="hz" style="height:120px;margin-top:6px"></canvas></div>
<div class="card"><div class="k">GPS</div><div class="v" id="gsum">--</div></div>
<div class="card">
<div class="k">기록 — 받은 기록 <span id="logn">0</span>개 (1초에 1개) · 끊겼다가 채운 기록 <b id="filled">0</b>개</div>
<div class="row"><button onclick="dlcsv()">CSV 저장</button><button onclick="zero()">고도 0m 설정</button></div>
<div class="k" style="margin-top:10px"><a href="/pc">PC 화면으로 보기</a></div>
</div>
</section>

<!-- 카메라 -->
<section class="tab" id="t1">
<img id="img" alt="" onclick="zoom()">
<button class="btn pri" style="margin-top:10px" onclick="capture()" id="capbtn">📷 촬영</button>
<div class="row">
<select id="res" onchange="setRes()"><option value="0">160x120</option><option value="1" selected>320x240</option><option value="2">640x480</option><option value="3">800x600</option></select>
<select id="auto"><option value="0">자동촬영 끔</option><option value="0.01">연속 (최대한 빠르게)</option><option value="1">1초마다</option><option value="2">2초마다</option><option value="3">3초마다</option><option value="5">5초마다</option><option value="10">10초마다</option><option value="30">30초마다</option></select>
</div>
<div class="row"><button onclick="savePhoto()">사진 저장</button></div>
<div class="k" id="camst" style="margin-top:8px">사진을 누르면 전체 화면으로 봅니다.</div>
<div class="k" id="limit" style="margin-top:4px;color:var(--warn)"></div>
</section>

<!-- 그래프 -->
<section class="tab" id="t2">
<div class="card"><div class="k">고도 (m) <span class="v" id="c0v"></span></div><canvas id="c0" style="height:150px"></canvas></div>
<div class="card"><div class="k">온도 (°C) <span class="v" id="c1v"></span></div><canvas id="c1" style="height:120px"></canvas></div>
<div class="card"><div class="k">습도 (%) <span class="v" id="c2v"></span></div><canvas id="c2" style="height:120px"></canvas></div>
<div class="k" style="padding:0 4px">보라색 = 신호가 끊긴 동안 캔위성이 저장해 두었다가 나중에 보내 준 기록 (저장 후 전송)</div>
</section>

<!-- GPS -->
<section class="tab" id="t3">
<div class="card">
<div class="k">상태</div><div class="big" id="fix" style="font-size:20px">--</div>
<div class="g2" style="margin-top:8px">
<div><div class="k">위성 / HDOP</div><div class="v" id="sats">--</div></div>
<div><div class="k">UTC</div><div class="v" id="utc">--</div></div>
</div></div>
<div class="card">
<div class="k">위도 / 경도</div>
<div class="v" id="ll" style="font-size:20px">--</div>
<div class="row"><button onclick="copyLL()">좌표 복사</button><a id="map" href="#" target="_blank" style="display:flex;text-decoration:none"><button style="width:100%">지도 열기</button></a></div>
</div>
<div class="card">
<div class="k">기지(기준점)에서</div>
<div style="display:flex;align-items:center;gap:14px">
<span class="arrow" id="arr">⬆</span>
<div><div class="big" id="dist">--</div><div class="k" id="brg">--</div></div>
</div>
<div class="g2" style="margin-top:8px">
<div><div class="k">GPS 고도</div><div class="v" id="galt">--</div></div>
<div><div class="k">속도</div><div class="v" id="gspd">--</div></div>
</div>
<button class="btn" style="margin-top:8px" onclick="if(D.fix){home=[D.lat,D.lon];draw()}">현재 위치를 기준점으로</button>
</div>
<div class="card"><div class="k">이동 궤적 (위=북)</div><canvas id="trk" style="height:220px"></canvas></div>
</section>
</main>
<nav>
<button class="on" onclick="tab(0)"><b>📊</b>요약</button>
<button onclick="tab(1)"><b>📷</b>카메라</button>
<button onclick="tab(2)"><b>📈</b>그래프</button>
<button onclick="tab(3)"><b>🛰</b>GPS</button>
</nav>
<script>
const $=id=>document.getElementById(id);
// 그래프·궤적·CSV 는 캔위성이 1초마다 저장한 기록(/log)으로 만듭니다.
// 신호가 끊겼다 이어지면 놓친 기록을 받아 와서 빈 곳을 채웁니다 (저장 후 전송).
const N=3600;  // 1초에 1개 → 최근 1시간 보관
let R=[],logNext=0,logBusy=false,filled=0,home=null,last=0,busy=false,lastCap=0,cur=0,photo=null,D={};
const f=(v,d,u)=>v==null?'--':v.toFixed(d)+(u||'');
function sig(ms){const c=new AbortController();setTimeout(()=>c.abort(),ms);return c.signal}
function tab(i){cur=i;document.querySelectorAll('.tab').forEach((t,k)=>t.classList.toggle('on',k==i));
 document.querySelectorAll('nav button').forEach((b,k)=>b.classList.toggle('on',k==i));draw()}
async function poll(){
 try{const r=await fetch('/data',{signal:sig(3000)});D=await r.json();last=Date.now();show(D)}catch(e){}
 setTimeout(poll,busy?1000:500);
}
function show(d){
 $('st').textContent=d.state;$('pkt').textContent='#'+d.pkt;
 if(d.name&&$('name').textContent!==d.name){$('name').textContent=d.name;document.title=d.name}
 const bad=[['AHT',d.aht_ok],['BMP',d.bmp_ok],['MPU',d.mpu_ok],['CAM',d.cam_ok],['GPS',d.gps_chars>0]].filter(x=>!x[1]).map(x=>x[0]);
 $('sens').textContent=bad.length?'⚠ '+bad.join(','):'센서 OK';$('sens').className='pill '+(bad.length?'bad':'ok');
 $('alt').textContent=f(d.alt,1);$('vs').textContent=f(d.vs,1,' m/s');$('maxalt').textContent=f(d.max_alt,1,' m');
 $('press').textContent=f(d.press,1);$('temp').textContent=f(d.temp,1,'°');$('hum').textContent=f(d.hum,0,'%');
 $('roll').textContent=f(d.roll,0,'°');$('pitch').textContent=f(d.pitch,0,'°');$('acc').textContent=f(d.acc,2,' g');
 const fx=d.fix?'FIX':(d.gps_chars>0?'위성 찾는 중':'데이터 없음');
 $('gsum').textContent=d.fix?(f(d.lat,6)+', '+f(d.lon,6)+' · 위성 '+d.sats):fx+' · 위성 '+d.sats;
 $('fix').textContent=d.fix?'✅ 위치 수신 중':(d.gps_chars>0?'⏳ 위성 찾는 중 (실외에서 1~5분)':'❌ GPS 데이터 없음');
 $('sats').textContent=d.sats+' / '+f(d.hdop,1);$('utc').textContent=d.utc;
 $('galt').textContent=f(d.galt,1,' m');$('gspd').textContent=f(d.gspd,1,' km/h');
 if(d.fix){
  $('ll').textContent=d.lat.toFixed(6)+', '+d.lon.toFixed(6);
  $('map').href='https://maps.google.com/?q='+d.lat+','+d.lon;
  if(!home)home=[d.lat,d.lon];
  const p=xy(d.lat,d.lon);
  const dist=Math.hypot(p[0],p[1]),b=(Math.atan2(p[0],p[1])*180/Math.PI+360)%360;
  $('dist').textContent=dist<1000?dist.toFixed(0)+' m':(dist/1000).toFixed(2)+' km';
  $('brg').textContent='방위 '+b.toFixed(0)+'° ('+['북','북동','동','남동','남','남서','서','북서'][Math.round(b/45)%8]+')';
  $('arr').style.transform='rotate('+b+'deg)';
 }
 $('camst').textContent='해상도 '+d.cam_res+' · 촬영 '+d.photos+'장 · 마지막 '+(d.photo_bytes/1024).toFixed(1)+' KB';
 if(!resSynced&&RES_NAME.indexOf(d.cam_res)>=0){resSynced=true;$('res').value=RES_NAME.indexOf(d.cam_res);applyLimits()}
 if(d.log_seq!=null&&d.log_seq<logNext){R=[];logNext=0;filled=0}   // 캔위성이 다시 켜짐 → 새로 시작
 draw();
}
async function pullLog(){
 if(logBusy||busy)return;logBusy=true;
 try{
  for(let k=0;k<15;k++){
   const r=await fetch('/log?from='+logNext,{signal:sig(6000)});const L=(await r.text()).trim().split('\n');
   const m=/next=(\d+) end=(\d+)/.exec(L[0]);if(!m)break;const next=+m[1],end=+m[2];
   for(const ln of L.slice(2)){const c=ln.split(',');const seq=+c[0];if(seq<logNext)continue;
    const num=i=>c[i]===''?null:+c[i];
    const late=end-seq>5;if(late)filled++;          // 5초보다 늦게 받은 기록 = 끊긴 동안 저장된 것
    R.push({seq,t:+c[1],alt:num(2),temp:num(3),hum:num(4),roll:+c[5],pitch:+c[6],acc:+c[7],fix:c[8]=='1',sats:+c[9],lat:num(10),lon:num(11),late});
   }
   if(R.length>N)R.splice(0,R.length-N);
   logNext=next;if(next>=end)break;
  }
  $('logn').textContent=R.length;$('filled').textContent=filled;draw();
 }catch(e){}
 logBusy=false;
}
function xy(la,lo){const R=6371000,k=Math.PI/180;return[(lo-home[1])*k*R*Math.cos(home[0]*k),(la-home[0])*k*R]}
function fit(c){const p=devicePixelRatio||1,w=c.clientWidth,h=c.clientHeight;c.width=w*p;c.height=h*p;const x=c.getContext('2d');x.scale(p,p);return[x,w,h]}
function draw(){
 if(cur==0)horizon(D.roll||0,D.pitch||0);
 if(cur==2)for(let k=0;k<3;k++)line(k);
 if(cur==3)track();
}
function horizon(roll,pitch){
 const[x,w,h]=fit($('hz'));x.save();x.translate(w/2,h/2);x.rotate(-roll*Math.PI/180);const o=pitch*2;
 x.fillStyle='#2b5d8a';x.fillRect(-w,-h*2+o,w*2,h*2);x.fillStyle='#6b4a2b';x.fillRect(-w,o,w*2,h*2);
 x.strokeStyle='#fff';x.lineWidth=2;x.beginPath();x.moveTo(-w,o);x.lineTo(w,o);x.stroke();x.restore();
 x.strokeStyle='#ffd33d';x.lineWidth=3;x.beginPath();x.moveTo(w/2-36,h/2);x.lineTo(w/2-10,h/2);x.moveTo(w/2+10,h/2);x.lineTo(w/2+36,h/2);x.stroke();
}
function line(k){
 const[x,w,h]=fit($('c'+k)),col=['#4fa3ff','#ff9f43','#3fb950'][k],key=['alt','temp','hum'][k];
 const v=R.map(r=>r[key]);const g=v.filter(a=>a!=null);if(g.length<2)return;
 let mn=Math.min(...g),mx=Math.max(...g);if(mx-mn<1){mn-=.5;mx+=.5}
 x.strokeStyle='#2a333d';x.lineWidth=1;for(let i=1;i<4;i++){x.beginPath();x.moveTo(0,h*i/4);x.lineTo(w,h*i/4);x.stroke()}
 x.fillStyle='#8b98a5';x.font='11px system-ui';x.fillText(mx.toFixed(1),4,12);x.fillText(mn.toFixed(1),4,h-4);
 x.lineWidth=2.5;let prev=null;
 v.forEach((a,i)=>{if(a==null){prev=null;return}const px=i*w/(v.length-1),py=h-6-(a-mn)/(mx-mn)*(h-12);
  if(prev){x.strokeStyle=R[i].late?'#a371f7':col;x.beginPath();x.moveTo(prev[0],prev[1]);x.lineTo(px,py);x.stroke()}prev=[px,py]});
 x.textAlign='right';x.fillText('최근 '+Math.max(1,Math.round(v.length/60))+'분 · 지금 →',w-4,12);x.textAlign='left';
 $('c'+k+'v').textContent='현재 '+g[g.length-1].toFixed(k==2?0:1);
}
function track(){
 const[x,w,h]=fit($('trk'));x.strokeStyle='#2a333d';x.strokeRect(.5,.5,w-1,h-1);
 const G=R.filter(r=>r.fix&&r.lat!=null);if(G.length&&!home)home=[G[0].lat,G[0].lon];
 const trk=G.map(r=>xy(r.lat,r.lon));
 if(!trk.length){x.fillStyle='#8b98a5';x.font='13px system-ui';x.fillText('GPS FIX 대기',w/2-40,h/2);return}
 const m=Math.max(10,...trk.map(p=>Math.max(Math.abs(p[0]),Math.abs(p[1]))))*1.15,s=Math.min(w,h)/2/m;
 const P=p=>[w/2+p[0]*s,h/2-p[1]*s];
 x.fillStyle='#8b98a5';x.font='11px system-ui';x.fillText('N ↑   범위 ±'+m.toFixed(0)+' m',6,14);
 x.lineWidth=2;for(let i=1;i<trk.length;i++){const[a0,b0]=P(trk[i-1]),[a1,b1]=P(trk[i]);x.strokeStyle=G[i].late?'#a371f7':'#3fb950';x.beginPath();x.moveTo(a0,b0);x.lineTo(a1,b1);x.stroke()}
 x.fillStyle='#4fa3ff';x.beginPath();x.arc(w/2,h/2,5,0,7);x.fill();
 const[a,b]=P(trk[trk.length-1]);x.fillStyle='#f85149';x.beginPath();x.arc(a,b,6,0,7);x.fill();
}
async function capture(){
 if(busy)return;busy=true;$('capbtn').textContent='⏳ 촬영 중...';$('capbtn').disabled=true;
 try{const r=await fetch('/capture?t='+Date.now(),{signal:sig(20000)});if(!r.ok)throw 0;
  const b=await r.blob();if(photo)URL.revokeObjectURL(photo);photo=URL.createObjectURL(b);$('img').src=photo;
  if(navigator.vibrate)navigator.vibrate(40);
 }catch(e){$('camst').textContent='촬영 실패 — 거리를 줄이거나 해상도를 낮춰 보세요'}
 busy=false;lastCap=Date.now();$('capbtn').textContent='📷 촬영';$('capbtn').disabled=false;
}
function save(url,name){const a=document.createElement('a');a.href=url;a.download=name;document.body.appendChild(a);a.click();a.remove()}
function stamp(){return new Date().toISOString().slice(0,19).replace(/[:T]/g,'-')}
function savePhoto(){if(photo)save(photo,'cansat_'+stamp()+'.jpg');else alert('먼저 촬영하세요')}
function dlcsv(){
 const h='seq,t_s,alt_m,temp_c,hum_pct,roll,pitch,acc_g,fix,sats,lat,lon,late\n';
 const body=R.map(r=>[r.seq,r.t,r.alt,r.temp,r.hum,r.roll,r.pitch,r.acc,r.fix?1:0,r.sats,r.lat,r.lon,r.late?1:0].map(v=>v==null?'':v).join(',')).join('\n');
 save(URL.createObjectURL(new Blob([h+body],{type:'text/csv'})),(D.name||'cansat')+'_'+stamp()+'.csv');
}
function zoom(){$('img').classList.toggle('max')}
function copyLL(){const t=$('ll').textContent;if(navigator.clipboard&&isSecureContext)navigator.clipboard.writeText(t);else prompt('좌표 (길게 눌러 복사)',t)}
// 해상도별 자동촬영 제한: 전송 시간보다 짧은 간격은 선택 불가
const RES_MIN=[1,2,5,10],RES_CONT=[true,true,false,false],RES_NAME=['160x120','320x240','640x480','800x600'];
let resSynced=false;
function applyLimits(){
 const r=+$('res').value,a=$('auto');
 for(const o of a.options){
  const v=+o.value;
  o.disabled=v==0?false:(v<0.5?!RES_CONT[r]:v<RES_MIN[r]);
  if(!o.dataset.t)o.dataset.t=o.textContent;
  o.textContent=o.dataset.t+(o.disabled?' (불가)':'');
 }
 let msg='이 해상도에서 자동촬영은 '+(RES_CONT[r]?'연속, ':'')+RES_MIN[r]+'초 이상만 가능';
 if(a.selectedOptions[0].disabled){
  a.value=String(RES_MIN[r]);
  msg+=' → '+RES_MIN[r]+'초로 변경했습니다';
 }
 $('limit').textContent=msg;
}
async function setRes(){applyLimits();try{await fetch('/res?r='+$('res').value)}catch(e){}}
async function zero(){if(confirm('현재 기압을 고도 0m 기준으로 설정할까요?'))try{await fetch('/zero')}catch(e){}}
setInterval(()=>{
 $('dot').className='dot'+(Date.now()-last<3000?' ok':'');
 const a=+$('auto').value;if(a&&!busy&&Date.now()-lastCap>a*1000)capture();
},500);
window.addEventListener('resize',draw);
setInterval(pullLog,2000);
applyLimits();
poll();
</script></body></html>)rawliteral";
