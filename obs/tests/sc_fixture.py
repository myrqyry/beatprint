"""Exercise real WebSocket subscription and incremental updates, not an osu! process."""
import base64
import hashlib
import json
import os
import socket
import struct
import subprocess
import sys
import threading
import time

def exact(conn, n):
    out = bytearray()
    while len(out) < n:
        chunk = conn.recv(n-len(out))
        if not chunk:
            raise EOFError()
        out.extend(chunk)
    return bytes(out)

def receive(conn):
    a, b = exact(conn, 2)
    assert a & 15 == 1 and b & 128, "expected masked text subscription"
    n = b & 127
    if n == 126:
        n = struct.unpack("!H", exact(conn, 2))[0]
    elif n == 127:
        n = struct.unpack("!Q", exact(conn, 8))[0]
    assert n < 4096
    mask = exact(conn, 4)
    return json.loads(bytes(v ^ mask[i % 4] for i, v in enumerate(exact(conn, n))))

def send(conn, data):
    payload = json.dumps(data).encode()
    header = bytes([129, len(payload)]) if len(payload) < 126 else bytes([129,126])+struct.pack("!H",len(payload))
    conn.sendall(header+payload)

def serve(listener, errors, stop):
    try:
        conn, _ = listener.accept()
        with conn:
            conn.settimeout(5)
            request = bytearray()
            while not request.endswith(b"\r\n\r\n"):
                request.extend(exact(conn, 1))
                assert len(request)<16384
            lines=request.decode().split("\r\n")
            assert lines[0].startswith("GET /tokens?bulkUpdates=MainPipeline,LiveTokens&updatesPerSecond=15 ")
            headers=dict(x.split(": ",1) for x in lines[1:] if ": " in x)
            key=next(v for k,v in headers.items() if k.lower()=="sec-websocket-key")
            accept=base64.b64encode(hashlib.sha1((key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
            conn.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+accept+b"\r\n\r\n")
            tokens=receive(conn)
            assert all(key in tokens for key in ("hitErrors","status","combo","miss","sliderBreaks","isBreakTime","c300","c100","c50","geki","katsu","score","currentMaxCombo","creator","mStars","maxCombo"))
            payload=dict(status=2,mapid=12,titleRoman="Fixture song",artistRoman="Fixture artist",creator="Fixture mapper",mStars=5.25,maxCombo=500,c300=40,c100=2,c50=0,geki=0,katsu=0,score=123456,currentMaxCombo=42,acc=98.5,combo=42,ppIfMapEndsNow=123,unstableRate=90,hitErrors=[-75,75],time=10,totaltime=40000,currentBpm=180,mods="HD")
            if "mapStrains" in tokens:
                assert "mapTimingPoints" in tokens
                payload.update(mapStrains={"0":1,"10000":5,"20000":2,"30000":4,"40000":1},mapTimingPoints=[{"startTime":0,"beatLength":500},{"startTime":8000,"beatLength":250}])
            if "--chart-clock" in sys.argv:
                assert "mapTimingPoints" in tokens
                payload.update(time=1,currentBpm=240,mods="DT",isBreakTime=0,
                               mapTimingPoints=[{"startTime":0,"beatLength":375},{"startTime":100000,"beatLength":500}])
                start=time.monotonic()
                send(conn,payload)
                for i in range(1,51):
                    if stop.wait(max(0,start+i*.1-time.monotonic())):
                        return
                    send(conn,{"time":1+1.5*(time.monotonic()-start)})
                send(conn,{"isBreakTime":1})
                stop.wait(3)
                return
            send(conn,payload)
            time.sleep(.15)
            send(conn,dict(combo=43,miss=1,sliderBreaks=2,isBreakTime=1,c300=41,currentMaxCombo=43,score=123999))
            # Leave the connection open long enough for the native frame assertion.
            stop.wait(1.8)
    except Exception as exc:
        errors.append(repr(exc))

with socket.socket() as listener:
    listener.bind(("127.0.0.1",0));listener.listen(1);listener.settimeout(60)
    stop=threading.Event();errors=[]
    server=threading.Thread(target=serve,args=(listener,errors,stop),daemon=True);server.start()
    env=dict(os.environ,JKPS_SC_TEST_PORT=str(listener.getsockname()[1]))
    try:
        result=subprocess.run(sys.argv[1:],env=env,timeout=90)
    finally:
        stop.set()
    server.join(2)
    if errors or server.is_alive() or result.returncode:
        raise SystemExit(f"fixture errors={errors}, server_alive={server.is_alive()}, exit={result.returncode}")
