// JavaScript injected into pages. Everything here that talks to the browser runs in the
// isolated world "wisdom-ui": page scripts cannot read it, call it or see the message handler.
#pragma once

namespace W {
namespace JS {

inline const char* kWorld = "wisdom-ui";

// Global Privacy Control (main world, document start): tells sites not to sell or share data.
inline const char* kGpc = R"JS(
try { Object.defineProperty(Navigator.prototype, 'globalPrivacyControl', { get: function () { return true; }, configurable: true }); } catch (e) {}
)JS";


// Fingerprint hardening (main world, document start): coarsens values trackers combine into a stable ID.
// Deliberately gentle so ordinary sites keep working: rounded CPU count, tiny canvas read-back noise
// (seeded per site and session), 100 microsecond timer rounding.
inline const char* kFp = R"JS(
(function () {
  try {
    const seed = (function () { let h = 2166136261 >>> 0; const o = String(location.origin) + String(Math.floor(performance.timeOrigin / 3600000));
      for (let i = 0; i < o.length; i++) { h ^= o.charCodeAt(i); h = Math.imul(h, 16777619) >>> 0; } return h || 1; })();
    function rng(n) { let x = (seed + n * 2654435761) >>> 0; x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x; }
    Object.defineProperty(Navigator.prototype, 'hardwareConcurrency', { get: function () { return 4; }, configurable: true });
    try { Object.defineProperty(Navigator.prototype, 'deviceMemory', { get: function () { return 8; }, configurable: true }); } catch (e) {}
    function noisy(img) { const d = img.data; for (let k = 0; k < 6 && d.length > 8; k++) { const i = (rng(k) % (d.length >> 2)) << 2; d[i + (k % 3)] ^= 1; } return img; }
    const gid = CanvasRenderingContext2D.prototype.getImageData;
    CanvasRenderingContext2D.prototype.getImageData = function () { return noisy(gid.apply(this, arguments)); };
    function scrub(c) { try { if (c.width * c.height < 16 || c.width * c.height > 4000000) return; const x = c.getContext('2d'); if (!x) return;
      const im = gid.call(x, 0, 0, Math.min(c.width, 64), Math.min(c.height, 64)); noisy(im); x.putImageData(im, 0, 0); } catch (e) {} }
    ['toDataURL', 'toBlob'].forEach(function (n) { const o = HTMLCanvasElement.prototype[n];
      HTMLCanvasElement.prototype[n] = function () { try { if (this.getContext && this.__wc !== false) { const t = document.createElement('canvas'); t.width = this.width; t.height = this.height;
        const tx = t.getContext('2d'); if (tx && this.width && this.height) { tx.drawImage(this, 0, 0); scrub(t); return o.apply(t, arguments); } } } catch (e) {} return o.apply(this, arguments); }; });
    const now = performance.now.bind(performance);
    performance.now = function () { return Math.floor(now() * 10) / 10; };
  } catch (e) {}
})();
)JS";

// Detects sign-in forms and captures a submitted password so Wisdom can offer to save it.
// Nothing is ever filled without the person choosing it.
inline const char* kForms = R"JS(
(function () {
  if (window.__wFW) return; window.__wFW = true;
  const post = function (m) { try { window.webkit.messageHandlers.wisdom.postMessage(m); } catch (e) {} };
  const visible = function (i) { return !!(i.offsetParent || i.getClientRects().length); };
  const pwFields = function () { return Array.prototype.filter.call(document.querySelectorAll('input[type=password]'), visible); };
  function userField(pw) {
    const scope = pw.form || document;
    let best = null;
    Array.prototype.forEach.call(scope.querySelectorAll('input'), function (c) {
      const t = (c.type || 'text').toLowerCase();
      if (c !== pw && ['text', 'email', 'tel'].indexOf(t) >= 0 && visible(c) &&
          (c.compareDocumentPosition(pw) & Node.DOCUMENT_POSITION_FOLLOWING)) best = c;
    });
    return best;
  }
  let announced = false, lastSent = '';
  function announce() {
    if (pwFields().length) { if (!announced) { announced = true; post({ t: 'login-form', origin: location.origin }); } }
    else announced = false;
  }
  function capture(pw) {
    if (!pw || !pw.value) return;
    const u = userField(pw);
    const key = location.origin + '\n' + (u ? u.value : '') + '\n' + pw.value;
    if (key === lastSent) return; lastSent = key;
    post({ t: 'save-pw', origin: location.origin, user: u ? u.value : '', pass: pw.value });
  }
  document.addEventListener('submit', function (e) {
    const f = e.target; capture(f && f.querySelector ? f.querySelector('input[type=password]') : null);
  }, true);
  document.addEventListener('click', function (e) {
    const b = e.target && e.target.closest ? e.target.closest('button,input[type=submit],[role=button]') : null;
    if (!b) return; const p = pwFields(); if (p.length === 1) capture(p[0]);
  }, true);
  document.addEventListener('keydown', function (e) {
    if (e.key === 'Enter' && e.target && e.target.type === 'password') capture(e.target);
    if (e.key === 'Backspace' && window.__wBackspace && !e.target.isContentEditable &&
        !/^(INPUT|TEXTAREA|SELECT)$/.test(e.target.tagName) && !e.ctrlKey && !e.altKey && !e.metaKey) {
      e.preventDefault(); post({ t: 'back' });
    }
  }, true);
  try { new MutationObserver(announce).observe(document.documentElement, { childList: true, subtree: true }); } catch (e) {}
  announce();
  window.__wisdomFill = function (user, pass) {
    const pw = pwFields()[0]; if (!pw) return false;
    const setter = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value').set;
    const set = function (el, v) { setter.call(el, v); el.dispatchEvent(new Event('input', { bubbles: true })); el.dispatchEvent(new Event('change', { bubbles: true })); };
    const u = userField(pw); if (u && user) set(u, user); set(pw, pass); return true;
  };
})();
)JS";

// Hide Elements picker. Posts {t:'hide', host, selector} and hides it at once.
inline const char* kPicker = R"JS(
(function () {
  if (window.__wPick) { window.__wPick.stop(); return; }
  const box = document.createElement('div');
  box.style.cssText = 'position:fixed;z-index:2147483647;pointer-events:none;border:2px solid #4f7cff;background:rgba(79,124,255,.18);border-radius:3px;display:none';
  const tip = document.createElement('div');
  tip.style.cssText = 'position:fixed;z-index:2147483647;pointer-events:none;left:50%;top:12px;transform:translateX(-50%);background:#14161c;color:#fff;font:13px system-ui,sans-serif;padding:7px 14px;border-radius:9px;box-shadow:0 4px 18px rgba(0,0,0,.45)';
  tip.textContent = 'Click what to hide · Shift-click hides every element like it · Esc cancels';
  document.documentElement.append(box, tip);
  let cur = null;
  const esc = function (s) { return CSS.escape(s); };
  const uniq = function (s) { try { return document.querySelectorAll(s).length === 1; } catch (e) { return false; } };
  const okCls = function (c) { return !/^\d/.test(c) && !/[:]/.test(c) && c.length < 40; };
  function pathSel(el) {
    if (el.id && uniq('#' + esc(el.id))) return '#' + esc(el.id);
    const parts = []; let n = el;
    while (n && n.nodeType === 1 && n !== document.documentElement && parts.length < 6) {
      let p = n.tagName.toLowerCase();
      if (n.id) { parts.unshift('#' + esc(n.id)); break; }
      const cls = Array.prototype.filter.call(n.classList, okCls).slice(0, 2);
      if (cls.length) p += '.' + cls.map(esc).join('.');
      const sib = n.parentElement ? Array.prototype.filter.call(n.parentElement.children, function (x) { return x.tagName === n.tagName; }) : [];
      if (sib.length > 1) p += ':nth-of-type(' + (sib.indexOf(n) + 1) + ')';
      parts.unshift(p);
      const s = parts.join(' > '); if (uniq(s)) return s;
      n = n.parentElement;
    }
    return parts.join(' > ');
  }
  function similarSel(el) {
    const cls = Array.prototype.filter.call(el.classList, okCls);
    if (cls.length) return el.tagName.toLowerCase() + '.' + cls.map(esc).join('.');
    const role = el.getAttribute('role'); if (role) return el.tagName.toLowerCase() + '[role="' + role + '"]';
    return pathSel(el);
  }
  function over(e) {
    const el = document.elementFromPoint(e.clientX, e.clientY);
    if (!el || el === document.documentElement || el === document.body) { box.style.display = 'none'; cur = null; return; }
    cur = el; const r = el.getBoundingClientRect();
    box.style.cssText += ';display:block;left:' + r.left + 'px;top:' + r.top + 'px;width:' + r.width + 'px;height:' + r.height + 'px';
  }
  function click(e) {
    e.preventDefault(); e.stopPropagation(); e.stopImmediatePropagation();
    if (!cur) return;
    const selector = e.shiftKey ? similarSel(cur) : pathSel(cur);
    const st = document.createElement('style'); st.setAttribute('data-wisdom-hide', '1');
    st.textContent = selector + '{display:none!important}'; document.documentElement.appendChild(st);
    try { window.webkit.messageHandlers.wisdom.postMessage({ t: 'hide', host: location.hostname, selector: selector }); } catch (x) {}
    stop();
  }
  function key(e) { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); stop(); } }
  function stop() {
    document.removeEventListener('mousemove', over, true); document.removeEventListener('click', click, true);
    document.removeEventListener('keydown', key, true); document.removeEventListener('mousedown', swallow, true);
    box.remove(); tip.remove(); window.__wPick = null;
  }
  function swallow(e) { e.preventDefault(); e.stopPropagation(); }
  document.addEventListener('mousemove', over, true); document.addEventListener('click', click, true);
  document.addEventListener('keydown', key, true); document.addEventListener('mousedown', swallow, true);
  window.__wPick = { stop: stop };
})();
)JS";

// Reader mode. Call as: __wReader({dark:bool,font:'serif'|'sans',size:19}) -> true when an article was found.
inline const char* kReader = R"JS(
(function (o) {
  function score(el) {
    let t = 0;
    Array.prototype.forEach.call(el.querySelectorAll(':scope > p, :scope > div > p, :scope > section > p'), function (p) {
      const l = p.textContent.trim().length; if (l > 60) t += Math.min(l, 300);
    });
    return t;
  }
  const art = document.querySelector('article');
  const cands = art ? [art] : Array.prototype.slice.call(document.querySelectorAll('main, section, div'));
  let best = null, bs = 0;
  cands.forEach(function (c) { const s = score(c); if (s > bs) { bs = s; best = c; } });
  if (!best || bs < 150) return false;
  const og = document.querySelector('meta[property="og:title"]');
  const title = (og && og.content) || (document.querySelector('h1') || {}).textContent || document.title;
  const site = location.hostname.replace(/^www\./, '');
  const clone = best.cloneNode(true);
  clone.querySelectorAll('script,style,nav,aside,footer,form,iframe,noscript,button,svg,[aria-hidden=true],.ad,.ads,.advert,.share,.social,.related,.comments,[class*=newsletter],[class*=promo],[class*=cookie]').forEach(function (n) { n.remove(); });
  clone.querySelectorAll('*').forEach(function (n) {
    Array.prototype.slice.call(n.attributes).forEach(function (a) {
      if (/^on/.test(a.name) || a.name === 'style' || a.name === 'class' || a.name === 'id') n.removeAttribute(a.name);
      if (a.name === 'href' && /^\s*javascript:/i.test(a.value)) n.removeAttribute('href');
    });
  });
  clone.querySelectorAll('img').forEach(function (i) { if (i.dataset && i.dataset.src && !i.getAttribute('src')) i.src = i.dataset.src; i.removeAttribute('srcset'); i.removeAttribute('loading'); });
  const h1 = clone.querySelector('h1'); if (h1) h1.remove();
  const bg = o.dark ? '#16181d' : '#fbfaf7', fg = o.dark ? '#d8dae0' : '#1c1c1c', ln = o.dark ? '#8fb0ff' : '#2a5bd7';
  const ff = o.font === 'sans' ? 'system-ui,-apple-system,"Segoe UI",sans-serif' : 'Georgia,"Iowan Old Style","Noto Serif",serif';
  document.documentElement.innerHTML = '';
  const head = document.createElement('head'), body = document.createElement('body');
  const meta = document.createElement('meta'); meta.name = 'viewport'; meta.content = 'width=device-width,initial-scale=1'; head.appendChild(meta);
  const st = document.createElement('style');
  st.textContent = 'body{margin:0;background:' + bg + ';color:' + fg + ';font:' + o.size + 'px/1.7 ' + ff + '}' +
    'main{max-width:42em;margin:0 auto;padding:6vh 22px 12vh}h1.t{font-size:1.9em;line-height:1.25;margin:0 0 .2em}' +
    '.s{opacity:.6;font:14px system-ui,sans-serif;margin-bottom:2.2em}a{color:' + ln + '}img,video{max-width:100%;height:auto;border-radius:6px}' +
    'figure{margin:1.4em 0}figcaption{font-size:.8em;opacity:.65}pre,code{font-size:.85em}pre{overflow:auto;padding:12px;background:rgba(127,127,127,.12);border-radius:6px}' +
    'blockquote{margin:1.2em 0;padding-left:1em;border-left:3px solid rgba(127,127,127,.4);opacity:.9}table{border-collapse:collapse;max-width:100%;display:block;overflow:auto}td,th{border:1px solid rgba(127,127,127,.3);padding:4px 8px}';
  head.appendChild(st);
  const main = document.createElement('main'), t = document.createElement('h1'), s = document.createElement('div');
  t.className = 't'; t.textContent = String(title).trim(); s.className = 's'; s.textContent = site + ' · reading mode';
  main.append(t, s, clone); body.appendChild(main);
  document.documentElement.append(head, body);
  window.scrollTo(0, 0); return true;
})
)JS";

// Dynamic settings + dark pages. %CFG% is replaced by a JSON object:
// {all:bool, hosts:[...], except:[...], backspace:bool}
inline const char* kDynamic = R"JS(
(function () {
  const C = %CFG%;
  window.__wBackspace = !!C.backspace;
  const h = location.hostname;
  const on = C.except.indexOf(h) >= 0 ? false : (C.all || C.hosts.indexOf(h) >= 0);
  if (!on || window.top !== window) return;
  function lum(c) {
    const m = c.match(/[\d.]+/g); if (!m || m.length < 3) return 1;
    const a = m.length > 3 ? parseFloat(m[3]) : 1; if (a === 0) return -1;
    return (0.2126 * m[0] + 0.7152 * m[1] + 0.0722 * m[2]) / 255;
  }
  function apply() {
    if (document.querySelector('style[data-wisdom-dark]')) return;
    let l = lum(getComputedStyle(document.body || document.documentElement).backgroundColor);
    if (l < 0) l = lum(getComputedStyle(document.documentElement).backgroundColor);
    if (l < 0) l = 1;
    if (l < 0.45) return;  // the page is already dark
    const s = document.createElement('style'); s.setAttribute('data-wisdom-dark', '1');
    s.textContent = 'html{filter:invert(.92) hue-rotate(180deg)!important;background:#fff!important}' +
      'img,video,picture,canvas,iframe,svg image,[style*="background-image"]{filter:invert(1) hue-rotate(180deg)!important}';
    (document.head || document.documentElement).appendChild(s);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', apply); else apply();
})();
)JS";

// Finds the video to float. Evaluated in the main world; returns JSON text or "".
inline const char* kVideoInfo = R"JS(
(function () {
  const vs = Array.prototype.filter.call(document.querySelectorAll('video'), function (v) { return v.readyState > 0; });
  vs.sort(function (a, b) { return (b.paused ? 0 : 1) - (a.paused ? 0 : 1) || (b.videoWidth * b.videoHeight) - (a.videoWidth * a.videoHeight); });
  const v = vs[0]; if (!v) return '';
  return JSON.stringify({ src: v.currentSrc || v.src || '', t: v.currentTime, paused: v.paused, w: v.videoWidth, h: v.videoHeight });
})()
)JS";

// Used inside a floating window that re-opened the page: leave only the video, filling the window.
inline const char* kVideoOnly = R"JS(
(function (t) {
  function go() {
    const vs = Array.prototype.filter.call(document.querySelectorAll('video'), function (v) { return v.videoWidth > 0 || v.readyState > 0; });
    vs.sort(function (a, b) { return (b.videoWidth * b.videoHeight) - (a.videoWidth * a.videoHeight); });
    const v = vs[0]; if (!v) return false;
    const st = document.createElement('style');
    st.textContent = 'html,body{background:#000!important;overflow:hidden!important}body>*{visibility:hidden!important}' +
      'video{visibility:visible!important;position:fixed!important;inset:0!important;width:100vw!important;height:100vh!important;max-width:none!important;z-index:2147483647!important;object-fit:contain!important;background:#000!important}';
    document.documentElement.appendChild(st);
    try { v.currentTime = t; v.controls = true; v.play(); } catch (e) {}
    return true;
  }
  let n = 0; const iv = setInterval(function () { if (go() || ++n > 40) clearInterval(iv); }, 250);
})
)JS";

}  // namespace JS
}  // namespace W
