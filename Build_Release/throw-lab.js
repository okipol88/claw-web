// Optional local instrumentation. The engine is authoritative for velocity,
// charge, collision geometry and actual impact displacement.
(() => {
  if (new URLSearchParams(location.search).get('debug') !== '1') return;
  const game = document.getElementById('gameContainer');
  const screen = document.getElementById('canvas');
  const overlay = document.createElement('canvas');
  overlay.style.cssText = 'position:absolute;pointer-events:none;z-index:11';
  const ctx = overlay.getContext('2d');
  const panel = document.createElement('div');
  panel.id = 'throw-lab';
  panel.innerHTML = `
    <style>
      #throw-lab{position:absolute;top:8px;right:8px;z-index:12;color:#f8fafc;background:#0a1422eb;
        font:12px/1.5 monospace;border:1px solid #526277;border-radius:8px;padding:8px 11px;
        max-width:calc(100% - 40px);text-align:left;user-select:none;touch-action:manipulation}
      #throw-lab summary{cursor:pointer;color:#79e8d2;font-weight:bold}
      #throw-lab button{font:inherit;color:white;background:#27384d;padding:3px 8px;
        margin:4px 0;border-radius:4px;border:1px solid #4f657c;cursor:pointer}
      #throw-lab button[aria-pressed=true]{background:#176158;border-color:#79e8d2}
      #throw-lab input{accent-color:#79e8d2;width:96px;vertical-align:middle}
      #throw-lab output{color:#ffd37a}
    </style>
    <details open><summary>THROW LAB · v10</summary>
      <div id="tl-frame"></div><div id="tl-last">No throw yet</div>
      <label>Max <input type="range" min="3" max="6" step=".1" value="4.5">
        <output>4.5×</output></label><br>
      <button data-rate="1">1×</button> <button data-rate=".25">¼×</button>
      <button data-rate="0">Pause</button> <button data-rate="-1">Step</button>
      <div>Air arc · ignores obstacles</div>
    </details>`;
  game.append(overlay, panel);
  const frame = panel.querySelector('#tl-frame');
  const last = panel.querySelector('#tl-last');
  const slider = panel.querySelector('input');
  let rate = 1, steps = 0, flight, originX, originY, charge;
  const buttons = panel.querySelectorAll('button');
  function setRate(n) {
    rate = Math.max(0, n);
    steps = n < 0 ? steps + 1 : 0;
    buttons.forEach(b => b.setAttribute('aria-pressed', Number(b.dataset.rate) === rate));
  }
  buttons.forEach(b => b.onclick = () => { setRate(Number(b.dataset.rate)); screen.focus(); });
  slider.oninput = () => {
    window.throwLab.maximum = Number(slider.value);
    panel.querySelector('output').value = Number(slider.value).toFixed(1) + '×';
  };
  slider.onpointerup = () => screen.focus();
  // Consume arrow keys before the game's global keyboard bridge.
  window.addEventListener('keydown', e => {
    if (e.target !== slider || !e.key.startsWith('Arrow')) return;
    e.stopImmediatePropagation();
    e.preventDefault();
    if (e.key === 'ArrowLeft' || e.key === 'ArrowDown') slider.stepDown();
    else slider.stepUp();
    slider.oninput();
  }, true);
  for (const type of ['pointerdown','pointerup','mousedown','mouseup','click','touchstart','touchend']) {
    panel.addEventListener(type, e => e.stopPropagation());
  }
  function fit() {
    const rect = screen.getBoundingClientRect(), parent = game.getBoundingClientRect();
    Object.assign(overlay.style, {left:rect.left-parent.left+'px', top:rect.top-parent.top+'px',
      width:rect.width+'px', height:rect.height+'px'});
  }
  new ResizeObserver(fit).observe(screen);
  window.addEventListener('resize', fit);
  window.throwLab = {
    maximum: 4.5,
    rate() {
      if (steps) { --steps; return -1; }
      return rate;
    },
    reset() {
      setRate(1);
      panel.hidden = overlay.hidden = true;
      flight = null;
      last.textContent = 'No throw yet';
    },
    begin(x, y, w, h, image, ms, full) {
      if (panel.hidden) {
        panel.hidden = overlay.hidden = false;
        fit();
      }
      if (overlay.width !== w || overlay.height !== h) {
        overlay.width = w;
        overlay.height = h;
      }
      ctx.clearRect(0, 0, w, h);
      originX = x;
      originY = y;
      charge = Math.floor(ms * 100 / full);
      frame.textContent = 'Charge ' + charge + '% · Frame ' + image;
    },
    arc(x, y, vx, lift, gravity) {
      ctx.fillStyle = '#ffdb72';
      for (let i = 0; i <= 25; ++i) {
        const t = i / 30;
        ctx.fillRect(x-originX+vx*t-1, y-originY-lift*t+gravity*t*t/2-1, 3, 3);
      }
    },
    body(id, pos, x, y, w, h, hp, label) {
      x -= originX;
      y -= originY;
      ctx.strokeStyle = label === 'Claw' ? '#60ebcf' : '#ffba6b';
      ctx.strokeRect(x+.5,y+.5,w,h);
      const name = label.replace(/EnemyAI|AIState|State|Component/g,'') || 'Enemy';
      const text = name + (hp >= 0 ? ' '+hp+' HP' : '');
      ctx.font = 'bold 10px monospace';
      ctx.fillStyle = '#07121ee6';
      ctx.fillRect(x,y-14,ctx.measureText(text).width+6,13);
      ctx.fillStyle = ctx.strokeStyle;
      ctx.fillText(text,x+3,y-4);
      if (flight && flight.id === id)
        last.textContent = flight.tag + Math.round(Math.abs(pos-flight.x)) + ' px';
    },
    release(id, x, ms, tossed) {
      flight = {id, x, tag: tossed ? 'Throw '+ms+' ms · ' : 'Drop · '};
    },
    land(id, distance, damage, hp) {
      if (!flight || id !== flight.id) return;
      last.textContent = flight.tag + Math.round(distance) + ' px' +
        (damage ? ' · '+Math.max(0,hp)+' HP left' : ' · keg');
      flight = null;
    }
  };
  window.throwLab.reset();
})();
