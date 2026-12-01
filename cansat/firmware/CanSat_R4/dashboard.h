// ============================================================================
//  캔위성에 내장되는 웹 대시보드 (휴대폰/노트북 브라우저로 http://192.168.4.1 접속)
//  인터넷 연결 없이 동작하도록 외부 라이브러리를 쓰지 않습니다.
// ============================================================================
#pragma once

static const char DASHBOARD_HTML[] = R"rawliteral(<!doctype html>
<html lang="ko"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CanSat 지상국</title>
<style>
:root{--bg:#0f1419;--card:#1a2129;--line:#2a333d;--tx:#e6edf3;--mut:#8b98a5;--acc:#4fa3ff;--ok:#3fb950;--bad:#f85149;--warn:#d29922}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--tx);font:14px/1.4 system-ui,-apple-system,"Malgun Gothic",sans-serif}
header{display:flex;flex-wrap:wrap;gap:8px;align-items:center;padding:10px 16px;border-bottom:1px solid var(--line);position:sticky;top:0;background:var(--bg);z-index:2}
h1{font-size:17px;margin:0 12px 0 0}
.pill{padding:3px 9px;border-radius:99px;background:var(--card);border:1px solid var(--line);font-size:12px;color:var(--mut)}
.pill.ok{color:var(--ok);border-color:var(--ok)}.pill.bad{color:var(--bad);border-color:var(--bad)}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:12px;padding:12px 16px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px}
.card h2{font-size:13px;color:var(--mut);margin:0 0 8px;font-weight:600;letter-spacing:.03em}
.big{font-size:34px;font-weight:700;font-variant-numeric:tabular-nums}
.unit{font-size:14px;color:var(--mut);margin-left:3px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:6px 12px}
.k{color:var(--mut);font-size:12px}.v{font-variant-numeric:tabular-nums;font-weight:600}
canvas{width:100%;display:block}
button,select{background:#24303c;color:var(--tx);border:1px solid var(--line);border-radius:7px;padding:7px 11px;font:inherit;cursor:pointer}
button:hover{border-color:var(--acc)}
.row{display:flex;flex-wrap:wrap;gap:6px;align-items:center;margin-top:8px}
#img{width:100%;height:min(70vh,720px);background:#000;border-radius:6px;display:block;object-fit:contain;cursor:zoom-in}
#img:fullscreen{height:100vh;border-radius:0;cursor:zoom-out}
#img.max{position:fixed;inset:0;width:100vw;height:100vh;z-index:9;border-radius:0;cursor:zoom-out}
a{color:var(--acc)}
.wide{grid-column:1/-1}
</style></head><body>
<header>
<h1>🛰 <span id="name">CanSat</span> 지상국</h1>
<span id="conn" class="pill bad">연결 끊김</span>
<span id="state" class="pill">STANDBY</span>
<span id="pkt" class="pill">패킷 0</span>
<span id="sens" class="pill">센서</span>
<a href="/m" class="pill" style="margin-left:auto">📱 휴대폰 화면</a>
</header>
<main>
<section class="card"><h2>고도 (지상 기준)</h2>
<div><span class="big" id="alt">--</span><span class="unit">m</span></div>
<div class="grid" style="margin-top:6px">
<div><div class="k">수직속도</div><div class="v" id="vs">--</div></div>
<div><div class="k">최고고도</div><div class="v" id="maxalt">--</div></div>
<div><div class="k">해면기준 고도</div><div class="v" id="altabs">--</div></div>
<div><div class="k">GPS 고도</div><div class="v" id="galt">--</div></div>
</div>
<div class="row"><button onclick="zero()">현재 위치를 0m로</button></div>
</section>

<section class="card"><h2>환경</h2>
<div class="grid">
<div><div class="k">온도 (AHT20)</div><div class="big" id="temp" style="font-size:26px">--</div></div>
<div><div class="k">습도</div><div class="big" id="hum" style="font-size:26px">--</div></div>
<div><div class="k">기압</div><div class="v" id="press">--</div></div>
<div><div class="k">온도 (BMP280)</div><div class="v" id="btemp">--</div></div>
</div></section>

<section class="card"><h2>자세 (MPU6050)</h2>
<canvas id="hz" height="150"></canvas>
<div class="grid" style="margin-top:6px">
<div><div class="k">Roll / Pitch</div><div class="v" id="rp">--</div></div>
<div><div class="k">가속도 크기</div><div class="v" id="acc">--</div></div>
<div><div class="k">가속도 X/Y/Z (g)</div><div class="v" id="axyz">--</div></div>
<div><div class="k">자이로 X/Y/Z (°/s)</div><div class="v" id="gxyz">--</div></div>
</div></section>

<section class="card"><h2>GPS (NEO-7M)</h2>
<div class="grid">
<div><div class="k">상태</div><div class="v" id="fix">--</div></div>
<div><div class="k">위성 / HDOP</div><div class="v" id="sats">--</div></div>
<div><div class="k">위도</div><div class="v" id="lat">--</div></div>
<div><div class="k">경도</div><div class="v" id="lon">--</div></div>
<div><div class="k">속도</div><div class="v" id="gspd">--</div></div>
<div><div class="k">UTC</div><div class="v" id="utc">--</div></div>
</div>
<div class="row"><a id="map" href="#" target="_blank">지도에서 보기 (인터넷 필요)</a></div>
</section>

<section class="card wide"><h2>카메라 (ArduCAM Mini 2MP) — 사진을 누르면 전체 화면</h2>
<img id="img" alt="사진 없음" onclick="zoom()">
<div class="row">
<button onclick="capture()">📷 촬영</button>
<select id="res" onchange="setRes()"><option value="0">160x120</option><option value="1" selected>320x240</option><option value="2">640x480</option><option value="3">800x600</option></select>
<select id="auto"><option value="0">자동촬영 끔</option><option value="0.01">연속 (최대한 빠르게)</option><option value="1">1초마다</option><option value="2">2초마다</option><option value="3">3초마다</option><option value="5">5초마다</option><option value="10">10초마다</option><option value="30">30초마다</option></select>
<a id="save" download="cansat.jpg" href="#">저장</a>
</div>
<div class="k" id="camst" style="margin-top:6px">--</div>
<div class="k" id="limit" style="margin-top:4px;color:var(--warn)"></div>
</section>

<section class="card wide"><h2>그래프 — 고도(파랑) · 온도(주황) · 가속도(초록)</h2>
<canvas id="chart" height="200"></canvas></section>



<section class="card"><h2>기록</h2>
<div class="k">브라우저에 받은 텔레메트리를 CSV로 저장합니다.</div>
<div class="row"><button onclick="dlcsv()">CSV 다운로드</button><button onclick="rows=[]">기록 지우기</button></div>
<div class="k" id="logn" style="margin-top:6px">0 행</div>
</section>
</main>
<script>
const $=id=>document.getElementById(id);
const N=7200;  // 0.5초마다 1개 → 최근 1시간 보관
let hist=[],rows=[],last=0,camBusy=false,lastCap=0;
const f=(v,d,u)=>v==null?'--':v.toFixed(d)+(u||'');
function tm(ms){const c=new AbortController();setTimeout(()=>c.abort(),ms);return c.signal}
async function poll(){
 try{
  const r=await fetch('/data',{signal:tm(3000)});const d=await r.json();
  last=Date.now();show(d);
 }catch(e){}
 setTimeout(poll,camBusy?1000:500);
}
function show(d){
 $('pkt').textContent='패킷 '+d.pkt;
 if(d.name&&$('name').textContent!==d.name){$('name').textContent=d.name;document.title=d.name+' 지상국'}
 $('state').textContent=d.state;
 const s=[['AHT',d.aht_ok],['BMP',d.bmp_ok],['MPU',d.mpu_ok],['CAM',d.cam_ok],['GPS',d.gps_chars>0]];
 const bad=s.filter(x=>!x[1]).map(x=>x[0]);
 $('sens').textContent=bad.length?'이상: '+bad.join(','):'센서 정상';
 $('sens').className='pill '+(bad.length?'bad':'ok');
 $('alt').textContent=f(d.alt,1);$('vs').textContent=f(d.vs,2,' m/s');
 $('maxalt').textContent=f(d.max_alt,1,' m');$('altabs').textContent=f(d.alt_abs,1,' m');
 $('galt').textContent=f(d.galt,1,' m');
 $('temp').textContent=f(d.temp,1,'°C');$('hum').textContent=f(d.hum,0,'%');
 $('press').textContent=f(d.press,2,' hPa');$('btemp').textContent=f(d.btemp,1,'°C');
 $('rp').textContent=f(d.roll,0,'°')+' / '+f(d.pitch,0,'°');$('acc').textContent=f(d.acc,2,' g');
 $('axyz').textContent=[d.ax,d.ay,d.az].map(v=>f(v,2)).join(' ');
 $('gxyz').textContent=[d.gx,d.gy,d.gz].map(v=>f(v,0)).join(' ');
 $('fix').textContent=d.fix?'수신 중 (FIX)':(d.gps_chars>0?'위성 찾는 중':'데이터 없음');
 $('fix').style.color=d.fix?'var(--ok)':'var(--warn)';
 $('sats').textContent=d.sats+' / '+f(d.hdop,1);
 $('lat').textContent=f(d.lat,6);$('lon').textContent=f(d.lon,6);
 $('gspd').textContent=f(d.gspd,1,' km/h');$('utc').textContent=d.utc;
 if(d.fix)$('map').href='https://maps.google.com/?q='+d.lat+','+d.lon;
 $('camst').textContent='해상도 '+d.cam_res+' · 촬영 '+d.photos+'장 · 마지막 '+(d.photo_bytes/1024).toFixed(1)+' KB';
 if(!resSynced&&RES_NAME.indexOf(d.cam_res)>=0){resSynced=true;$('res').value=RES_NAME.indexOf(d.cam_res);applyLimits()}
 hist.push([d.alt,d.temp,d.acc]);if(hist.length>N)hist.shift();
 rows.push([new Date().toISOString(),d.pkt,d.ms,d.state,d.alt,d.vs,d.press,d.temp,d.hum,d.btemp,d.ax,d.ay,d.az,d.gx,d.gy,d.gz,d.roll,d.pitch,d.fix,d.lat,d.lon,d.galt,d.sats,d.gspd]);
 $('logn').textContent=rows.length+' 행';
 horizon(d.roll||0,d.pitch||0);chart();
}
function fit(c){const r=c.getBoundingClientRect(),p=devicePixelRatio||1;c.width=r.width*p;c.height=c.clientHeight*p;const x=c.getContext('2d');x.scale(p,p);return [x,r.width,c.clientHeight]}
function horizon(roll,pitch){
 const [x,w,h]=fit($('hz'));x.save();x.translate(w/2,h/2);x.rotate(-roll*Math.PI/180);
 const o=pitch*2;x.fillStyle='#2b5d8a';x.fillRect(-w,-h*2+o,w*2,h*2);x.fillStyle='#6b4a2b';x.fillRect(-w,o,w*2,h*2);
 x.strokeStyle='#fff';x.lineWidth=2;x.beginPath();x.moveTo(-w,o);x.lineTo(w,o);x.stroke();x.restore();
 x.strokeStyle='#ffd33d';x.lineWidth=3;x.beginPath();x.moveTo(w/2-40,h/2);x.lineTo(w/2-12,h/2);x.moveTo(w/2+12,h/2);x.lineTo(w/2+40,h/2);x.stroke();
}
function chart(){
 const [x,w,h]=fit($('chart'));x.strokeStyle='#2a333d';x.lineWidth=1;
 for(let i=1;i<4;i++){x.beginPath();x.moveTo(0,h*i/4);x.lineTo(w,h*i/4);x.stroke()}
 const col=['#4fa3ff','#ff9f43','#3fb950'];
 for(let k=0;k<3;k++){
  const v=hist.map(r=>r[k]).filter(a=>a!=null);if(v.length<2)continue;
  let mn=Math.min(...v),mx=Math.max(...v);if(mx-mn<1){mn-=.5;mx+=.5}
  x.strokeStyle=col[k];x.lineWidth=2;x.beginPath();let st=false;
  hist.forEach((r,i)=>{if(r[k]==null)return;const px=i*w/Math.max(hist.length-1,1),py=h-6-(r[k]-mn)/(mx-mn)*(h-12);st?x.lineTo(px,py):x.moveTo(px,py);st=true});
  x.stroke();x.fillStyle=col[k];x.font='12px system-ui';x.fillText(['고도','온도','가속도'][k]+' '+v[v.length-1].toFixed(1)+'  ('+mn.toFixed(1)+'~'+mx.toFixed(1)+')',8,16+k*15);
 }
}
async function capture(){
 if(camBusy)return;camBusy=true;$('camst').textContent='촬영 중...';
 try{const r=await fetch('/capture?t='+Date.now(),{signal:tm(20000)});
  if(!r.ok)throw 0;const b=await r.blob();const u=URL.createObjectURL(b);
  const old=$('img').src;$('img').src=u;$('save').href=u;
  $('save').download='cansat_'+new Date().toISOString().replace(/[:.]/g,'-')+'.jpg';
  if(old.startsWith('blob:'))setTimeout(()=>URL.revokeObjectURL(old),60000);
 }catch(e){$('camst').textContent='촬영 실패'}
 camBusy=false;lastCap=Date.now();
}
function zoom(){
 const i=$('img');
 if(document.fullscreenElement){document.exitFullscreen();return}
 if(i.classList.contains('max')){i.classList.remove('max');return}
 if(i.requestFullscreen)i.requestFullscreen().catch(()=>i.classList.add('max'));
 else i.classList.add('max');   // 아이폰 등 전체화면 API 미지원
}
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
function dlcsv(){
 const h='time,pkt,ms,state,alt,vs,press,temp,hum,btemp,ax,ay,az,gx,gy,gz,roll,pitch,fix,lat,lon,galt,sats,gspd\n';
 const b=new Blob([h+rows.map(r=>r.join(',')).join('\n')],{type:'text/csv'});
 const a=document.createElement('a');a.href=URL.createObjectURL(b);a.download='cansat_log.csv';a.click();
}
setInterval(()=>{
 const ok=Date.now()-last<3000;$('conn').textContent=ok?'연결됨':'연결 끊김';$('conn').className='pill '+(ok?'ok':'bad');
 const a=+$('auto').value;if(a&&!camBusy&&Date.now()-lastCap>a*1000)capture();
},500);
applyLimits();
poll();
</script></body></html>)rawliteral";
