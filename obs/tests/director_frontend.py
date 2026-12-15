"""Opt-in real OBS frontend test; all files, scenes and credentials are temporary.
Requires OBS Studio 32, xvfb-run and Python websocket-client.
Run with the staged plugin .so and data directory as arguments.
"""
import base64
import hashlib
import http.server
import json
import os
from pathlib import Path
import secrets
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import uuid
import websocket

def check(condition, message):
    if not condition:
        raise AssertionError(message)

def wait(predicate, message, seconds=12):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        if predicate():
            return
        time.sleep(.12)
    raise AssertionError(message)

def port():
    with socket.socket() as s:
        s.bind(("127.0.0.1",0))
        return s.getsockname()[1]

class Telemetry(http.server.BaseHTTPRequestHandler):
    state=0
    mode=0
    offline=False
    def do_GET(self):
        if self.path!="/json/v2" or self.offline:
            self.send_error(503)
            return
        mode={"mode":{"number":self.mode}}
        body=json.dumps({"state":{"number":self.state},"settings":mode,"play":mode,"resultsScreen":mode}).encode()
        self.send_response(200)
        self.send_header("Content-Type","application/json")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self,*args):
        pass

class Client:
    def __init__(self,p,password):
        self.events=[]
        self.ws=websocket.create_connection(f"ws://127.0.0.1:{p}",timeout=3)
        hello=json.loads(self.ws.recv())
        auth=hello["d"]["authentication"]
        secret=base64.b64encode(hashlib.sha256((password+auth["salt"]).encode()).digest()).decode()
        response=base64.b64encode(hashlib.sha256((secret+auth["challenge"]).encode()).digest()).decode()
        self.ws.send(json.dumps({"op":1,"d":{"rpcVersion":1,"authentication":response,"eventSubscriptions":16}}))
        check(json.loads(self.ws.recv())["op"]==2,"OBS websocket identified")
    def request(self,kind,**data):
        rid=str(uuid.uuid4())
        self.ws.send(json.dumps({"op":6,"d":{"requestType":kind,"requestId":rid,"requestData":data}}))
        while True:
            r=json.loads(self.ws.recv())
            if r["op"]==5:self.events.append(r["d"])
            if r["op"]==7 and r["d"]["requestId"]==rid:
                result=r["d"]
                check(result["requestStatus"]["result"],f"{kind}: {result['requestStatus']}")
                return result.get("responseData",{})
    def scene(self):
        try:
            return self.request("GetCurrentProgramScene")["currentProgramSceneName"]
        except AssertionError as exc:
            if "'code': 207" in str(exc):
                return ""
            raise
    def close(self):
        self.ws.close()

def main():
    args=sys.argv[1:]
    probe=None
    setup_only="--setup-only" in args
    if setup_only:args.remove("--setup-only")
    if "--setup-probe" in args:
        i=args.index("--setup-probe")
        probe=Path(args[i+1]).resolve()
        del args[i:i+2]
    check(not setup_only or probe,"--setup-only requires --setup-probe")
    check(len(args) in (2,5),"plugin/data and optional consumer paths")
    plugin,data=map(lambda p:Path(p).resolve(),args[:2])
    interop=len(args)==5
    if interop:
        aftermarket,timeline,timeline_data=map(lambda p:Path(p).resolve(),args[2:5])

    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Telemetry)
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    with tempfile.TemporaryDirectory(prefix="jkps-director-") as temp:
        root=Path(temp);config=root/"config"/"obs-studio"
        cfg=config/"plugin_config"/"obs-websocket";cfg.mkdir(parents=True)
        password=secrets.token_urlsafe(24);ws_port=port()
        (cfg/"config.json").write_text(json.dumps(dict(alerts_enabled=False,auth_required=True,first_load=False,server_enabled=True,server_password=password,server_port=ws_port)))
        scenes=config/"basic"/"scenes";scenes.mkdir(parents=True)
        profiles=config/"basic"/"profiles"/"Fixture";profiles.mkdir(parents=True)
        (profiles/"basic.ini").write_text("[General]\nName=Fixture\n[Video]\nBaseCX=640\nBaseCY=360\nOutputCX=640\nOutputCY=360\nFPSCommon=30\n[Audio]\nSampleRate=48000\nChannelSetup=Stereo\n")
        (config/"global.ini").write_text("[General]\nFirstRun=false\n[Basic]\nProfile=Fixture\nProfileDir=Fixture\nSceneCollection=DirectorFixture\nSceneCollectionFile=DirectorFixture\n[BasicWindow]\nPreviewEnabled=false\n")
        names=["Menu","Generic","Taiko","Results","Manual","Camera","Handcam"]
        ids={n:str(uuid.uuid4()) for n in names}
        def source(n,items):
            return dict(name=n,uuid=ids[n],id="scene",versioned_id="scene",settings={"id_counter":len(items),"items":items},enabled=True,volume=1.0,mixers=0,private_settings={})
        def item(n,i,visible):
            return dict(name=n,source_uuid=ids[n],id=i,visible=visible,locked=False,rot=0,align=5,bounds_type=0,bounds_align=0,pos={"x":0,"y":0},scale={"x":1,"y":1},bounds={"x":0,"y":0},private_settings={})
        sources=[source(n,[item("Camera",1,True),item("Handcam",2,False)] if n=="Taiko" else []) for n in names]
        # First run starts disabled and establishes native default transitions.
        collection=dict(name="DirectorFixture",sources=sources,groups=[],scene_order=[{"name":n,"uuid":ids[n]} for n in names[:5]],current_scene="Manual",current_program_scene="Manual",current_transition="Fade",transition_duration=300,transitions=[],quick_transitions=[],modules={},version=2)
        scene_file=scenes/"DirectorFixture.json";scene_file.write_text(json.dumps(collection))
        install=config/"plugins"/"jkps-overlay";(install/"bin"/"64bit").mkdir(parents=True)
        shutil.copy2(plugin,install/"bin"/"64bit"/"jkps-overlay.so")
        shutil.copytree(data,install/"data")
        if interop:
            for name,binary in [("aftermarket",aftermarket),("timeline",timeline)]:
                dest=config/"plugins"/name
                (dest/"bin"/"64bit").mkdir(parents=True)
                shutil.copy2(binary,dest/"bin"/"64bit"/(name+".so"))
                (dest/"data").mkdir()
            shutil.copytree(timeline_data,config/"plugins"/"timeline"/"data",dirs_exist_ok=True)
            cue_folder=config/"plugin_config"/"aftermarket";cue_folder.mkdir(parents=True)
            cue_id=str(uuid.uuid4())
            # A real native scene hotkey, using its source UUID (not a name lookup).
            hotkey="hotkey:v1:"+json.dumps(dict(name="OBSBasic.SelectScene",owner=ids["Manual"],registerer="source"),separators=(",",":"),sort_keys=True)
            (cue_folder/"cue-deck.json").write_text(json.dumps(dict(version=1,cues=[dict(id=cue_id,name="Fixture camera scene",steps=[dict(type="hotkey",target=hotkey,delayMs=0)])])))

        env=dict(os.environ,HOME=temp,XDG_CONFIG_HOME=str(root/"config"),XDG_DATA_HOME=str(root/"data"),XDG_CACHE_HOME=str(root/"cache"),QT_QPA_PLATFORM="xcb",LIBGL_ALWAYS_SOFTWARE="1")
        if probe:
            dest=config/"plugins"/"jkps-rhythm-setup-probe"
            (dest/"bin"/"64bit").mkdir(parents=True)
            (dest/"data").mkdir()
            shutil.copy2(probe,dest/"bin"/"64bit"/"jkps-rhythm-setup-probe.so")
            result=root/"setup-probe-result"
            env.update(JKPS_SETUP_PROBE_RESULT=str(result),JKPS_SETUP_PROBE_INTEROP=str(int(interop)))
        # Do not use the user's OBS config, devices, profile, or websocket credentials.
        proc=None;client=None;log=None
        def launch():
            nonlocal proc,client,log
            log=open(root/"obs-test.log","a")
            proc=subprocess.Popen(["xvfb-run","-a","obs","--multi","--disable-updater","--disable-missing-files-check","--collection","DirectorFixture","--profile","Fixture"],env=env,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
            def connect():
                nonlocal client
                if proc.poll() is not None:
                    raise RuntimeError("OBS terminated before connection")
                try:
                    client=Client(ws_port,password);return True
                except (OSError,websocket.WebSocketException):
                    return False
            wait(connect,"isolated OBS websocket unavailable",25)
            wait(lambda:bool(client.scene()),"OBS frontend did not finish loading",25)
            if probe:
                wait(result.is_file,"actual frontend setup probe did not finish",20)
                check(result.read_text()=="PASS","actual frontend setup probe failed")
        def stop():
            nonlocal proc,client,log
            if client:
                client.close();client=None
            if proc and proc.poll() is None:
                # Close only the isolated OBS process, using its own X11 session.
                import signal
                # Signal child OBS rather than xvfb-run, allowing scene collection save.
                children=subprocess.check_output(["ps","-eo","pid,pgid,comm"],text=True).splitlines()[1:]
                for line in children:
                    pid,pgid,comm=line.split(None,2)
                    if int(pgid)==proc.pid and comm=="obs":
                        os.kill(int(pid),signal.SIGTERM)
                try:proc.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid,signal.SIGTERM);proc.wait(timeout=8)
            if log:log.close();log=None
        try:
            launch()
            print("Isolated OBS ready",flush=True)
            if probe:print("Actual OBS rhythm setup owner dialogs and unavailable states PASS",flush=True)
            check(client.scene()=="Manual","initial scene unaffected while disabled")
            if setup_only:return
            transitions=client.request("GetSceneTransitionList")["transitions"]
            print("Transitions:",[(t.get("transitionName"),t.get("transitionKind")) for t in transitions],flush=True)
            cut=next(t for t in transitions if t["transitionName"]=="Cut")
            cut_id="transition:"+cut["transitionKind"]+":"+cut["transitionName"]
            stop()
            saved=json.loads(scene_file.read_text())
            print("Saved module keys:",list(saved.get("modules",{})),flush=True)
            def rule(state,mode,scene,switch=True,transition="",visibility=None):
                return dict(state=state,mode=mode,scene=ids[scene],switch=switch,transition=transition,duration=100,visibility=visibility or [])
            rules=[rule(1,-1,"Menu"),rule(3,-1,"Generic"),rule(3,1,"Taiko",transition=cut_id,visibility=[dict(item="1",source=ids["Camera"],visible=False),dict(item="2",source=ids["Handcam"],visible=True)]),rule(4,-1,"Results"),rule(6,-1,"Taiko",switch=False,visibility=[dict(item="1",source=ids["Camera"],visible=True),dict(item="2",source=ids["Handcam"],visible=False)])]
            saved.setdefault("modules",{})["jkps_scene_director_v1"]=json.dumps(dict(version=1,enabled=True,protect=True,delay=250,provider="tosu",port=server.server_port,rules=rules))
            scene_file.write_text(json.dumps(saved))
            launch()
            wait(lambda:client.scene()=="Menu","initial menu rule")
            Telemetry.state=2;Telemetry.mode=1
            wait(lambda:client.scene()=="Taiko","specific mode wins over generic")
            check(not client.request("GetSceneItemEnabled",sceneName="Taiko",sceneItemId=1)["sceneItemEnabled"],"camera hidden")
            check(client.request("GetSceneItemEnabled",sceneName="Taiko",sceneItemId=2)["sceneItemEnabled"],"handcam shown")
            check(client.request("GetCurrentSceneTransition")["transitionName"]=="Fade","global transition restored")
            print("Transition events:",[(e["eventType"],e["eventData"].get("transitionName")) for e in client.events if "Transition" in e["eventType"]],flush=True)
            check(any(e["eventType"]=="SceneTransitionStarted" and e["eventData"].get("transitionName")=="Cut" for e in client.events),"native Cut transition actually started")
            Telemetry.state=1
            wait(lambda:client.request("GetSceneItemEnabled",sceneName="Taiko",sceneItemId=1)["sceneItemEnabled"],"visibility-only rule")
            check(client.scene()=="Taiko" and not client.request("GetSceneItemEnabled",sceneName="Taiko",sceneItemId=2)["sceneItemEnabled"],"visibility-only does not switch scenes")
            Telemetry.state=2
            wait(lambda:not client.request("GetSceneItemEnabled",sceneName="Taiko",sceneItemId=1)["sceneItemEnabled"],"gameplay rule reapplies on next state")

            client.request("SetCurrentProgramScene",sceneName="Manual");time.sleep(.7)
            check(client.scene()=="Manual","manual scene change respected")
            Telemetry.offline=True;time.sleep(.8);check(client.scene()=="Manual","disconnect does not switch")
            Telemetry.offline=False;time.sleep(.8);check(client.scene()=="Manual","reconnect preserves manual override")
            Telemetry.state=7;wait(lambda:client.scene()=="Results","next state releases manual override")
            Telemetry.state=2;Telemetry.mode=3;wait(lambda:client.scene()=="Generic","generic fallback")
            client.request("SetStudioModeEnabled",studioModeEnabled=True)
            Telemetry.state=0;time.sleep(.8);check(client.scene()=="Generic","studio mode suspends switching")
            client.request("SetStudioModeEnabled",studioModeEnabled=False)
            wait(lambda:client.scene()=="Menu","resume after studio mode")
            print("Actual OBS frontend: mode-specific switching, visibility, transition isolation, manual override, disconnect, Studio Mode PASS",flush=True)
            if interop:
                stop()
                saved=json.loads(scene_file.read_text())
                saved["modules"]["jkps_scene_director_v1"]=json.dumps(dict(version=1,enabled=False,observeOnly=True,delay=250,provider="tosu",port=server.server_port,rules=[]))
                saved["modules"]["aftermarket_rhythm_triggers_v1"]=json.dumps(dict(version=1,enabled=True,rules={"2:-1":cue_id,"2:3":"__jkps_no_action__"}))
                saved["modules"]["timeline_rhythm_triggers_v1"]=json.dumps(dict(version=1,enabled=True,rules={"3:-1":"start","3:3":"__jkps_no_action__","4:-1":"stop"}))
                saved["current_scene"]=saved["current_program_scene"]="Menu"
                scene_file.write_text(json.dumps(saved))
                folder=config/"plugin_config"/"timeline";folder.mkdir(parents=True,exist_ok=True)
                (folder/"timeline.json").write_text(json.dumps(dict(events=[dict(id=str(uuid.uuid4()),time=300,type=0,source="Generic")],settings=dict(endTime=10,loop=False))))
                Telemetry.state=0;Telemetry.mode=0;Telemetry.offline=False
                launch()
                time.sleep(.7)
                check(client.scene()=="Menu","monitor-only director leaves scene unchanged")
                Telemetry.state=5;Telemetry.mode=3
                time.sleep(1)
                check(client.scene()=="Menu","explicit Aftermarket override suppresses inherited cue")
                Telemetry.mode=0
                wait(lambda:client.scene()=="Manual","Aftermarket cue dispatch switches actual scene")
                Telemetry.state=2;Telemetry.mode=3
                time.sleep(1)
                check(client.scene()=="Manual","explicit Timeline override suppresses inherited start")

                Telemetry.state=2;Telemetry.mode=1
                wait(lambda:client.scene()=="Generic","Timeline trigger executes scheduled scene cue")
                client.request("SetCurrentProgramScene",sceneName="Manual")
                Telemetry.offline=True;time.sleep(.8);Telemetry.offline=False;time.sleep(1)
                check(client.scene()=="Manual","same-state reconnect does not replay timeline")
                Telemetry.state=7
                wait(lambda:"[Timeline Rhythm Triggers] Dispatched: stop" in (root/"obs-test.log").read_text(),"Timeline stop triggered")
                Telemetry.state=2;Telemetry.mode=1
                wait(lambda:client.scene()=="Generic","next gameplay starts timeline again")
                print("Actual three-plugin OBS integration: monitor-only, Aftermarket native cue, Timeline start/stop, explicit no-action overrides and reconnect deduplication PASS",flush=True)

        except Exception:
            if log:log.flush()
            print((root/"obs-test.log").read_text()[-10000:],file=sys.stderr)
            raise
        finally:
            stop()
            server.shutdown();server.server_close()

if __name__=="__main__":
    main()
