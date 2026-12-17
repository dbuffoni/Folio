#!/usr/bin/python3.12
# Native-input latency in WebKitGTK: real X key and mouse events sent with xdotool, timed inside the page from the
# event's own time stamp until two frames have run after it. Scenario: enter Fill & Sign, click the first text field,
# type, Tab through the next fields typing at once, click the first field again, retype, click away.
# Usage (Xvfb, same server setup as run-webkitgtk.py):
#   WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1 xvfb-run -a -s "-screen 0 1360x900x24" /usr/bin/python3.12 \
#     tests/perf/latency/run-webkitgtk-native.py http://127.0.0.1:4180 /acroform.pdf out.json [detect]
#   python3 tests/perf/latency/summarize-native.py out.json
# 'detect' first runs Detect fields and creates them (for a flat form such as dotted-form.pdf).
import json, subprocess, sys, time
import gi
gi.require_version('Gtk', '3.0'); gi.require_version('WebKit2', '4.1')
from gi.repository import Gtk, WebKit2
base=sys.argv[1]; pdf=sys.argv[2]; out=sys.argv[3]; detect = len(sys.argv)>4 and sys.argv[4]=='detect'
win = Gtk.Window(); win.set_default_size(1360, 860)
view = WebKit2.WebView(); win.add(view); win.show_all(); win.move(0,0)
def jsw(code, timeout=30):
    res=[]
    view.evaluate_javascript(code, -1, None, None, None, lambda v, r: res.append(v.evaluate_javascript_finish(r).to_string()))
    t=time.time()
    while not res and time.time()-t<timeout:
        while Gtk.events_pending(): Gtk.main_iteration()
        time.sleep(0.005)
    return res[0] if res else None
def pump(sec):
    t=time.time()
    while time.time()-t<sec:
        while Gtk.events_pending(): Gtk.main_iteration()
        time.sleep(0.005)
def xd(*args, wait=0.3):
    p=subprocess.Popen(['xdotool',*args])
    while p.poll() is None: pump(0.01)
    pump(wait)
loaded=[]
view.connect('load-changed', lambda v,e: e==WebKit2.LoadEvent.FINISHED and loaded.append(1))
view.load_uri(base+'/?perf')
while not loaded: pump(0.1)
pump(1)
jsw("(()=>{const b=[...document.querySelectorAll('button')].find(b=>b.textContent.trim()==='Skip'); b&&b.click(); return 1})()"); pump(0.5)
jsw(f"window.__o=null; window.__folioPerf.open('{pdf}').then(()=>window.__o='ok'); 1")
for _ in range(200):
    if jsw("window.__o")=='ok' and jsw("document.querySelector('.pv canvas')?'y':'n'")=='y': break
    pump(0.2)
pump(1.5)
INSTR = r"""
window.__L={keys:[],clicks:[],gaps:[],phase:''};
const two=(f)=>requestAnimationFrame(()=>requestAnimationFrame(f));
addEventListener('keydown',e=>{const q=performance.now()-e.timeStamp; two(()=>__L.keys.push({phase:__L.phase,k:e.key,queue:Math.round(q),paint:Math.round(performance.now()-e.timeStamp)}))},true);
addEventListener('pointerdown',e=>{const q=performance.now()-e.timeStamp; two(()=>__L.clicks.push({phase:__L.phase,queue:Math.round(q),paint:Math.round(performance.now()-e.timeStamp)}))},true);
let last=performance.now(); const loop=()=>{const n=performance.now(); if(n-last>50) __L.gaps.push({phase:__L.phase,gap:Math.round(n-last)}); last=n; requestAnimationFrame(loop)}; requestAnimationFrame(loop);
1"""
jsw(INSTR)
def phase(p): jsw(f"__L.phase={json.dumps(p)}; 1")
def clickAt(x,y): xd('mousemove',str(int(x)),str(int(y)),wait=0.15); xd('click','1',wait=0.6)
def rect(sel,i=0):
    s=jsw(f"(()=>{{const e=document.querySelectorAll({json.dumps(sel)})[{i}]; if(!e) return ''; e.scrollIntoView({{block:'center'}}); const r=e.getBoundingClientRect(); return [r.left,r.top,r.width,r.height].join(',')}})()")
    pump(0.4)
    s=jsw(f"(()=>{{const e=document.querySelectorAll({json.dumps(sel)})[{i}]; if(!e) return ''; const r=e.getBoundingClientRect(); return [r.left,r.top,r.width,r.height].join(',')}})()")
    return [float(v) for v in s.split(',')] if s else None
def center(r): return (r[0]+r[2]/2, r[1]+r[3]/2)
phase('enter fill')
r=rect('#modes button',3)
mb=jsw("[...document.querySelectorAll('#modes button')].findIndex(b=>b.textContent.includes('Fill'))")
clickAt(*center(rect('#modes button',int(mb)))); pump(1.5)
if detect:
    def clickbtn(rx):
        return jsw(f"(()=>{{const b=[...document.querySelectorAll('#inspector button')].find(b=>new RegExp({json.dumps(rx)}).test(b.textContent.trim())); if(!b) return 'none'; b.click(); return b.textContent.trim()}})()")
    clickbtn('^Detect fields$')
    for _ in range(100):
        if clickbtn('^Create \\d+ fields')!='none': break
        pump(0.3)
    pump(2); clickbtn('^Done editing fields$'); pump(1.5)
n=int(jsw("document.querySelectorAll('input.fld[type=text]').length") or 0)
print('fields', n)
phase('click field 1')
clickAt(*center(rect('input.fld[type=text]',0)))
phase('type field 1')
xd('type','--delay','90','Daniele Rossi abc', wait=0.8)
for i in range(1, min(n,4)):
    phase(f'tab to {i}')
    xd('key','Tab', wait=0.05)
    phase(f'type after tab {i}')
    xd('type','--delay','90','Via Roma 12', wait=0.8)
phase('settle'); pump(2)
phase('click field 1 again')
clickAt(*center(rect('input.fld[type=text]',0)))
phase('retype field 1')
xd('key','ctrl+a', wait=0.1); xd('type','--delay','90','Mario', wait=0.8)
phase('click away')
r=rect('.pv',0); clickAt(r[0]+r[2]*0.8, r[1]+r[3]*0.9); pump(2)
res=jsw("JSON.stringify(__L)")
open(out,"w").write(res if res.startswith("{") else json.loads(res)); print('wrote',out)
