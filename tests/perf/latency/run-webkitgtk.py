#!/usr/bin/python3.12
"""Runs probe.js in WebKitGTK (the engine Tauri uses on Linux) against the built web app.
Usage: xvfb-run -a python3.12 run-webkitgtk.py <base-url> <pdf-url> <out.json>"""
import json, os, sys
import gi
gi.require_version('Gtk', '3.0'); gi.require_version('WebKit2', '4.1')
from gi.repository import Gtk, WebKit2, GLib

base, pdf, out = sys.argv[1], sys.argv[2], sys.argv[3]
# PERF_CSS injects a style rule before the run, to compare CSS variants without rebuilding.
extra_css = os.environ.get('PERF_CSS', '')
probe = open(os.path.join(os.path.dirname(__file__), 'probe.js')).read()
win = Gtk.OffscreenWindow(); win.set_default_size(1360, 860)
view = WebKit2.WebView(); win.add(view); win.show_all()

def js(code, cb):
    view.evaluate_javascript(code, -1, None, None, None, lambda v, r: cb(v.evaluate_javascript_finish(r).to_string()))
def poll(expr, then, tries=600):
    def check(res):
        if res not in ('null', 'undefined', 'false', ''): then(res)
        elif tries <= 0: print('timeout', expr); Gtk.main_quit()
        else: GLib.timeout_add(200, lambda: (poll(expr, then, tries - 1), False)[1])
    js(expr, check)
def finish(res):
    open(out, 'w').write(res); print('wrote', out); Gtk.main_quit()
def run(_):
    if extra_css:
        js(f"(()=>{{const s=document.createElement('style');s.textContent={json.dumps(extra_css)};document.head.append(s);return 1}})()", lambda _: run2())
    else:
        run2()
def run2():
    js(f"window.__probeRes=null; (async()=>{{ {probe}; window.__probeRes=JSON.stringify(await window.__lat.run()); }})().catch(e=>window.__probeRes=JSON.stringify({{error:String(e)}})); 1", lambda _: poll('window.__probeRes', finish))
def loaded(_):
    js(f"window.__o=null; window.__folioPerf.open('{pdf}').then(()=>window.__o='ok').catch(e=>window.__o='err '+e); 1",
       lambda _: poll('window.__o', lambda r: poll("document.querySelector('.pv canvas') ? 'yes' : null", lambda _: GLib.timeout_add(1500, lambda: (run(None), False)[1])) if r == 'ok' else (print(r), Gtk.main_quit())))
view.connect('load-changed', lambda v, ev: ev == WebKit2.LoadEvent.FINISHED and poll('window.__folioPerf ? "yes" : null', loaded))
view.load_uri(f'{base}/?perf')
GLib.timeout_add(300_000, lambda: (print('global timeout'), Gtk.main_quit()))
Gtk.main()
