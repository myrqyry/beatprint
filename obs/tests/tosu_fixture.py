"""Local v2 WebSocket -> HTTP failover; full messages, not SC deltas."""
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

mode = sys.argv[1]
assert mode in ("close", "invalid", "silent", "oversize")
def request(conn):
    data = bytearray()
    while not data.endswith(b"\r\n\r\n"):
        part = conn.recv(1)
        if not part:
            raise EOFError()
        data.extend(part)
        assert len(data) < 16384
    return data.decode().split("\r\n")

def frame(conn, payload):
    if isinstance(payload, dict):
        payload = json.dumps(payload).encode()
    n = len(payload)
    header = bytes([129,n]) if n < 126 else bytes([129,126])+struct.pack("!H",n) if n <= 65535 else bytes([129,127])+struct.pack("!Q",n)
    conn.sendall(header+payload)

def snapshot(combo, breaking=False, errors=(-75,75)):
    return {"state":{"number":2},
            "beatmap":{"title":"Socket song","artist":"Fixture artist","checksum":"fixture",
                       "isBreak":breaking,"time":{"live":500,"lastObject":2000},
                       "stats":{"bpm":{"common":180}}},
            "play":{"combo":{"current":combo},"accuracy":98.5,"mods":{"name":"HD"},
                    "hitErrorArray":list(errors)},
            "performance":{"graph":{"xaxis":[0,500,1000,1500,2000],
                                    "series":[{"data":[1,5,2,4,1]}]}}}

def serve(listener, stop, failures, seen):
    try:
        conn, _ = listener.accept()
        with conn:
            conn.settimeout(5)
            lines = request(conn)
            assert lines[0].startswith("GET /websocket/v2 ")
            seen.append("ws")
            headers = dict(x.split(": ",1) for x in lines[1:] if ": " in x)
            key = next(v for k,v in headers.items() if k.lower()=="sec-websocket-key")
            accept = base64.b64encode(hashlib.sha1((key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
            conn.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+accept+b"\r\n\r\n")
            for _ in range(20):
                frame(conn,snapshot(42))
                if stop.wait(.05): return
            for _ in range(10):
                frame(conn,snapshot(43,True))
                if stop.wait(.05): return
            if mode == "invalid":
                frame(conn,b"not json")
            elif mode == "oversize":
                # Only the declared length is needed to reject the message.
                conn.sendall(bytes([129,127])+struct.pack("!Q",2*1024*1024+1))
            if mode != "close":
                # Keep the old socket open while accepting fallback: timeout,
                # invalid text and oversized headers must retire independently.
                client, _ = listener.accept()
            else:
                client = None
        if client is None:
            client, _ = listener.accept()
        listener.settimeout(.1)
        while not stop.is_set():
            with client:
                client.settimeout(5)
                lines=request(client)
                assert lines[0].startswith("GET /json/v2 "), lines[0]
                if seen[-1]!="http": seen.append("http")
                payload=json.dumps(snapshot(99,False,())).encode()
                client.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+str(len(payload)).encode()+b"\r\n\r\n"+payload)
            while not stop.is_set():
                try:
                    client, _ = listener.accept()
                    break
                except socket.timeout:
                    continue
    except Exception as exc:
        failures.append(repr(exc))

with socket.socket() as listener:
    listener.bind(("127.0.0.1",0));listener.listen(4);listener.settimeout(8)
    stop=threading.Event();failures=[];seen=[]
    server=threading.Thread(target=serve,args=(listener,stop,failures,seen),daemon=True);server.start()
    env=dict(os.environ,JKPS_TOSU_TEST_PORT=str(listener.getsockname()[1]))
    try:
        result=subprocess.run(sys.argv[2:],env=env,timeout=12)
    finally:
        stop.set()
    server.join(2)
    if failures or server.is_alive() or seen!=["ws","http"] or result.returncode:
        raise SystemExit(f"fixture {mode}: errors={failures}, seen={seen}, alive={server.is_alive()}, exit={result.returncode}")
