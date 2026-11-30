// Internal wisdom:// pages: new tab, settings, history, bookmarks, downloads, errors.
// Pure string generation; the browser answers the pages' wisdom://api/... calls.
#include "pages.h"
#include "shield.h"
#include <algorithm>
#include <cstring>

namespace W {

std::string apiToken;

static const char* kCss = R"CSS(
:root{color-scheme:light dark;--bg:#f6f7f9;--fg:#1b1e24;--muted:#6b7280;--card:#fff;--line:#e3e6ea;--hover:#eef0f4;--accent:%ACCENT%;--on:#fff;--shadow:0 1px 2px rgba(0,0,0,.06),0 6px 24px rgba(0,0,0,.05)}
:root[data-t=dark]{--bg:#14161b;--fg:#e6e8ec;--muted:#8b92a0;--card:#1d2027;--line:#2a2e37;--hover:#252932;--shadow:0 1px 2px rgba(0,0,0,.4),0 6px 24px rgba(0,0,0,.25)}
@media(prefers-color-scheme:dark){:root[data-t=system]{--bg:#14161b;--fg:#e6e8ec;--muted:#8b92a0;--card:#1d2027;--line:#2a2e37;--hover:#252932;--shadow:0 1px 2px rgba(0,0,0,.4),0 6px 24px rgba(0,0,0,.25)}}
*{box-sizing:border-box}html,body{margin:0}body{background:var(--bg);color:var(--fg);font:14px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,Ubuntu,sans-serif}
a{color:var(--accent);text-decoration:none}a:hover{text-decoration:underline}
button,input,select,textarea{font:inherit;color:inherit}
input[type=text],input[type=search],input[type=number],input[type=url],select,textarea{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:7px 10px;outline:none;min-width:0}
input:focus,select:focus,textarea:focus{border-color:var(--accent);box-shadow:0 0 0 3px color-mix(in srgb,var(--accent) 22%,transparent)}
button{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:6px 12px;cursor:pointer}button:hover{background:var(--hover)}
button.p{background:var(--accent);border-color:var(--accent);color:var(--on)}button.d{color:#d9453d}
.muted{color:var(--muted)}.row{display:flex;align-items:center;gap:10px}.grow{flex:1}
.sw{position:relative;width:40px;height:23px;flex:none}.sw input{opacity:0;position:absolute;inset:0;margin:0;cursor:pointer;z-index:1}
.sw i{position:absolute;inset:0;background:var(--line);border-radius:23px;transition:.15s}.sw i:after{content:"";position:absolute;left:3px;top:3px;width:17px;height:17px;border-radius:50%;background:#fff;transition:.15s;box-shadow:0 1px 3px rgba(0,0,0,.3)}
.sw input:checked+i{background:var(--accent)}.sw input:checked+i:after{transform:translateX(17px)}
@keyframes rise{from{opacity:0;transform:translateY(10px)}to{opacity:1;transform:none}}@keyframes fadein{from{opacity:0}to{opacity:1}}
body{animation:fadein .16s ease-out both}
button{transition:background .12s,transform .12s}button:active{transform:scale(.97)}
.reduce *{transition:none!important;animation:none!important}
)CSS";

static std::string cssFor() {
  std::string c = kCss; size_t p = c.find("%ACCENT%");
  std::string acc = S.str("accent"); bool ok = acc.size() == 7 && acc[0] == '#';
  for (size_t i = 1; ok && i < 7; i++) ok = isxdigit((unsigned char)acc[i]);
  c.replace(p, 8, ok ? acc : "#4f7cff");
  return c;
}

static std::string head(const std::string& title, bool api = true) {
  std::string h = "<!doctype html><html data-t=\"" + S.str("theme") + "\"" + (S.on("reduceMotion") ? " class=\"reduce\"" : "") +
    "><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>" + htmlEscape(title) + "</title><style>" + cssFor() + "</style>";
  if (api) h += "<script>const TOKEN=\"" + apiToken + "\";"
    "async function api(c,d){try{const r=await fetch('wisdom://api/'+c+'?t='+TOKEN+'&d='+encodeURIComponent(JSON.stringify(d||{})));return await r.json();}catch(e){return {error:String(e)}}}"
    "const esc=s=>String(s==null?'':s).replace(/[&<>\"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]));"
    "</script>";
  return h + "</head>";
}

// JSON safe for embedding inside <script>
static std::string jsonForScript(const J& j) {
  std::string s = j.dump(); std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '<') o += "\\u003c"; else if (s[i] == '>') o += "\\u003e"; else if (s[i] == '&') o += "\\u0026";
    else if ((unsigned char)s[i] == 0xE2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80 && ((unsigned char)s[i + 2] == 0xA8 || (unsigned char)s[i + 2] == 0xA9)) { o += (unsigned char)s[i + 2] == 0xA8 ? "\\u2028" : "\\u2029"; i += 2; }
    else o += s[i];
  }
  return o;
}

static std::string q(const std::string& query, const std::string& key) {
  size_t s = 0;
  while (s <= query.size()) {
    size_t e = query.find('&', s); if (e == std::string::npos) e = query.size();
    std::string part = query.substr(s, e - s); size_t eq = part.find('=');
    if (part.substr(0, eq) == key) return eq == std::string::npos ? "" : urlDecode(part.substr(eq + 1));
    s = e + 1;
  }
  return "";
}

// ================= New tab =================
static std::string newTab() {
  std::string bg = S.str("newTabBackground"), css;
  std::string acc = S.str("accent");
  if (bg == "color") css = "body{background:" + htmlEscape(S.str("newTabColor")) + "}";
  else if (bg == "gradient") css = "body{background:radial-gradient(1200px 700px at 15% 10%,color-mix(in srgb," + acc + " 35%,transparent),transparent),radial-gradient(900px 600px at 90% 90%,color-mix(in srgb," + acc + " 22%,#7a4bff 20%),transparent),var(--bg)}";
  else if (bg == "image" && !S.str("newTabImage").empty()) css = "body{background:var(--bg) url(wisdom://bg) center/cover fixed no-repeat}";
  // tiles: bookmarks without folders first, then most visited
  J tiles = J::arr(); std::vector<std::string> seen;
  auto add = [&](const std::string& url, const std::string& title) {
    std::string h = hostOf(url); if (h.empty() || std::find(seen.begin(), seen.end(), h) != seen.end() || tiles.a.size() >= 12) return;
    seen.push_back(h); J t = J::obj(); t["url"] = url; t["title"] = title.empty() ? h : title; t["host"] = h; tiles.push(t);
  };
  if (S.on("newTabTiles")) {
    for (auto& b : BM.items) if (b.folder.empty()) add(b.url, b.title);
    std::vector<const HistEntry*> v; for (auto& h : Hist.items) v.push_back(&h);
    std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->visits > b->visits; });
    for (auto* h : v) add(h->url, h->title);
  }
  J cfg = J::obj(); cfg["tiles"] = tiles; cfg["engine"] = searchUrl(S.str("searchEngine"), "\x01"); cfg["clock"] = S.on("newTabClock");
  cfg["engineName"] = S.str("searchEngine");
  std::string h = head("New Tab") + "<style>" + css + R"CSS(
body{min-height:100vh;display:flex;flex-direction:column;align-items:center;padding:0 20px}
#clock{margin-top:13vh;font-size:64px;font-weight:200;letter-spacing:-2px;animation:rise .5s cubic-bezier(.2,0,0,1) both}#date{color:var(--muted);margin-bottom:26px;animation:rise .5s .05s cubic-bezier(.2,0,0,1) both}
form{width:min(620px,92vw);animation:rise .5s .1s cubic-bezier(.2,0,0,1) both}form input{width:100%;font-size:17px;padding:14px 20px;border-radius:30px;box-shadow:var(--shadow)}
#tiles{display:grid;grid-template-columns:repeat(auto-fill,96px);gap:14px 18px;justify-content:center;margin:46px 0 40px;width:min(760px,94vw)}
.t{display:flex;flex-direction:column;align-items:center;gap:7px;color:var(--fg);padding:10px 4px;border-radius:14px;text-decoration:none!important;animation:rise .45s cubic-bezier(.2,0,0,1) both;transition:background .15s,transform .15s}.t:hover{background:color-mix(in srgb,var(--card) 80%,transparent);transform:translateY(-2px)}.t:active{transform:scale(.97)}
.t:nth-child(1){animation-delay:.14s}.t:nth-child(2){animation-delay:.18s}.t:nth-child(3){animation-delay:.22s}.t:nth-child(4){animation-delay:.26s}.t:nth-child(5){animation-delay:.30s}.t:nth-child(6){animation-delay:.34s}.t:nth-child(n+7){animation-delay:.38s}
.ic{width:50px;height:50px;border-radius:14px;background:var(--card);box-shadow:var(--shadow);display:grid;place-items:center;font-weight:600;font-size:20px;color:var(--accent);overflow:hidden}.ic img{width:28px;height:28px}
.t span{font-size:12px;max-width:92px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#priv{position:fixed;bottom:14px;color:var(--muted);font-size:12px}
</style><body><div id="clock"></div><div id="date" class="muted"></div>
<form id="f"><input id="q" type="text" placeholder="Search or enter address" autofocus autocomplete="off" spellcheck="false"></form>
<div id="tiles"></div><div id="priv">No trackers · no telemetry · nothing leaves this device unless you ask</div>
<script>
const C=)CSS" + jsonForScript(cfg) + R"CSS(;
function tick(){if(!C.clock)return;const d=new Date();document.getElementById('clock').textContent=d.toLocaleTimeString([], {hour:'2-digit',minute:'2-digit'});document.getElementById('date').textContent=d.toLocaleDateString([], {weekday:'long',month:'long',day:'numeric'});}
tick();if(C.clock)setInterval(tick,15000);
document.getElementById('f').onsubmit=e=>{e.preventDefault();const v=document.getElementById('q').value.trim();if(v)api('go',{input:v});};
document.getElementById('tiles').innerHTML=C.tiles.map(t=>'<a class="t" href="'+esc(t.url)+'"><div class="ic"><img src="wisdom://favicon/'+esc(t.host)+'" onerror="this.remove()" alt=""><b>'+esc((t.title||'?')[0].toUpperCase())+'</b></div><span>'+esc(t.title)+'</span></a>').join('');
document.querySelectorAll('.ic').forEach(i=>{const im=i.querySelector('img');if(im)im.onload=()=>{i.querySelector('b').remove()}});
</script></body></html>)CSS";
  return h;
}

// ================= Settings =================
struct Opt { const char* sec; const char* key; const char* type; const char* label; const char* desc; const char* extra; };

static const Opt kOpts[] = {
  {"General", "startWith", "select", "When Wisdom starts", "", "Restore last session=restore|Open a new tab=newtab|Open my home page=home"},
  {"General", "homePage", "text", "Home page", "Used by Home and by 'Open my home page'.", ""},
  {"General", "confirmQuit", "bool", "Ask before quitting", "", ""},
  {"General", "keepWindowOnLastClose", "bool", "Keep the window when its last tab closes", "A new tab opens instead of quitting.", ""},
  {"Appearance", "theme", "select", "Light or dark", "Pages follow it too.", "Match the system=system|Light=light|Dark=dark"},
  {"Appearance", "accent", "color", "Accent colour", "", ""},
  {"Appearance", "tabLayout", "select", "Tabs", "", "Down the left=left|Down the right=right|Across the top=top"},
  {"Appearance", "sidebarWidth", "range", "Sidebar width", "", "160,420,10"},
  {"Appearance", "sidebarAutoHide", "bool", "Hide the sidebar until the pointer reaches the edge", "Ctrl+S also folds it away.", ""},
  {"Appearance", "roomyTabs", "bool", "Roomier tabs", "", ""},
  {"Appearance", "iconsOnly", "bool", "Icons only in the sidebar", "A slim column of site icons.", ""},
  {"Appearance", "tintChrome", "bool", "Colour the window with the space's colour", "A soft wash of the current space's colour behind the tabs and around the page.", ""},
  {"Appearance", "pageCard", "bool", "Show the page as a rounded card", "", ""},
  {"Appearance", "highContrastTabs", "bool", "High contrast tab text", "", ""},
  {"Appearance", "dimSleeping", "bool", "Dim sleeping tabs", "So you can see what is costing no memory.", ""},
  {"Appearance", "reduceMotion", "bool", "Reduce animations", "", ""},
  {"Appearance", "uiScale", "select", "Interface size", "", "Small=0.9|Normal=1|Large=1.1|Larger=1.25"},
  {"Appearance", "showBookmarksBar", "bool", "Show the bookmarks bar", "", ""},
  {"Appearance", "bookmarksBarOnlyNewTab", "bool", "Only on a new tab", "", ""},
  {"New tab", "newTabBackground", "select", "Background", "", "Plain=none|A colour=color|Gradient from your accent=gradient|A picture of your own=image"},
  {"New tab", "newTabColor", "color", "Background colour", "", ""},
  {"New tab", "newTabImage", "image", "Background picture", "Stays on this computer.", ""},
  {"New tab", "newTabTiles", "bool", "Site tiles", "Your bookmarks, then the sites you visit most.", ""},
  {"New tab", "newTabClock", "bool", "Clock", "", ""},
  {"Tabs", "sleepTabs", "bool", "Sleep tabs you are not using", "A sleeping tab frees its page process. It wakes where you left it when you click it.", ""},
  {"Tabs", "sleepMinutes", "number", "Sleep after (minutes)", "Tabs playing sound, in a call or kept awake never sleep.", "1,1440,1"},
  {"Tabs", "closeIdleHours", "number", "Close tabs you leave alone (hours, 0 = never)", "Closed tabs can be brought back with Ctrl+Shift+T. Pinned tabs stay.", "0,720,1"},
  {"Tabs", "lazyRestore", "bool", "Restored tabs cost nothing until you click them", "", ""},
  {"Tabs", "newTabPosition", "select", "New tab position", "", "At the end=end|Beside the current one=after"},
  {"Tabs", "pinsEverySpace", "bool", "Pins in every space", "", ""},
  {"Tabs", "linksFromPinsNewTab", "bool", "Links from pinned tabs open in a new tab", "", ""},
  {"Tabs", "closeGoesBack", "bool", "Closing a tab goes back to the one before", "", ""},
  {"Tabs", "middleClickClose", "bool", "Middle-click closes a tab", "", ""},
  {"Tabs", "backspaceBack", "bool", "Backspace goes back a page", "", ""},
  {"Search", "searchEngine", "select", "Search with", "", "@engines"},
  {"Search", "customEngine", "text", "Custom search address", "Use %s where the words go, e.g. https://searx.example/?q=%s", ""},
  {"Search", "shiftReturnEngine", "select", "Shift+Return searches with", "", "@engines"},
  {"Search", "searchSuggestions", "bool", "Suggestions from your search engine", "Off: nothing you type is sent anywhere until you press Return.", ""},
  {"Search", "inlinePredictions", "bool", "Finish addresses from your history", "", ""},
  {"Search", "returnTakesTop", "bool", "Return takes the top suggestion", "", ""},
  {"Search", "httpsFirst", "bool", "Try HTTPS first", "Addresses typed without a scheme use https and fall back only if the site has none.", ""},
  {"Privacy", "shield", "bool", "Block ads and trackers", "Stopped inside the engine before a request is made. Per site: the shield button in the address bar.", ""},
  {"Privacy", "blockBanners", "bool", "Hide cookie banners", "", ""},
  {"Privacy", "stripTrackers", "bool", "Remove click trackers from links", "utm_*, fbclid, gclid and others are cut from addresses you open.", ""},
  {"Privacy", "gpc", "bool", "Tell sites not to sell or share your data", "Sends the Global Privacy Control signal.", ""},
  {"Privacy", "fpProtect", "bool", "Reduce browser fingerprinting", "Rounds the reported CPU count, adds tiny noise to canvas read-back and rounds timers. Turn off if a site that draws on canvas misbehaves.", ""},
  {"Privacy", "cookies", "select", "Cookies", "", "Block third-party cookies=no-third|Allow all=all|Block all (most sites break)=none"},
  {"Privacy", "clearCookiesOnExit", "bool", "Delete cookies and site data when Wisdom quits", "You will be signed out of sites.", ""},
  {"Privacy", "clearOnExit", "bool", "Delete history and cache when Wisdom quits", "", ""},
  {"Privacy", "webrtc", "bool", "Allow WebRTC (calls, screen sharing)", "Off stops sites learning your network addresses, and breaks video calls.", ""},
  {"Privacy", "blockAutoplay", "bool", "Videos wait for a click", "", ""},
  {"Privacy", "referrerTrim", "bool", "Send a referrer only within the same site", "Stricter than other browsers. A few sites that check the referrer will not work.", ""},
  {"Privacy", "askPermissions", "bool", "Ask before a site uses camera, microphone, location or notifications", "Answers are kept per site in Site permissions.", ""},
  {"Privacy", "proxyType", "select", "Proxy", "Applies to everything, including DNS for SOCKS5. Point it at Tor (127.0.0.1:9050) for onion routing.", "None (system)=none|HTTP=http|SOCKS5=socks5"},
  {"Privacy", "proxyHost", "text", "Proxy host", "", ""},
  {"Privacy", "proxyPort", "number", "Proxy port", "", "0,65535,1"},
  {"Passwords", "savePasswords", "bool", "Offer to save passwords", "Kept in your system keyring, never in Wisdom's files. Wisdom only fills when you choose.", ""},
  {"Memory", "memoryMode", "select", "Memory use", "Lowest shares one web process between tabs (about a third of the memory with 25 tabs). Balanced gives every tab its own process, so a crashing or malicious page is better contained. Takes effect for tabs opened afterwards.", "Lowest (shared process)=lowest|Balanced (one process per tab)=balanced"},
  {"Memory", "pageCache", "bool", "Keep pages for instant Back and Forward", "Uses more memory.", ""},
  {"Memory", "hwAccel", "select", "Graphics acceleration", "Never uses software rendering. Try it if pages flicker or glitch on an old or integrated graphics chip.", "Always (recommended)=always|Never (software rendering)=never"},
  {"Memory", "smoothScroll", "bool", "Smooth scrolling", "", ""},
  {"Pages", "defaultZoom", "range", "Page zoom (%)", "Per-site zoom is remembered separately.", "50,250,10"},
  {"Pages", "minFont", "number", "Smallest text size (0 = none)", "", "0,40,1"},
  {"Pages", "darkenPages", "bool", "Darken pages that stay light", "Pages that are already dark are left alone.", ""},
  {"Pages", "spellcheck", "bool", "Correct spelling as you type", "", ""},
  {"Pages", "readerFollowsTheme", "bool", "Reading mode follows light and dark", "", ""},
  {"Pages", "readerFont", "select", "Reading mode font", "", "Serif=serif|Sans=sans"},
  {"Pages", "readerSize", "range", "Reading mode text size", "", "14,30,1"},
  {"Downloads", "askWhereToSave", "bool", "Ask where to save each file", "", ""},
  {"Downloads", "downloadDir", "text", "Save to", "Empty means your Downloads folder.", ""},
  {"Downloads", "downloadsButton", "bool", "Always show the downloads button", "", ""},
  {"Video", "floatVideoSize", "range", "Floating video width", "Ctrl+Shift+P floats the video. For always-on-top, use your window manager's menu on the little window.", "240,900,20"},
};

static std::string settingsPage(const std::string& query) {
  J opts = J::arr();
  for (auto& o : kOpts) {
    J j = J::obj(); j["sec"] = o.sec; j["key"] = o.key; j["type"] = o.type; j["label"] = o.label; j["desc"] = o.desc;
    std::string ex = o.extra;
    if (ex == "@engines") { std::string s; for (auto& e : engines()) { if (!s.empty()) s += "|"; s += e.name + "=" + e.key; } ex = s; }
    j["extra"] = ex; opts.push(j);
  }
  J vals = S.all();
  std::string h = head("Settings") + R"CSS(<style>
body{display:flex;min-height:100vh}nav{width:210px;flex:none;padding:22px 12px;position:sticky;top:0;height:100vh;overflow:auto;border-right:1px solid var(--line)}
nav h1{font-size:18px;margin:0 10px 14px}nav a{display:block;padding:7px 12px;border-radius:8px;color:var(--fg);text-decoration:none!important}nav a:hover{background:var(--hover)}nav a.on{background:color-mix(in srgb,var(--accent) 16%,transparent);color:var(--accent);font-weight:600}
main{flex:1;max-width:780px;padding:22px 34px 90px}#find{width:100%;margin-bottom:18px;padding:10px 14px}
section{margin-bottom:30px}section>h2{font-size:12px;text-transform:uppercase;letter-spacing:.08em;color:var(--muted);margin:0 0 8px 4px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;box-shadow:var(--shadow)}
.it{display:flex;align-items:center;gap:16px;padding:12px 16px;border-top:1px solid var(--line)}.it:first-child{border-top:0}
.it .l{flex:1;min-width:0}.it .l b{font-weight:500}.it .l div{color:var(--muted);font-size:12.5px;margin-top:2px}
.it input[type=text],.it input[type=number],.it select{width:230px}.it input[type=range]{width:180px;accent-color:var(--accent)}.it input[type=color]{width:46px;height:30px;padding:0;border:1px solid var(--line);border-radius:8px;background:none}
.v{width:46px;text-align:right;color:var(--muted);font-variant-numeric:tabular-nums}
table{width:100%;border-collapse:collapse}td,th{padding:8px 12px;text-align:left;border-top:1px solid var(--line)}th{color:var(--muted);font-weight:500;font-size:12px;border-top:0}
kbd{background:var(--hover);border:1px solid var(--line);border-radius:6px;padding:2px 7px;font:12px ui-monospace,monospace}
.hide{display:none!important}.note{padding:12px 16px;color:var(--muted)}.pill{display:inline-block;padding:1px 8px;border-radius:20px;background:var(--hover);font-size:12px;margin:1px 2px}
@media(max-width:760px){nav{display:none}main{padding:16px}}
</style><body><nav><h1>Settings</h1><div id="nav"></div></nav><main><input id="find" type="search" placeholder="Find a setting" autofocus><div id="out"></div></main>
<script>
const OPTS=)CSS" + jsonForScript(opts) + ";const VALS=" + jsonForScript(vals) + ";const START=" + jsonForScript(J(q(query, "s"))) + R"CSS(;
const EXTRA=['Spaces','Site shortcuts','Shortcuts','Site permissions','Saved passwords','Hide Elements','Your data','About'];
const ORDER=['General','Appearance','New tab','Tabs','Search','Site shortcuts','Privacy','Site permissions','Hide Elements','Passwords','Saved passwords','Memory','Pages','Downloads','Video','Shortcuts','Your data','About'];
function ctl(o){const v=VALS[o.key];const k=esc(o.key);
 if(o.type==='bool')return '<label class="sw"><input type="checkbox" data-k="'+k+'" '+(v?'checked':'')+'><i></i></label>';
 if(o.type==='select'){return '<select data-k="'+k+'">'+o.extra.split('|').map(p=>{const i=p.lastIndexOf('=');const n=p.slice(0,i),val=p.slice(i+1);return '<option value="'+esc(val)+'" '+(String(v)===val?'selected':'')+'>'+esc(n)+'</option>'}).join('')+'</select>';}
 if(o.type==='range'){const [a,b,s]=o.extra.split(',');return '<input type="range" data-k="'+k+'" min="'+a+'" max="'+b+'" step="'+s+'" value="'+esc(v)+'"><span class="v">'+esc(v)+'</span>';}
 if(o.type==='number'){const [a,b,s]=o.extra.split(',');return '<input type="number" data-k="'+k+'" min="'+a+'" max="'+b+'" step="'+s+'" value="'+esc(v)+'">';}
 if(o.type==='color')return '<input type="color" data-k="'+k+'" value="'+esc(v)+'">';
 if(o.type==='image')return '<span class="muted" id="imgname">'+esc(v||'None')+'</span><button data-act="pickimg">Choose…</button><button data-act="clearimg">Remove</button>';
 return '<input type="text" data-k="'+k+'" value="'+esc(v)+'">';}
function item(o){return '<div class="it" data-s="'+esc((o.label+' '+o.desc+' '+o.sec).toLowerCase())+'"><div class="l"><b>'+esc(o.label)+'</b>'+(o.desc?'<div>'+esc(o.desc)+'</div>':'')+'</div>'+ctl(o)+'</div>';}
const panels={};
function build(){const secs={};OPTS.forEach(o=>{(secs[o.sec]=secs[o.sec]||[]).push(o)});
 const names=ORDER.filter(n=>secs[n]||EXTRA.includes(n)||n==='Passwords');
 document.getElementById('nav').innerHTML=names.map(n=>'<a href="#'+esc(n)+'" data-n="'+esc(n)+'">'+esc(n)+'</a>').join('');
 document.getElementById('out').innerHTML=names.map(n=>'<section id="'+esc(n)+'" data-sec="'+esc(n)+'"><h2>'+esc(n)+'</h2><div class="card" id="c-'+esc(n.replace(/ /g,'_'))+'">'+(secs[n]?secs[n].map(item).join(''):'<div class="note">Loading…</div>')+'</div></section>').join('');
 loadPanels();}
async function loadPanels(){
 const set=(n,h)=>{const e=document.getElementById('c-'+n.replace(/ /g,'_'));if(e)e.innerHTML=h};
 let r=await api('sitesc.list');set('Site shortcuts','<div class="note">Type a shortcut then a space in the address bar, e.g. <kbd>yt cats</kbd>.</div><table>'+Object.keys(r.items||{}).map(k=>'<tr><td><kbd>'+esc(k)+'</kbd></td><td class="muted">'+esc(r.items[k])+'</td><td style="text-align:right"><button class="d" data-act="scdel" data-a="'+esc(k)+'">Remove</button></td></tr>').join('')+'</table><div class="it"><input type="text" id="scn" placeholder="shortcut" style="width:110px"><input type="text" id="scu" placeholder="https://site/search?q=%s" class="grow" style="width:auto;flex:1"><button class="p" data-act="scadd">Add</button></div>');
 r=await api('shortcuts.list');set('Shortcuts','<table><tr><th>Action</th><th>Shortcut</th><th></th></tr>'+(r.items||[]).map(s=>'<tr><td>'+esc(s.label)+'</td><td><input type="text" data-sc="'+esc(s.action)+'" value="'+esc(s.accel)+'" style="width:190px"></td><td class="muted">'+(s.accel!==s.def?'<button data-act="screset" data-a="'+esc(s.action)+'">Reset</button>':'')+'</td></tr>').join('')+'</table><div class="note">Written like &lt;Ctrl&gt;t or &lt;Ctrl&gt;&lt;Shift&gt;n. Press Enter to apply.</div>');
 r=await api('sites.list');set('Site permissions',(r.items&&r.items.length)?'<table><tr><th>Site</th><th>Settings</th><th></th></tr>'+r.items.map(s=>'<tr><td>'+esc(s.host)+'</td><td>'+s.tags.map(t=>'<span class="pill">'+esc(t)+'</span>').join('')+'</td><td style="text-align:right"><button class="d" data-act="sitedel" data-a="'+esc(s.host)+'">Forget</button></td></tr>').join('')+'</table>':'<div class="note">Nothing yet. Sites you allow or block, zoom, keep awake or turn the shield off for show up here.</div>');
 r=await api('hidden.list');set('Hide Elements',(r.items&&r.items.length)?'<table>'+r.items.map(s=>'<tr><td>'+esc(s.host)+'</td><td class="muted"><code>'+esc(s.selector)+'</code></td><td style="text-align:right"><button class="d" data-act="unhide" data-a="'+esc(s.host)+'" data-b="'+esc(s.selector)+'">Show again</button></td></tr>').join('')+'</table>':'<div class="note">Nothing hidden. Press Ctrl+Shift+H on a page, then click what should go.</div>');
 r=await api('pw.list');set('Saved passwords',r.available===false?'<div class="note">No system keyring found. Install and unlock GNOME Keyring or KWallet to save passwords.</div>':((r.items&&r.items.length)?'<table><tr><th>Site</th><th>Username</th><th></th></tr>'+r.items.map(s=>'<tr><td>'+esc(s.origin)+'</td><td>'+esc(s.user)+'</td><td style="text-align:right"><button data-act="pwcopy" data-a="'+esc(s.origin)+'" data-b="'+esc(s.user)+'">Copy password</button> <button class="d" data-act="pwdel" data-a="'+esc(s.origin)+'" data-b="'+esc(s.user)+'">Delete</button></td></tr>').join('')+'</table>':'<div class="note">No saved passwords.</div>'));
 r=await api('spaces.list');set('Spaces','<table>'+(r.items||[]).map((s,i)=>'<tr><td><input type="color" data-sp="'+i+'" data-f="color" value="'+esc(s.color)+'" style="width:40px;height:28px;padding:0"></td><td><input type="text" data-sp="'+i+'" data-f="name" value="'+esc(s.name)+'" style="width:200px"></td><td style="text-align:right">'+((r.items||[]).length>1?'<button class="d" data-act="spdel" data-a="'+i+'">Delete</button>':'')+'</td></tr>').join('')+'</table><div class="it"><input type="text" id="spn" placeholder="New space name" style="width:200px"><button class="p" data-act="spadd">Add space</button></div>');
 r=await api('data.info');set('Your data','<div class="it"><div class="l"><b>Bookmarks</b><div>'+esc(r.bookmarks)+' saved. Import from Chrome, Firefox, Edge, Brave or Safari (an exported HTML file, or Chrome\'s Bookmarks file).</div></div><button data-act="bmimport">Import…</button><button data-act="bmexport">Export…</button></div>'+
  '<div class="it"><div class="l"><b>History</b><div>'+esc(r.history)+' pages</div></div><button class="d" data-act="clear" data-a="history">Clear</button></div>'+
  '<div class="it"><div class="l"><b>Cookies and site data</b></div><button class="d" data-act="clear" data-a="cookies">Clear</button></div>'+
  '<div class="it"><div class="l"><b>Cache</b></div><button class="d" data-act="clear" data-a="cache">Clear</button></div>'+
  '<div class="it"><div class="l"><b>Blocklist</b><div>'+esc(r.blockdomains)+' built-in domains'+(r.userlist?' + your list ('+esc(r.userlist)+')':'')+'. Add your own: a hosts file or a list of domains.</div></div><button data-act="blpick">Add list…</button>'+(r.userlist?'<button data-act="blclear" class="d">Remove</button>':'')+'</div>'+
  '<div class="it"><div class="l"><b>Make Wisdom the default browser</b></div><button data-act="default">Set as default</button></div>');
 r=await api('about.info');set('About','<div class="it"><div class="l"><b>Wisdom '+esc(r.version)+'</b><div>'+esc(r.engine)+' · profile: '+esc(r.profile)+'</div></div></div><div class="it"><div class="l"><b>Where your data lives</b><div>'+esc(r.data)+'</div></div></div><div class="it"><div class="l"><b>Telemetry</b><div>None. Wisdom makes no requests of its own: no updates check, no analytics, no crash reports. Updates come from your package manager.</div></div></div><div class="it"><div class="l"><b>Based on</b><div>Inspired by Search for Mac by Office Commun (MIT). Wisdom is an independent Linux rewrite.</div></div></div>');
 filter();}
function filter(){const t=document.getElementById('find').value.trim().toLowerCase();
 document.querySelectorAll('section').forEach(s=>{let any=false;s.querySelectorAll('.it[data-s]').forEach(i=>{const m=!t||i.dataset.s.includes(t);i.classList.toggle('hide',!m);if(m)any=true});
  const custom=!s.querySelector('.it[data-s]');s.classList.toggle('hide',!!t&&!any&&!(custom&&s.dataset.sec.toLowerCase().includes(t)))});}
document.addEventListener('input',e=>{const t=e.target;
 if(t.id==='find'){filter();return}
 if(t.dataset.k){let v=t.type==='checkbox'?t.checked:(t.type==='number'||t.type==='range')?Number(t.value):t.value;if(t.dataset.k==='uiScale')v=Number(v);
  if(t.type==='range'&&t.nextElementSibling)t.nextElementSibling.textContent=t.value;
  VALS[t.dataset.k]=v;api('set',{k:t.dataset.k,v:v});}
 else if(t.dataset.sp!==undefined&&t.type==='color'){api('spaces.edit',{i:Number(t.dataset.sp),f:'color',v:t.value})}});
document.addEventListener('change',e=>{const t=e.target;if(t.tagName==='SELECT'&&t.dataset.k){let v=t.value;if(t.dataset.k==='uiScale')v=Number(v);api('set',{k:t.dataset.k,v:v})}
 if(t.dataset.sp!==undefined&&t.type==='text')api('spaces.edit',{i:Number(t.dataset.sp),f:'name',v:t.value})});
document.addEventListener('keydown',async e=>{if(e.key==='Enter'&&e.target.dataset.sc){const r=await api('shortcuts.set',{action:e.target.dataset.sc,accel:e.target.value});if(r.error)alert(r.error);loadPanels()}});
document.addEventListener('click',async e=>{const b=e.target.closest('[data-act]');if(!b)return;const a=b.dataset.act,x=b.dataset.a,y=b.dataset.b;
 if(a==='scadd'){await api('sitesc.set',{k:document.getElementById('scn').value.trim(),u:document.getElementById('scu').value.trim()})}
 else if(a==='scdel')await api('sitesc.remove',{k:x});
 else if(a==='screset')await api('shortcuts.reset',{action:x});
 else if(a==='sitedel')await api('sites.remove',{host:x});
 else if(a==='unhide')await api('hidden.remove',{host:x,selector:y});
 else if(a==='pwcopy'){await api('pw.copy',{origin:x,user:y});b.textContent='Copied';return}
 else if(a==='pwdel'){if(!confirm('Delete this saved password?'))return;await api('pw.remove',{origin:x,user:y})}
 else if(a==='spadd')await api('spaces.add',{name:document.getElementById('spn').value.trim()||'Space'});
 else if(a==='spdel'){if(!confirm('Delete this space and close its tabs?'))return;await api('spaces.remove',{i:Number(x)})}
 else if(a==='bmimport'){const r=await api('bm.import');if(r.n!==undefined)alert('Imported '+r.n+' bookmarks')}
 else if(a==='bmexport')await api('bm.export');
 else if(a==='clear'){if(!confirm('Clear '+x+'?'))return;await api('data.clear',{what:x})}
 else if(a==='blpick')await api('blocklist.pick');
 else if(a==='blclear')await api('blocklist.clear');
 else if(a==='default')await api('default');
 else if(a==='pickimg'){const r=await api('image.pick');if(r.path)document.getElementById('imgname').textContent=r.path;return}
 else if(a==='clearimg'){await api('set',{k:'newTabImage',v:''});document.getElementById('imgname').textContent='None';return}
 loadPanels();});
document.getElementById('find').value=START;build();if(START)filter();
window.addEventListener('hashchange',()=>{document.querySelectorAll('nav a').forEach(a=>a.classList.toggle('on','#'+a.dataset.n===decodeURIComponent(location.hash)))});
</script></body></html>)CSS";
  return h;
}

// ================= History =================
static std::string historyPage() {
  J items = J::arr();
  std::vector<const HistEntry*> v; for (auto& h : Hist.items) v.push_back(&h);
  std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->last > b->last; });
  if (v.size() > 4000) v.resize(4000);
  for (auto* h : v) { J o = J::obj(); o["u"] = h->url; o["t"] = h->title; o["d"] = (double)h->last; items.push(o); }
  return head("History") + R"CSS(<style>
main{max-width:820px;margin:0 auto;padding:26px 22px 80px}header{display:flex;gap:12px;align-items:center;margin-bottom:20px}header h1{margin:0;font-size:22px}#q{flex:1;padding:10px 14px}
h3{margin:26px 0 6px;font-size:12px;text-transform:uppercase;letter-spacing:.08em;color:var(--muted)}
.e{display:flex;align-items:center;gap:12px;padding:7px 10px;border-radius:9px}.e:hover{background:var(--hover)}.e .tm{color:var(--muted);font-size:12px;width:46px;flex:none}.e a{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--fg)}.e small{color:var(--muted);margin-left:8px}
.x{opacity:0;border:0;background:none;color:var(--muted)}.e:hover .x{opacity:1}
</style><body><main><header><h1>History</h1><input id="q" type="search" placeholder="Search history" autofocus><button class="d" id="clr">Clear…</button></header><div id="l"></div></main>
<script>
let ITEMS=)CSS" + jsonForScript(items) + R"CSS(;
function day(t){const d=new Date(t*1000),n=new Date();const a=new Date(d.getFullYear(),d.getMonth(),d.getDate()),b=new Date(n.getFullYear(),n.getMonth(),n.getDate());const diff=Math.round((b-a)/864e5);return diff===0?'Today':diff===1?'Yesterday':d.toLocaleDateString([], {weekday:'long',month:'long',day:'numeric',year:d.getFullYear()===n.getFullYear()?undefined:'numeric'})}
function render(){const q=document.getElementById('q').value.trim().toLowerCase().split(/\s+/).filter(Boolean);let last='',h='',n=0;
 for(const i of ITEMS){const hay=(i.u+' '+i.t).toLowerCase();if(!q.every(w=>hay.includes(w)))continue;if(++n>600)break;const dd=day(i.d);if(dd!==last){h+='<h3>'+esc(dd)+'</h3>';last=dd}
  h+='<div class="e"><span class="tm">'+new Date(i.d*1000).toLocaleTimeString([], {hour:'2-digit',minute:'2-digit'})+'</span><a href="'+esc(i.u)+'" title="'+esc(i.u)+'">'+esc(i.t||i.u)+'<small>'+esc(i.u.replace(/^https?:\/\/(www\.)?/,'').split('/')[0])+'</small></a><button class="x" data-u="'+esc(i.u)+'" title="Remove">✕</button></div>'}
 document.getElementById('l').innerHTML=h||'<p class="muted">Nothing here.</p>'}
document.getElementById('q').oninput=render;
document.getElementById('l').onclick=async e=>{const b=e.target.closest('.x');if(!b)return;await api('history.remove',{url:b.dataset.u});ITEMS=ITEMS.filter(i=>i.u!==b.dataset.u);render()};
document.getElementById('clr').onclick=async()=>{const w=prompt('Clear history from: hour, day, week or all?','all');if(!w)return;const m={hour:3600,day:86400,week:604800};await api('history.clear',{secs:m[w.trim()]||0});location.reload()};
render();
</script></body></html>)CSS";
}

// ================= Bookmarks =================
static std::string bookmarksPage() {
  J items = J::arr(), folders = J::arr();
  for (auto& b : BM.items) { J o = J::obj(); o["id"] = b.id; o["t"] = b.title; o["u"] = b.url; o["f"] = b.folder; items.push(o); }
  for (auto& f : BM.folders) folders.push(J(f));
  return head("Bookmarks") + R"CSS(<style>
main{max-width:860px;margin:0 auto;padding:26px 22px 80px}header{display:flex;gap:12px;align-items:center;margin-bottom:18px}header h1{margin:0;font-size:22px}#q{flex:1;padding:10px 14px}
.f{margin:20px 0 6px;display:flex;align-items:center;gap:10px}.f h3{margin:0;font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:var(--muted);flex:1}
.b{display:flex;align-items:center;gap:12px;padding:8px 10px;border-radius:9px}.b:hover{background:var(--hover)}.b img{width:16px;height:16px}.b a{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--fg)}.b small{color:var(--muted);margin-left:8px}
.b select{width:130px;padding:3px 6px;font-size:12px;opacity:0}.b:hover select{opacity:1}.x{opacity:0;border:0;background:none;color:var(--muted)}.b:hover .x{opacity:1}
</style><body><main><header><h1>Bookmarks</h1><input id="q" type="search" placeholder="Search bookmarks" autofocus><button id="nf">New folder</button></header><div id="l"></div></main>
<script>
let ITEMS=)CSS" + jsonForScript(items) + ";let FOLD=" + jsonForScript(folders) + R"CSS(;
function row(b){return '<div class="b"><img src="wisdom://favicon/'+esc((b.u.split('/')[2]||'').toLowerCase())+'" onerror="this.style.visibility=\'hidden\'" alt=""><a href="'+esc(b.u)+'">'+esc(b.t)+'<small>'+esc((b.u.split('/')[2]||''))+'</small></a><select data-id="'+b.id+'"><option value="">No folder</option>'+FOLD.map(f=>'<option '+(f===b.f?'selected':'')+'>'+esc(f)+'</option>').join('')+'</select><button class="x" data-rm="'+b.id+'" title="Remove">✕</button></div>'}
function render(){const q=document.getElementById('q').value.trim().toLowerCase();const m=ITEMS.filter(b=>!q||(b.t+' '+b.u).toLowerCase().includes(q));let h='';
 for(const f of FOLD){const x=m.filter(b=>b.f===f);if(!x.length&&q)continue;h+='<div class="f"><h3>'+esc(f)+'</h3><button class="d" data-rf="'+esc(f)+'">Delete folder</button></div>'+x.map(row).join('')}
 const rest=m.filter(b=>!b.f);if(rest.length)h+=(FOLD.length?'<div class="f"><h3>Unfiled</h3></div>':'')+rest.map(row).join('');
 document.getElementById('l').innerHTML=h||'<p class="muted">No bookmarks yet. Press Ctrl+D on a page.</p>'}
document.getElementById('q').oninput=render;
document.getElementById('nf').onclick=async()=>{const n=prompt('Folder name');if(!n)return;await api('bm.folder',{name:n});if(!FOLD.includes(n))FOLD.push(n);render()};
document.getElementById('l').onclick=async e=>{const r=e.target.closest('[data-rm]');if(r){await api('bm.remove',{id:Number(r.dataset.rm)});ITEMS=ITEMS.filter(b=>b.id!==Number(r.dataset.rm));render();return}
 const f=e.target.closest('[data-rf]');if(f&&confirm('Delete the folder? Its bookmarks are kept.')){await api('bm.rmfolder',{name:f.dataset.rf});ITEMS.forEach(b=>{if(b.f===f.dataset.rf)b.f=''});FOLD=FOLD.filter(x=>x!==f.dataset.rf);render()}};
document.getElementById('l').onchange=async e=>{const s=e.target;if(!s.dataset.id)return;await api('bm.move',{id:Number(s.dataset.id),folder:s.value});ITEMS.forEach(b=>{if(b.id===Number(s.dataset.id))b.f=s.value});render()};
render();
</script></body></html>)CSS";
}

// ================= Downloads =================
static std::string downloadsPage() {
  return head("Downloads") + R"CSS(<style>
main{max-width:780px;margin:0 auto;padding:26px 22px 80px}header{display:flex;align-items:center;margin-bottom:18px}header h1{margin:0;font-size:22px;flex:1}
.d1{display:flex;align-items:center;gap:14px;padding:12px 14px;border:1px solid var(--line);border-radius:12px;background:var(--card);margin-bottom:10px}.d1 .i{flex:1;min-width:0}.d1 b{display:block;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.bar{height:5px;border-radius:5px;background:var(--line);margin-top:7px;overflow:hidden}.bar i{display:block;height:100%;background:var(--accent);transition:width .3s}
</style><body><main><header><h1>Downloads</h1><button id="clr">Clear list</button></header><div id="l"></div></main>
<script>
function sz(n){if(n<1024)return n+' B';if(n<1048576)return (n/1024).toFixed(0)+' KB';if(n<1073741824)return (n/1048576).toFixed(1)+' MB';return (n/1073741824).toFixed(2)+' GB'}
async function load(){const r=await api('dl.list');const a=r.items||[];
 document.getElementById('l').innerHTML=a.length?a.map(d=>'<div class="d1"><div class="i"><b>'+esc(d.name)+'</b><span class="muted">'+(d.failed?'Failed':d.done?sz(d.size)+' · done':sz(d.received)+(d.total>0?' of '+sz(d.total):'')+' · '+Math.round(d.progress*100)+'%')+' · '+esc(d.host)+'</span>'+(d.done||d.failed?'':'<div class="bar"><i style="width:'+Math.round(d.progress*100)+'%"></i></div>')+'</div>'+
  (d.done?'<button data-a="open" data-id="'+d.id+'">Open</button><button data-a="show" data-id="'+d.id+'">Show in folder</button>':(d.failed?'':'<button data-a="cancel" data-id="'+d.id+'">Cancel</button>'))+'<button data-a="rm" data-id="'+d.id+'">✕</button></div>').join(''):'<p class="muted">No downloads.</p>'}
document.getElementById('l').onclick=async e=>{const b=e.target.closest('[data-a]');if(!b)return;await api('dl.'+b.dataset.a,{id:Number(b.dataset.id)});load()};
document.getElementById('clr').onclick=async()=>{await api('dl.clear');load()};
load();setInterval(load,1000);
</script></body></html>)CSS";
}

static std::string privacyPage() {
  return head("Privacy") + R"CSS(<style>
main{max-width:780px;margin:0 auto;padding:26px 22px 80px}h1{margin:0 0 4px;font-size:22px}.sub{color:var(--muted);margin-bottom:20px}
.r{display:flex;align-items:center;gap:12px;padding:11px 14px;border:1px solid var(--line);border-radius:12px;background:var(--card);margin-bottom:8px;animation:rise .35s cubic-bezier(.2,0,0,1) both}
.r b{flex:1}.r span{color:var(--muted);font-size:13px}.dot{width:9px;height:9px;border-radius:9px;background:#3bb273}.dot.off{background:var(--line)}h2{font-size:15px;margin:22px 0 8px}
@keyframes rise{from{opacity:0;transform:translateY(6px)}to{opacity:1;transform:none}}.reduce *{animation:none!important}
</style><body><main><h1>Privacy</h1><div class="sub">What Wisdom is doing for you right now. Nothing here leaves your computer.</div><div id="p"></div>
<h2>Trackers seen on sites you visited</h2><div class="sub" style="margin:0 0 8px">From the engine's tracking prevention: third-party sites that tried to follow you across other sites.</div><div id="t"></div><div style="margin-top:14px"><a href="wisdom://settings#Privacy">Change privacy settings</a></div></main>
<script>
const rows=[['shield','Ad and tracker blocking','Blocks ' ,1],['blockBanners','Cookie banners hidden'],['stripTrackers','Click trackers removed from links'],['gpc','Global Privacy Control signal'],['fpProtect','Fingerprinting reduced'],['httpsFirst','HTTPS tried first'],['referrerTrim','Referrer trimmed'],['clearCookiesOnExit','Cookies deleted on quit'],['clearOnExit','History and cache deleted on quit'],['blockAutoplay','Videos wait for a click']];
(async()=>{const r=await api('privacy.info');
document.getElementById('p').innerHTML=rows.map(x=>{const on=!!r[x[0]];return '<div class="r"><i class="dot '+(on?'':'off')+'"></i><b>'+esc(x[1])+'</b><span>'+(on?(x[0]==='shield'?r.blockdomains+' known domains':'On'):'Off')+'</span></div>'}).join('')+
'<div class="r"><i class="dot '+(r.cookies==='no-third'||r.cookies==='none'?'':'off')+'"></i><b>Third-party cookies</b><span>'+(r.cookies==='no-third'?'Blocked':r.cookies==='none'?'All blocked':'Allowed')+'</span></div>'+
'<div class="r"><i class="dot '+(r.webrtc?'off':'')+'"></i><b>WebRTC (can reveal your network address)</b><span>'+(r.webrtc?'Allowed':'Off')+'</span></div>';
const t=(r.trackers||[]).sort((a,b)=>b.sites-a.sites);
document.getElementById('t').innerHTML=t.length?t.slice(0,40).map(x=>'<div class="r"><b>'+esc(x.domain)+'</b><span>seen on '+x.sites+' site'+(x.sites>1?'s':'')+'</span></div>').join(''):'<div class="note">None recorded yet.</div>'})();
</script></body></html>)CSS";
}

// ================= Errors / warnings =================
std::string errorPage(const std::string& url, const std::string& message, bool tls) {
  std::string host = hostOf(url);
  return head(tls ? "Connection not private" : "Can't open this page", true) + R"CSS(<style>
body{display:grid;place-items:center;min-height:100vh;padding:24px}.c{max-width:560px}h1{font-size:26px;margin:0 0 10px}p{color:var(--muted)}code{background:var(--hover);padding:2px 6px;border-radius:6px;word-break:break-all}.r{display:flex;gap:10px;margin-top:22px}
</style><body><div class="c"><div style="font-size:44px">)CSS" + (tls ? "🔒" : "🧭") + "</div><h1>" + (tls ? "This connection is not private" : "Can't open this page") + "</h1><p>" +
    htmlEscape(message) + "</p><p><code>" + htmlEscape(url) + "</code></p><div class=\"r\"><button class=\"p\" onclick=\"location.href=" + [&] { std::string s; J::esc(s, url); return htmlEscape(s); }() + "\">Try again</button>" +
    (tls ? "<button onclick=\"location.href='wisdom://proceed'\">Continue anyway (" + htmlEscape(host) + ")</button>" : "") + "<button onclick=\"history.back()\">Go back</button></div></div></body></html>";
}

std::string renderInternal(const std::string& name, const std::string& query) {
  if (name == "newtab" || name.empty()) return newTab();
  if (name == "settings") return settingsPage(query);
  if (name == "history") return historyPage();
  if (name == "bookmarks") return bookmarksPage();
  if (name == "downloads") return downloadsPage();
  if (name == "privacy") return privacyPage();
  return "";
}

}  // namespace W
