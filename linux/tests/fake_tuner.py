#!/usr/bin/env python3
"""Faux HDHomeRun local pour tester HomeRun Player sans toucher au vrai tuner.

    python3 tests/fake_tuner.py [--port 8090] [--ts fichier.ts] [--ts-ac4 fichier.ts] [--udp] [--real http://192.168.1.90:5004/auto]

Mêmes adresses qu'android/tools/fake_tuner.py : discover.json (avec UpgradeAvailable),
lineup.m3u, lineup_status.json, POST /lineup.post?scan=start|abort (scan simulé ~20 s).
Flux des chaînes :
  --ts F    chaque chaîne sert le fichier F (essais hors réseau, intégration continue) ;
  --ts-ac4 F  la chaîne 3 sert F (essai du relais AC-4 : image sans son lisible par VLC) ;
  --real U  chaque chaîne renvoie vers le vrai tuner U/v<n> (lecture seule) ;
  sinon     /stream/<n>.ts répond 503 (« aucun tuner libre »).
Guide : /guide.json renvoie un faux guide (le vrai vient de api.hdhomerun.com).
--udp : répond aussi à la détection (UDP 65001, protocole SiliconDust) comme un vrai HDHomeRun,
        avec l'adresse HTTP http://<ip>:<port> (balise 0x2A).
"""
import argparse
import json
import os
import socket
import struct
import threading
import time
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

CHANNELS = [("1", "TF1"), ("2", "France 2"), ("3", "France 3"), ("5", "France 5"), ("6", "M6"), ("7", "Arte")]
SCAN_SECONDS = 20
scan = {"start": 0.0, "abort": False}
opts = None


def status():
    if scan["start"] and not scan["abort"]:
        el = time.time() - scan["start"]
        if el < SCAN_SECONDS:
            p = int(el * 100 / SCAN_SECONDS)
            return {"ScanInProgress": 1, "Progress": p, "Found": int(p * len(CHANNELS) / 100)}
    return {"ScanInProgress": 0, "ScanPossible": 1, "Source": "Antenna", "SourceList": ["Antenna"]}


def fake_guide():
    now = int(time.time()) // 1800 * 1800
    out = []
    for n, name in CHANNELS:
        progs = [{"StartTime": now + i * 3600, "EndTime": now + (i + 1) * 3600,
                  "Title": f"{name} – émission {i + 1}", "Synopsis": "Programme de test."} for i in range(-1, 24)]
        out.append({"GuideNumber": n, "GuideName": name, "Guide": progs})
    return out


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def send(self, code, body, ctype="application/json"):
        b = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        u = urlparse(self.path)
        host = self.headers.get("Host", f"127.0.0.1:{opts.port}")
        if u.path == "/discover.json":
            self.send(200, json.dumps({
                "FriendlyName": "Faux HDHomeRun", "ModelNumber": "HDFX-4DT", "FirmwareName": "hdhomerun_fake",
                "FirmwareVersion": "20240101", "UpgradeAvailable": "20251201", "DeviceID": "FA4E0001",
                "DeviceAuth": "fake", "TunerCount": 4, "BaseURL": f"http://{host}",
                "LineupURL": f"http://{host}/lineup.json"}))
        elif u.path == "/lineup_status.json":
            self.send(200, json.dumps(status()))
        elif u.path == "/guide.json":
            self.send(200, json.dumps(fake_guide()))
        elif u.path == "/lineup.m3u":
            lines = ["#EXTM3U"]
            for n, name in CHANNELS:
                lines.append(f'#EXTINF:-1 channel-id="{n}" channel-number="{n}" tvg-name="{name}",{n} {name}')
                lines.append(f"{opts.real}/v{n}" if opts.real else f"http://{host}/stream/{n}.ts")
            self.send(200, "\n".join(lines) + "\n", "audio/x-mpegurl")
        elif u.path.startswith("/stream/"):
            ts = opts.ts_ac4 if opts.ts_ac4 and u.path == "/stream/3.ts" else opts.ts
            print("[fake_tuner] flux", u.path, "pour", self.headers.get("User-Agent", "?"), flush=True)
            if not ts:
                self.send(503, "no tuner available", "text/plain")
                return
            size = os.path.getsize(ts)
            self.send_response(200)
            self.send_header("Content-Type", "video/mp2t")
            self.send_header("Content-Length", str(size))
            self.end_headers()
            with open(ts, "rb") as f:
                while True:
                    b = f.read(188 * 512)
                    if not b:
                        break
                    try:
                        self.wfile.write(b)
                    except (BrokenPipeError, ConnectionResetError):
                        return
                    time.sleep(0.02)   # à peu près au rythme d'un flux réel
        else:
            self.send(404, "{}")

    def do_POST(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        if u.path == "/lineup.post" and q.get("scan") == ["start"]:
            scan["start"] = time.time()
            scan["abort"] = False
            self.send(200, "")
        elif u.path == "/lineup.post" and q.get("scan") == ["abort"]:
            scan["abort"] = True
            self.send(200, "")
        else:
            self.send(400, "{}")

    def log_message(self, fmt, *args):
        print("[fake_tuner]", fmt % args, flush=True)


def udp_responder():
    """Répond aux paquets « qui est là ? » (type 0x0002) par une réponse type 0x0003 + CRC32 (zlib)."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", 65001))
    while True:
        b, src = s.recvfrom(2048)
        ok = len(b) >= 8 and b[:2] == b"\x00\x02"
        n = 4 + ((b[2] << 8) | b[3]) if ok else 0
        ok = ok and len(b) >= n + 4 and struct.unpack("<I", b[n:n + 4])[0] == zlib.crc32(b[:n])
        print("[fake_tuner] découverte UDP de", src[0], "valide" if ok else "invalide", flush=True)
        if not ok:
            continue
        url = f"http://{src[0]}:{opts.port}".encode()
        body = bytes([0x01, 4, 0, 0, 0, 1, 0x02, 4, 0xFA, 0x4E, 0x00, 0x01, 0x2A, len(url)]) + url
        r = bytes([0, 3, 0, len(body)]) + body
        s.sendto(r + struct.pack("<I", zlib.crc32(r)), src)


def main():
    global opts
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8090)
    ap.add_argument("--ts", help="fichier .ts servi pour chaque chaîne")
    ap.add_argument("--ts-ac4", help="fichier .ts servi pour la chaîne 3 (essai du relais AC-4)")
    ap.add_argument("--udp", action="store_true", help="répondre à la détection UDP (port 65001)")
    ap.add_argument("--real", help="adresse des flux du vrai tuner, ex. http://192.168.1.90:5004/auto")
    opts = ap.parse_args()
    print(f"Faux HDHomeRun : http://127.0.0.1:{opts.port}/lineup.m3u", flush=True)
    if opts.udp:
        threading.Thread(target=udp_responder, daemon=True).start()
    ThreadingHTTPServer(("0.0.0.0", opts.port), H).serve_forever()


if __name__ == "__main__":
    main()
