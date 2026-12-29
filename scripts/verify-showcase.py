#!/usr/bin/env python3
"""Verify source-matched screenshots, site links, and responsive native browser behavior."""
import argparse, hashlib, http.server, json, re, shutil, struct, subprocess, tempfile, threading
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urlsplit,unquote

ROOT=Path(__file__).resolve().parents[1]
SITE=ROOT/'site'
SHOTS=SITE/'screenshots'
EXPECTED={'studio','chart-clock','companions','practice','overview-idle','overlay-properties','layout-editor','linked-hud','character-workshop','scene-director'}
def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def source_digest():
    names=subprocess.check_output(['git','ls-files','-z','--','obs','CMakeLists.txt'],cwd=ROOT).decode().split('\0')
    h=hashlib.sha256()
    for n in sorted(x for x in names if x and not x.startswith('obs/tests/showcase/')):
        h.update(n.encode()+b'\0'+(ROOT/n).read_bytes()+b'\0')
    return h.hexdigest()
def provenance():
    return dict(native_source_sha256=source_digest(),probe_sha256=digest(ROOT/'obs/tests/showcase/probe.cpp'),fixture_sha256=digest(ROOT/'obs/tests/showcase/fixture.py'))
def promote(path):
    assert (path/'receipt.txt').read_text().strip()=='PASS'
    prov=(path/'provenance.txt').read_text()
    assert 'OBS_EXIT=0' in prov and 'OBS Studio - 32.2.0' in prov
    assert re.search('Probe SHA256: (.*)',prov)[1]==provenance()['probe_sha256']
    rev=re.search('Source revision: (.*)',prov)[1]
    subprocess.run(['git','diff','--quiet',rev,'--','obs',':!obs/tests/showcase','CMakeLists.txt'],cwd=ROOT,check=True)
    assert 'error: BEATPRINT_SHOWCASE' not in (path/'obs.log').read_text()
    assert 'BEATPRINT_SHOWCASE captures=10 failures=0' in (path/'obs.log').read_text()
    assert {p.stem for p in path.glob('*.png')}==EXPECTED
    SHOTS.mkdir(exist_ok=True)
    rows=[]
    for f in sorted(path.glob('*.png')):
        shutil.copyfile(f,SHOTS/f.name)
        raw=f.read_bytes();w,h=struct.unpack('>II',raw[16:24])
        rows.append(dict(file=f.name,width=w,height=h,sha256=digest(f)))
    data=dict(**provenance(),obs_version='32.2.0',module_sha256=re.search('Module SHA256: (.*)',prov)[1],theme=re.search('Theme: (.*)',prov)[1],capture_mode='native OBS desktop in isolated Xvfb, original backdrop, synthetic XTest input and local SC fixture',receipt='PASS',screenshots=rows)
    (SHOTS/'manifest.json').write_text(json.dumps(data,indent=2)+'\n')
class Links(HTMLParser):
    def __init__(self):super().__init__();self.ids=set();self.refs=[];self.shots=set();self.images=[]
    def handle_starttag(self,tag,attrs):
        a=dict(attrs)
        if 'id'in a:assert a['id']not in self.ids;self.ids.add(a['id'])
        for key in ('href','src'):
            if a.get(key):self.refs.append(a[key])
        if tag=='img' and a.get('src'):assert 'alt'in a;self.images.append(a['src'])
        if tag=='a' and 'shot'in a.get('class','').split():assert a.get('data-title');self.shots.add(a['href'])
def verify():
    html=(SITE/'index.html').read_text();p=Links();p.feed(html)
    for uri in p.refs:
        loc=urlsplit(uri)
        if loc.scheme:assert loc.scheme=='https';continue
        assert not loc.path.startswith('/')
        if loc.path:
            f=(SITE/unquote(loc.path)).resolve();assert f.is_relative_to(SITE) and f.is_file(),uri
        elif loc.fragment:assert loc.fragment in p.ids,uri
    m=json.loads((SHOTS/'manifest.json').read_text());assert m['receipt']=='PASS'
    for k,v in provenance().items():assert m[k]==v,k
    assert set(p.shots)=={'screenshots/'+n+'.png' for n in EXPECTED}
    assert {x.stem for x in SHOTS.glob('*.png')}==EXPECTED
    assert {Path(r['file']).stem for r in m['screenshots']}==EXPECTED
    assert len({r['sha256'] for r in m['screenshots']})==len(EXPECTED)
    for r in m['screenshots']:
        f=SHOTS/r['file'];raw=f.read_bytes();assert raw.startswith(b'\x89PNG\r\n\x1a\n');assert digest(f)==r['sha256'];assert struct.unpack('>II',raw[16:24])==(r['width'],r['height'])
    assert (SITE/'fonts/OFL.txt').is_file() and (SITE/'.nojekyll').is_file()
    print('PASS: 10 distinct native captures, provenance, links, fonts, Pages root')
def browser(exe):
    # Use an actual browser and isolated local HTTP site mounted at the project path.
    from functools import partial
    from playwright.sync_api import sync_playwright
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copytree(SITE,Path(tmp)/'beatprint')
        class Handler(http.server.SimpleHTTPRequestHandler):
            def log_message(self,*args):pass
        with http.server.ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=tmp)) as srv:
            threading.Thread(target=srv.serve_forever,daemon=True).start()
            with sync_playwright() as pw:
                b=pw.chromium.launch(headless=True,executable_path=exe)
                for width,height in [(1440,900),(390,844),(320,740)]:
                    page=b.new_page(viewport={'width':width,'height':height});errors=[]
                    page.on('pageerror',lambda e:errors.append(str(e)));page.on('response',lambda r:errors.append(str(r.url)) if r.status>=400 else None)
                    page.goto(f'http://127.0.0.1:{srv.server_port}/beatprint/')
                    page.evaluate("async()=>{await document.fonts.ready;for(const im of document.querySelectorAll('main img')){im.loading='eager';await im.decode()}}")
                    assert page.evaluate("document.fonts.check('700 24px Bricolage')")
                    assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
                    assert page.locator('.lessons article').count()==7
                    assert page.locator('a.shot').count()==10
                    page.locator('a.shot').first.focus();page.locator('a.shot').first.press('Enter')
                    assert page.locator('#lightbox').is_visible()
                    old=page.locator('#lightbox-title').inner_text();page.keyboard.press('ArrowRight')
                    assert page.locator('#lightbox-title').inner_text()!=old
                    page.locator('#lightbox-img').evaluate('(i)=>i.decode()')
                    page.keyboard.press('ArrowLeft');assert page.locator('#lightbox-title').inner_text()==old
                    page.keyboard.press('Escape');assert not page.locator('#lightbox').is_visible()
                    assert not errors,errors
                    page.close();print(f'PASS: Chromium {width}×{height}, 10 images, keyboard lightbox')
                b.close()
if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('--promote',type=Path);ap.add_argument('--browser',action='store_true');ap.add_argument('--executable');args=ap.parse_args()
    if args.promote:promote(args.promote)
    verify()
    if args.browser:browser(args.executable)
