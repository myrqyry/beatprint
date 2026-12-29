"""Original illustrative scene backdrop and synthetic SC transport for native OBS captures."""
import asyncio,json,sys,time,uuid,subprocess
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont

def setup(cfg,assets,theme):
    def uid(n): return str(uuid.uuid5(uuid.NAMESPACE_URL,'beatprint-demo:'+n))
    def source(n,k,s): return dict(name=n,uuid=uid(n),id=k,versioned_id=k,enabled=True,volume=1.0,mixers=0,settings=s)
    def item(n,i,x,y,scale=1): return dict(name=n,source_uuid=uid(n),id=i,visible=True,locked=True,pos=dict(x=x,y=y),scale=dict(x=scale,y=scale))
    fonts='/usr/share/fonts/truetype/dejavu/'
    def font(sz): return ImageFont.truetype(fonts+'DejaVuSans-Bold.ttf',sz)
    names=['Session overview','Chart lab','Companion corner','Practice desk']
    sources=[]
    parent='Four-key rhythm input'
    sources.append(source(parent,'jkps.key-overlay',dict(keys='d:D,f:F,j:J,k:K',columns=4, key_colors='#acdcb8,#efb8a0,#b1cfe9,#e8d6a3',key_width=98,key_height=66,gap=8,trail_height=104,trail_ms=1800,graph=True,graph_height=70, rhythm=True,rhythm_seconds=4,rhythm_row=18,subdivision=4,chart_clock=True,chart_age_ms=15,tosu=False,map_view=False,telemetry_provider='sc',sc_port=28991,practice_attempts=True, font='Bricolage Grotesque',background=0,graph_color=0xff9bdab1)))
    panels={'Tap history':'rhythm','Input balance':'lane-balance','Stream activity':'streams','Chart clock':'chart-timing','Game telemetry':'game','Timing summary':'timing-summary','Practice statistics':'practice','Chord activity':'chords','Input activity':'activity-map','Rate comparison':'rate-comparison'}
    for n,p in panels.items():
        sources.append(source(n,'jkps.linked-hud',dict(hud_link=uid(parent),hud_panel=p,hud_width=320)))
    for n,seed in [('Little companion','classic'),('Seeded companion','seeded')]:
        sources.append(source(n,'jkps.companion',dict(companion_link=uid(parent),character_preset=seed, character_seed='85123',companion_labels=True,companion_fingers=True,companion_reactions=True,companion_finish='pearl')))
    layouts=[
       [(parent,50,120,1.05),('Input balance',570,125,1),('Stream activity',570,310,1),('Game telemetry',930,125,1),('Little companion',930,360,.83)],
       [(parent,50,120,1),('Chart clock',530,130,1.12),('Timing summary',530,345,1.12),('Tap history',920,130,1),('Game telemetry',920,320,1)],
       [(parent,50,120,.93),('Little companion',510,180,1),('Seeded companion',890,180,1),('Input activity',540,530,.9)],
       [(parent,50,120,1),('Practice statistics',545,125,1.08),('Chord activity',930,125,1),('Rate comparison',930,270,1),('Stream activity',545,450,1.08)]
    ]
    for idx,(n,layout) in enumerate(zip(names,layouts)):
        im=Image.new('RGB',(1280,720),'#132421'); d=ImageDraw.Draw(im)
        for x in range(0,1280,32): d.line((x,0,x,720),fill='#1a2d29')
        for y in range(0,720,32): d.line((0,y,1280,y),fill='#1a2d29')
        d.rectangle((0,0,1280,95),fill='#1d332d')
        d.rectangle((50,23,60,70),fill='#a9dfb4')
        d.text((78,20),n.upper(),font=font(36),fill='#dce8dc')
        d.text((80,65),'BEATPRINT  /  RHYTHM WORKSHOP  /  DEMO SESSION',font=font(13),fill='#9db8a9')
        d.text((50,683),'ORIGINAL DEMO BACKDROP  ·  SYNTHETIC INPUT AND LOCAL TELEMETRY',font=font(13),fill='#a6bdb0')
        fname=f'backdrop-{idx}.png';im.save(assets/fname)
        backdrop=n+' backdrop'; sources.append(source(backdrop,'image_source',dict(file='/mnt/'+fname)))
        items=[item(backdrop,1,0,0)]+[item(a,j+2,x,y,s) for j,(a,x,y,s) in enumerate(layout)]
        sc=source(n,'scene',dict(items=items,id_counter=len(items),custom_size=False));sc['canvas_uuid']='6c69626f-6273-4c00-9d88-c5136d61696e';sources.append(sc)
    collection=dict(name='Beatprint demo',sources=sources,scene_order=[dict(name=n,uuid=uid(n)) for n in names],current_scene=names[0],current_program_scene=names[0],current_transition='Fade',transition_duration=300,groups=[],canvases=[],modules={'jkps_scene_director_v1':json.dumps(dict(version=1,enabled=False,observeOnly=False,protect=True,delay=250,provider='sc',port=28991,rules=[dict(state=state,mode=-1,scene=uid(name),switch=True,transition='',duration=300,visibility=[]) for state,name in [(1,names[0]),(3,names[1]),(4,names[3])]]))},version=2)
    (cfg/'basic/scenes').mkdir(parents=True);(cfg/'basic/scenes/BeatprintDemo.json').write_text(json.dumps(collection))
    (cfg/'basic/profiles/Untitled').mkdir(parents=True)
    (cfg/'basic/profiles/Untitled/basic.ini').write_text('[General]\nName=Untitled\n[Video]\nBaseCX=1280\nBaseCY=720\nOutputCX=1280\nOutputCY=720\nFPSCommon=30\n')
    (cfg/'global.ini').write_text('[General]\nFirstRun=false\n[Basic]\nProfile=Untitled\nProfileDir=Untitled\nSceneCollection=Beatprint demo\nSceneCollectionFile=BeatprintDemo\n[BasicWindow]\nPreviewEnabled=true\n')
    (cfg/'user.ini').write_text('[General]\nFirstRun=true\nConfirmOnExit=false\n[Appearance]\nTheme='+theme+'\nFontScale=10\nDensity=-2\n')
async def launch(args):
    import websockets
    async def handler(ws):
        await ws.recv()
        start=time.monotonic()
        await ws.send(json.dumps(dict(status=2,mapid=12,titleRoman='Paper Lanterns',artistRoman='Demo artist',creator='Demo mapper',mStars=5.25,maxCombo=500,c300=40,c100=2,c50=0,score=123456,currentMaxCombo=42,acc=98.5,combo=42,ppIfMapEndsNow=123,unstableRate=90,hitErrors=[-18,9,-4,14,2,-12],time=1,totaltime=180000,currentBpm=240,mods='DT',isBreakTime=0,mapStrains={'0':1,'25000':4,'60000':7,'100000':3,'180000':1},mapTimingPoints=[{'startTime':0,'beatLength':375}])))
        try:
            i=0
            while True:
                await asyncio.sleep(.1);i+=1
                await ws.send(json.dumps(dict(time=1+1.5*(time.monotonic()-start),combo=42+i//3,c300=40+i//3,score=123456+i*100)))
        except websockets.ConnectionClosed: pass
    async with websockets.serve(handler,'127.0.0.1',28991):
        child=await asyncio.create_subprocess_exec(*args)
        return await child.wait()
if __name__=='__main__':
    if sys.argv[1]=='setup':setup(Path(sys.argv[2]),Path(sys.argv[3]),sys.argv[4])
    else:raise SystemExit(asyncio.run(launch(sys.argv[2:])))
