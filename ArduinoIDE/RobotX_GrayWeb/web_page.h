#pragma once
#include <Arduino.h>

const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>RobotX CV2</title>
<style>
*{box-sizing:border-box}body{font:16px system-ui,sans-serif;background:#10151b;color:#edf0f3;margin:0;padding:20px}main{max-width:650px;margin:auto}h1{font-size:24px;margin:0 0 5px}p{color:#a4afbc}canvas{width:100%;height:auto;background:#000;border:1px solid #34404d;border-radius:8px;display:block;image-rendering:pixelated}.stats{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;margin:12px 0}.stats div{background:#1b232d;padding:12px;border-radius:7px}.stats small{display:block;color:#a4afbc;margin-bottom:4px}.stats b{font-size:18px;font-variant-numeric:tabular-nums}#status{min-height:1.5em}button{background:#293745;color:#fff;border:1px solid #48596a;padding:9px 15px;border-radius:6px;font:inherit;cursor:pointer}footer{font-size:13px;color:#a4afbc;margin-top:12px}
</style>
</head>
<body><main>
<h1>RobotX / CV2</h1>
<p>USB-камера · ESP32-S3 · компьютерное зрение</p>
<div style="margin:12px 0;display:flex;gap:12px;align-items:center;flex-wrap:wrap">
<label>Операция <select id="mode" style="font:inherit;padding:6px">
<option value="0">GRAY8 (исходное)</option><option value="1">Threshold</option><option value="2">Invert</option><option value="3">Crop (центр)</option><option value="4">Blur</option><option value="5">Erode (бинарное)</option><option value="6">Dilate (бинарное)</option><option value="7">Sobel</option><option value="8">Find contours</option><option value="9">Find center</option><option value="10">ArUco</option><option value="11">Color ROI</option>
</select></label><label>Порог <input type="range" id="level" min="0" max="255" value="128"><span id="levelLabel">128</span></label></div>
<div id="arucoControls" hidden><label>Словарь <select id="dict"><option value="0">4x4_50</option><option value="1">5x5_50</option><option value="2">6x6_50</option></select></label></div>
<div id="colorControls" hidden><label>Цвет <select id="color"><option value="0">RED</option><option value="1">ORANGE</option><option value="2">YELLOW</option><option value="3">GREEN</option><option value="4">CYAN</option><option value="5">BLUE</option><option value="6">MAGENTA</option><option value="7">WHITE</option><option value="8">BLACK</option><option value="9">GRAY</option></select></label> <label>Мин. % <input id="percent" type="number" min="1" max="100" value="60" style="width:65px"></label>
<div>ROI: <label>X1 <input id="x1" type="number" min="0" max="319" value="80" style="width:65px"></label> <label>Y1 <input id="y1" type="number" min="0" max="239" value="60" style="width:65px"></label> <label>X2 <input id="x2" type="number" min="1" max="320" value="240" style="width:65px"></label> <label>Y2 <input id="y2" type="number" min="1" max="240" value="180" style="width:65px"></label></div><p>Можно выделить область мышью на кадре.</p></div>
<canvas id="view" width="320" height="240"></canvas>
<p id="status">Ожидание первого кадра...</p>
<div class="stats">
<div><small>Выходное изображение</small><b id="out">320 × 240</b></div>
<div><small>Исходное разрешение</small><b id="src">—</b></div>
<div><small>USB: принятые JPEG / с</small><b id="usb">—</b></div>
<div><small>CV: обработка / с</small><b id="cv">—</b></div>
<div><small>Декодирование</small><b id="decode">—</b></div>
<div><small>Масштабирование</small><b id="resize">—</b></div>
<div><small>Алгоритм CV</small><b id="algo">—</b></div><div><small>Объекты / центр</small><b id="objects">—</b></div><div><small>Свободная PSRAM</small><b id="ram">—</b></div>
<div><small>USB: запрошенный FPS</small><b id="requested">—</b></div>
</div>
<button id="pause">Пауза просмотра</button>
<footer>GRAY8: один байт на пиксель; Color ROI: RGB888, три байта. Браузер только отображает готовый массив, а ESP32 декодирует JPEG. Пауза останавливает HTTP-запросы, но не USB-камеру и не CV.</footer>
</main>
<script>
const $ = id => document.getElementById(id);
const canvas = $('view'), ctx = canvas.getContext('2d');
let rgba = ctx.createImageData(canvas.width, canvas.height);
let lastId = '', paused = false;
$('mode').onchange=()=>{ $('arucoControls').hidden=$('mode').value!=='10'; $('colorControls').hidden=$('mode').value!=='11'; };
let dragStart=null;
function xy(e){const r=canvas.getBoundingClientRect();return [Math.max(0,Math.min(canvas.width,Math.round((e.clientX-r.left)*canvas.width/r.width))),Math.max(0,Math.min(canvas.height,Math.round((e.clientY-r.top)*canvas.height/r.height)))];}
canvas.style.touchAction='none';
canvas.onpointerdown=e=>{if($('mode').value==='11'){dragStart=xy(e);canvas.setPointerCapture(e.pointerId);}};
canvas.onpointerup=e=>{if(!dragStart)return;const q=xy(e),p=dragStart;dragStart=null; if(p[0]===q[0]||p[1]===q[1])return; $('x1').value=Math.min(p[0],q[0]);$('x2').value=Math.max(p[0],q[0]);$('y1').value=Math.min(p[1],q[1]);$('y2').value=Math.max(p[1],q[1]);};
canvas.onpointercancel=()=>{dragStart=null;};
$('level').oninput=()=> $('levelLabel').textContent=$('level').value;
$('pause').onclick = () => {
  paused = !paused;
  $('pause').textContent = paused ? 'Продолжить просмотр' : 'Пауза просмотра';
  if (paused) $('status').textContent = 'Просмотр приостановлен';
};
function metrics(h) {
  $('algo').textContent = (h.get('X-Algorithm-MS') || '—') + ' мс' + (h.get('X-CV-OK')==='0'?' (ошибка)':'');
  $('objects').textContent = (h.get('X-Objects') || '—') + ' / ' + (h.get('X-Center') || '—');
  const col=h.get('X-Color'); if(col){const a=col.split(',');$('objects').textContent='Цвет: '+a[0]+'% · '+(h.get('X-CV-OK')==='0'?'ошибка':a[1]==='1'?'YES':'NO');}
  const markers=h.get('X-Markers');if(markers && h.get('X-CV-Mode')==='10'){const m=JSON.parse(markers);$('objects').textContent=m.length+' · ID: '+m.map(x=>x[0]).join(', ');}
  $('src').textContent = h.get('X-Source-Size') || '—';
  $('usb').textContent = h.get('X-USB-FPS') || '—';
  $('cv').textContent = h.get('X-CV-FPS') || '—';
  $('decode').textContent = (h.get('X-Decode-MS') || '—') + ' мс';
  $('resize').textContent = (h.get('X-Resize-MS') || '—') + ' мс';
  $('ram').textContent = (h.get('X-PSRAM-KB') || '—') + ' КиБ';
  $('requested').textContent = h.get('X-Camera-FPS-Requested') || '—';
}
async function refresh() {
  const start = performance.now();
  if (!paused) {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 3000);
    try {
      const params=new URLSearchParams({after:lastId,mode:$('mode').value,level:$('level').value});
      if($('mode').value==='10')params.set('dict',$('dict').value);
      if($('mode').value==='11')for(const k of ['color','percent','x1','y1','x2','y2'])params.set(k,$(k).value);
      const response = await fetch('/gray?'+params.toString(),
        {cache:'no-store', signal:controller.signal});
      if (response.status === 204) {
        metrics(response.headers);
      } else if (response.ok) {
        const w = Number(response.headers.get('X-Width'));
        const h = Number(response.headers.get('X-Height'));
        const gray = new Uint8Array(await response.arrayBuffer());
        const channels=Number(response.headers.get('X-Channels')||1);
        if (w <= 0 || h <= 0 || ![1,3].includes(channels) || gray.length !== w*h*channels) throw Error('Неполный кадр');
        if (canvas.width !== w || canvas.height !== h) {
          canvas.width = w; canvas.height = h; rgba = ctx.createImageData(w,h);
        }
        for (let i=0,j=0; i<gray.length; i+=channels,j+=4) {
          rgba.data[j]=gray[i]; rgba.data[j+1]=gray[i+(channels===3?1:0)]; rgba.data[j+2]=gray[i+(channels===3?2:0)];
          rgba.data[j+3] = 255;
        }
        if (!paused) {
          ctx.putImageData(rgba,0,0);
          const box=response.headers.get('X-Box'), center=response.headers.get('X-Center');
          ctx.strokeStyle='#00e5ff'; ctx.lineWidth=1.5;
          if(box) { const b=box.split(',').map(Number); ctx.strokeRect(b[0],b[1],b[2],b[3]); }
          if(center) { const [x,y]=center.split(',').map(Number); ctx.beginPath(); ctx.moveTo(x-6,y);ctx.lineTo(x+6,y);ctx.moveTo(x,y-6);ctx.lineTo(x,y+6);ctx.stroke(); }
          const markers=JSON.parse(response.headers.get('X-Markers')||'[]');
          ctx.strokeStyle='#00ff99';ctx.fillStyle='#00ff99';ctx.font='12px sans-serif';
          for(const m of markers){ctx.beginPath();ctx.moveTo(m[3],m[4]);for(let k=5;k<=9;k+=2)ctx.lineTo(m[k],m[k+1]);ctx.closePath();ctx.stroke();ctx.beginPath();ctx.arc(m[1],m[2],3,0,Math.PI*2);ctx.fill();ctx.fillText('ID '+m[0],m[3],Math.max(12,m[4]-4));}
          const roi=response.headers.get('X-ROI'), col=response.headers.get('X-Color');
          if(roi && col){const [x1,y1,x2,y2]=roi.split(',').map(Number);const a=col.split(',');ctx.strokeStyle=a[1]==='1'?'#00ff99':'#ffcc33';ctx.strokeRect(x1,y1,x2-x1,y2-y1);ctx.fillStyle=ctx.strokeStyle;ctx.fillText(a[0]+'%',x1,Math.max(12,y1-4));}
          lastId = response.headers.get('X-Frame-Id') || '';
          $('out').textContent = w+' × '+h;
          $('status').textContent = 'Кадр '+lastId+' · '+gray.length+' байт · режим '+response.headers.get('X-CV-Mode');
          metrics(response.headers);
        }
      } else {
        const msg = await response.text();
        lastId = '';
        if (!paused) $('status').textContent = 'Ожидание: '+msg;
      }
    } catch(e) {
      lastId = '';
      if (!paused) $('status').textContent = 'Нет полного кадра: '+e.message;
    } finally { clearTimeout(timeout); }
  }
  // No overlapping requests; at most 5 HTTP requests per second.
  setTimeout(refresh, Math.max(0, 200-(performance.now()-start)));
}
refresh();
</script>
</body></html>)HTML";
