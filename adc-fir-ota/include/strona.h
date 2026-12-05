#pragma once
#include <Arduino.h>

//Panel ładowarki. Strona co 0,5 s pobiera /api (JSON) i odświeża tylko wartości, bez przeładowania.
static const char STRONA_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Charger</title>
<style>
:root{
  --bg:#f3f5f8;--card:#fff;--line:#e2e6ec;--text:#18212b;--muted:#6a7787;
  --ok:#1a9a5b;--okbg:#e3f5ec;--warn:#c27a00;--warnbg:#fff2d9;--bad:#d23a3a;--badbg:#fde5e5;
  --chg:#2a6fdb;--chgbg:#e4edfc;--off:#8a95a3;--offbg:#eceff3;--track:#e6eaf0;
}
@media (prefers-color-scheme:dark){:root{
  --bg:#0e1319;--card:#171e27;--line:#26303c;--text:#e6ebf1;--muted:#8c99a8;
  --ok:#3ccf8a;--okbg:#12301f;--warn:#f0ad2e;--warnbg:#3a2b0c;--bad:#ff6b6b;--badbg:#3b1717;
  --chg:#5b9bff;--chgbg:#142640;--off:#7d8998;--offbg:#212a35;--track:#243040;
}}
*{box-sizing:border-box}
html,body{margin:0}
body{background:var(--bg);color:var(--text);font:15px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;padding:16px;max-width:1100px;margin:0 auto}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-bottom:14px}
h1{font-size:20px;margin:0;font-weight:650}
.conn{display:flex;align-items:center;gap:8px;color:var(--muted);font-size:13px}
.dot{width:10px;height:10px;border-radius:50%;background:var(--off)}
.dot.on{background:var(--ok);box-shadow:0 0 0 3px var(--okbg)}
.dot.err{background:var(--bad);box-shadow:0 0 0 3px var(--badbg)}
.banner{display:none;margin-bottom:12px;padding:10px 14px;border-radius:10px;background:var(--warnbg);color:var(--warn);font-weight:600}
.banner.bad{background:var(--badbg);color:var(--bad)}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px}
.hero{display:grid;grid-template-columns:auto 1fr;gap:20px;align-items:center;margin-bottom:14px}
.hero.ok{border-color:var(--ok)}.hero.bad{border-color:var(--bad);background:var(--badbg)}.hero.warn{border-color:var(--warn)}
.stage{width:96px;height:96px;display:grid;place-items:center;border-radius:12px;background:var(--bg);border:1px solid var(--line)}
.unit{width:34px;height:64px;border-radius:7px;background:var(--text);opacity:.85;position:relative;transition:transform .25s}
.unit:after{content:"";position:absolute;left:50%;top:8px;width:10px;height:10px;margin-left:-5px;border-radius:50%;background:var(--bg)}
.hero h2{margin:0 0 4px;font-size:22px}
.hero.ok h2{color:var(--ok)}.hero.bad h2{color:var(--bad)}.hero.warn h2{color:var(--warn)}
.sub{color:var(--muted);font-size:13px}
.tilt{margin-top:12px}
.bar{position:relative;height:10px;border-radius:5px;background:var(--track);overflow:hidden}
.bar>i{position:absolute;left:0;top:0;bottom:0;border-radius:5px;background:var(--ok);transition:width .25s}
.bar.bad>i{background:var(--bad)}
.tick{position:absolute;left:50%;top:-3px;bottom:-3px;width:2px;background:var(--text);opacity:.55}
.hero.bad .pill{background:var(--card)}
.pills{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}
.pill{padding:4px 10px;border-radius:99px;font-size:12.5px;font-weight:600;background:var(--offbg);color:var(--muted)}
.pill.ok{background:var(--okbg);color:var(--ok)}.pill.bad{background:var(--badbg);color:var(--bad)}.pill.warn{background:var(--warnbg);color:var(--warn)}
.btn{margin-top:12px;padding:8px 16px;border-radius:10px;border:1px solid var(--line);background:var(--card);color:var(--text);font:inherit;font-weight:600;cursor:pointer}
.btn.ok{border-color:var(--ok);color:var(--ok)}.btn.bad{border-color:var(--bad);color:var(--bad)}
.btn:disabled{opacity:.5;cursor:default}
.btn+.btn{margin-left:8px}
.ctl{display:flex;align-items:center;flex-wrap:wrap;gap:10px;margin-top:12px}
.seg{display:inline-flex;border:1px solid var(--line);border-radius:10px;overflow:hidden}
.seg button{padding:7px 14px;border:0;background:var(--card);color:var(--muted);font:inherit;font-weight:600;cursor:pointer}
.seg button+button{border-left:1px solid var(--line)}
.seg button.on{background:var(--chgbg);color:var(--chg)}
.seg button:disabled{opacity:.5;cursor:default}
.sec{font-size:13px;color:var(--muted);text-transform:uppercase;letter-spacing:.06em;margin:18px 2px 8px}
.cells{display:grid;grid-template-columns:repeat(auto-fill,minmax(235px,1fr));gap:12px}
.cell{transition:opacity .2s}
.cell.stale{opacity:.45}
.top{display:flex;justify-content:space-between;align-items:center;margin-bottom:8px}
.name{font-weight:650}
.badge{font-size:12px;font-weight:650;padding:3px 9px;border-radius:99px;background:var(--offbg);color:var(--off)}
.badge.chg{background:var(--chgbg);color:var(--chg)}.badge.full{background:var(--okbg);color:var(--ok)}.badge.pause{background:var(--warnbg);color:var(--warn)}
.volt{font-size:30px;font-weight:700;font-variant-numeric:tabular-nums}
.volt small{font-size:15px;color:var(--muted);font-weight:500;margin-left:3px}
.soc{margin:8px 0 10px}
.soc .bar>i{background:var(--chg)}
.cell.full .soc .bar>i{background:var(--ok)}
.cell.off .soc .bar>i{background:var(--off)}
.rows{display:grid;grid-template-columns:1fr auto;gap:4px 10px;font-size:13.5px}
.rows span:nth-child(odd){color:var(--muted)}
.rows span:nth-child(even){text-align:right;font-weight:600;font-variant-numeric:tabular-nums}
.stats{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:12px}
.stat .k{color:var(--muted);font-size:12.5px}
.stat .v{font-size:18px;font-weight:650;font-variant-numeric:tabular-nums}
footer{margin:18px 2px 4px;color:var(--muted);font-size:12px}
@media (max-width:520px){.hero{grid-template-columns:1fr}.stage{margin:0 auto}}
</style>
</head>
<body>
<header>
  <h1>Smart Charger</h1>
  <div class="conn"><span id="age">łączenie…</span><span class="dot" id="dot"></span></div>
</header>

<div class="banner" id="banner"></div>

<section class="card hero" id="hero">
  <div class="stage"><div class="unit" id="unit"></div></div>
  <div>
    <h2 id="hTitle">Ładowanie danych…</h2>
    <div class="sub" id="hSub">&nbsp;</div>
    <div class="tilt">
      <div class="sub" style="display:flex;justify-content:space-between"><span>Przechył od pionu</span><span id="tiltTxt">–</span></div>
      <div class="bar" id="tiltBar"><i id="tiltFill" style="width:0"></i><span class="tick"></span></div>
    </div>
    <div class="pills" id="pills"></div>
    <button class="btn" id="relayBtn" onclick="relay()" disabled>Przekaźnik…</button><button class="btn" id="rstBtn" onclick="restartEsp()">Restart ESP</button>
    <div class="ctl"><span class="sub">Filtr ADC</span>
      <div class="seg" id="seg"><button data-n="FIR" onclick="setFiltr('fir')">FIR</button><button data-n="średnia" onclick="setFiltr('srednia')">Średnia</button><button data-n="mediana" onclick="setFiltr('mediana')">Mediana</button></div>
    </div>
  </div>
</section>

<div class="sec">Ogniwa</div>
<section class="cells" id="cells"></section>

<div class="sec">Podsumowanie</div>
<section class="card stats" id="stats"></section>

<footer>Czasy ładowania są szacunkowe: wyliczane z napięcia, prądu i pojemności ogniwa ustawionej w config.h.</footer>

<script>
const $=id=>document.getElementById(id);
const ST=["Brak ogniwa","Wstrzymane","Nie ładuje","Ładowanie CC","Ładowanie CV","Naładowane"];
const CL=["off","pause","","chg","chg","full"];
let built=0,lastOk=0,man=0,busy=0,fbusy=0;

function fmt(s){
  if(s<0)return"–";
  if(s<30)return"0 min";
  const m=Math.max(1,Math.round(s/60)),h=Math.floor(m/60);
  return h?h+" h "+String(m%60).padStart(2,"0")+" min":m+" min";
}
function up(s){
  const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
  return(d?d+" d ":"")+(h||d?h+" h ":"")+m+" min";
}
function build(n){
  let h="";
  for(let i=0;i<n;i++)h+=`<div class="card cell off" id="c${i}">
    <div class="top"><span class="name">Ogniwo ${i+1}</span><span class="badge" id="b${i}">–</span></div>
    <div class="volt"><span id="v${i}">–</span><small>V</small></div>
    <div class="soc"><div class="bar"><i id="s${i}" style="width:0"></i></div></div>
    <div class="rows"><span>Naładowanie (szac.)</span><span id="p${i}">–</span>
      <span>Prąd</span><span id="i${i}">–</span>
      <span>Do końca</span><span id="e${i}">–</span></div></div>`;
  $("cells").innerHTML=h;built=n;
}
function pill(t,c){return`<span class="pill ${c||""}">${t}</span>`}

function render(d){
  const im=d.imu,lim=d.limit;
  if(built!==d.cells.length)build(d.cells.length);

  // Hero: czy ładowarka stoi
  let cls="ok",title="Ładowarka stoi prosto",sub="Pozycja w normie";
  if(!im.ok||!im.fresh){cls="warn";title="Brak odczytu z IMU";sub="Bez czujnika ładowanie jest zablokowane";}
  else if(im.przew){cls="bad";title="Ładowarka przewrócona";sub="Ładowanie wstrzymane, postaw ją pionowo";}
  else if(im.tilt>lim){cls="warn";title="Ładowarka przechylona";sub="Jeśli przechył się utrzyma, ładowanie zostanie wstrzymane";}
  $("hero").className="card hero "+cls;
  $("hTitle").textContent=title;$("hSub").textContent=sub;
  $("unit").style.transform=`rotate(${im.roll}deg)`;
  $("tiltTxt").textContent=im.tilt.toFixed(1)+"° / limit "+lim+"°";
  $("tiltFill").style.width=Math.min(100,im.tilt/(2*lim)*100)+"%";
  $("tiltBar").className="bar"+(im.tilt>lim?" bad":"");

  // Znaczniki: przekaźnik, IMU
  let why="";
  if(!d.relay)why=d.manual?" (ręcznie)":im.przew?" (przewrócona)":im.gor?" (za gorąco)":!im.ok?" (brak IMU)":"";
  $("pills").innerHTML=
    pill("Przekaźnik: "+(d.relay?"załączony":"rozwarty")+why,d.relay?"ok":"bad")+
    pill("IMU: "+(im.ok&&im.fresh?"działa":"brak odczytu"),im.ok&&im.fresh?"ok":"bad")+
    pill("Temp. IMU: "+im.temp.toFixed(1)+" °C",im.gor?"bad":"")+
    pill("Roll "+im.roll.toFixed(1)+"° / Pitch "+im.pitch.toFixed(1)+"°");

  // Przycisk: ręczne wyłączenie przekaźnika (blokada od IMU działa niezależnie)
  man=d.manual;
  const rb=$("relayBtn");
  rb.textContent=man?"Załącz przekaźnik":"Rozewrzyj przekaźnik";
  rb.className="btn "+(man?"ok":"bad");
  rb.disabled=!!busy;

  // Wybór filtra: podświetlony ten, którego używa ESP
  document.querySelectorAll("#seg button").forEach(b=>{b.className=b.dataset.n===d.filtr?"on":"";b.disabled=!!fbusy;});

  // Ogniwa
  let sumI=0,nChg=0,maxEta=-1,nFull=0,nPresent=0;
  d.cells.forEach((c,i)=>{
    const card=$("c"+i);
    card.className="card cell "+(CL[c.s]||"")+(d.meas?"":" stale");
    const b=$("b"+i);b.textContent=ST[c.s];b.className="badge "+(CL[c.s]||"");
    const gone=c.s===0;
    $("v"+i).textContent=gone?"–":(c.v/1000).toFixed(3);
    $("s"+i).style.width=(gone?0:c.soc)+"%";
    $("p"+i).textContent=gone?"–":Math.round(c.soc)+" %";
    $("i"+i).textContent=gone?"–":Math.round(c.i)+" mA";
    $("e"+i).textContent=c.s===5?"gotowe":(c.s===3||c.s===4)?fmt(c.eta):"–";
    if(!gone){nPresent++;sumI+=c.i;}
    if(c.s===3||c.s===4){nChg++;if(c.eta>maxEta)maxEta=c.eta;}
    if(c.s===5)nFull++;
  });

  // Podsumowanie
  const S=[
    ["Łączny prąd",Math.round(sumI)+" mA"],
    ["Ładuje się",nChg+" z "+nPresent],
    ["Naładowane",nFull+" z "+nPresent],
    ["Wszystkie gotowe za",nChg?fmt(maxEta):(nPresent&&nFull===nPresent?"gotowe":"–")],
    ["Filtr ADC",d.filtr],
    ["Wi-Fi",d.rssi+" dBm"],
    ["Przyspieszenie (g)",im.ax.toFixed(2)+" "+im.ay.toFixed(2)+" "+im.az.toFixed(2)],
    ["Czas pracy",up(d.up)]
  ];
  $("stats").innerHTML=S.map(s=>`<div class="stat"><div class="k">${s[0]}</div><div class="v">${s[1]}</div></div>`).join("");

  // Baner
  const bn=$("banner");
  if(!d.meas){bn.className="banner";bn.style.display="block";bn.textContent="Brak świeżych pomiarów napięć i prądów. Wartości poniżej są nieaktualne.";}
  else bn.style.display="none";
}

async function relay(){
  if(busy)return;
  busy=1;$("relayBtn").disabled=true;
  try{
    const r=await fetch("/przekaznik",{method:"POST",body:new URLSearchParams({stan:man?"on":"off"})});
    if(r.ok)render(await r.json());
  }catch(e){}
  busy=0;$("relayBtn").disabled=false;
}

async function setFiltr(typ){
  if(fbusy)return;
  fbusy=1;document.querySelectorAll("#seg button").forEach(b=>b.disabled=true);
  try{
    const r=await fetch("/filtr",{method:"POST",body:new URLSearchParams({typ})});
    if(r.ok)render(await r.json());
  }catch(e){}
  fbusy=0;document.querySelectorAll("#seg button").forEach(b=>b.disabled=false);
}

async function restartEsp(){
  if(!confirm("Zrestartować ładowarkę? Ładowanie zostanie przerwane na kilka sekund."))return;
  const b=$("rstBtn");b.disabled=true;
  try{await fetch("/restart",{method:"POST"});}catch(e){}
  $("age").textContent="restart…";
  setTimeout(()=>{b.disabled=false;},10000);
}

async function tick(){
  const ac=new AbortController(),to=setTimeout(()=>ac.abort(),2500);
  try{
    const r=await fetch("/api",{signal:ac.signal,cache:"no-store"});
    if(!r.ok)throw 0;
    render(await r.json());
    lastOk=Date.now();
    $("dot").className="dot on";$("age").textContent="połączono";
  }catch(e){
    $("dot").className="dot err";
    $("age").textContent="brak połączenia";
    const bn=$("banner");bn.className="banner bad";bn.style.display="block";
    bn.textContent="Brak połączenia z ładowarką. Wyświetlane dane mogą być nieaktualne.";
  }finally{clearTimeout(to);setTimeout(tick,500);}
}
tick();
</script>
</body>
</html>
)rawliteral";