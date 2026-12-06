"""Prueba del motor congelado tal como lo usa XStudio (sin modelos de IA): ping, extensiones y golpes."""
import json, subprocess, sys, tempfile, os
import numpy as np
import soundfile as sf

cmd = sys.argv[1:]
tmp = tempfile.mkdtemp()
sr = 44100
y = np.zeros(sr * 3)
truth = [0.25, 0.9, 1.6, 2.2]
for t0 in truth:
    t = np.arange(int(0.4 * sr)) / sr
    s = int(t0 * sr)
    y[s:s + t.size] += np.sin(2 * np.pi * 50 * t * (1 + 3 * np.exp(-t * 25))) * np.exp(-t * 7)
wav = os.path.join(tmp, "k.wav")
sf.write(wav, np.stack([y, y]).T * 0.8, sr)
env = dict(os.environ, XTRAKER_DATA_DIR=os.path.join(tmp, "data"))
p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8", env=env)
reqs = [{"id": 1, "method": "ping"}, {"id": 2, "method": "xs.version"}, {"id": 3, "method": "xs.hits", "params": {"path": wav}},
        {"id": 4, "method": "analyze", "params": {"path": wav}}]
for r in reqs:
    p.stdin.write(json.dumps(r) + "\n")
p.stdin.flush()
got = {}
for line in p.stdout:
    m = json.loads(line)
    if "id" in m and "event" not in m:
        got[m["id"]] = m
        if len(got) == len(reqs):
            break
p.kill()
for k, v in sorted(got.items()):
    print(k, json.dumps(v)[:300])
assert got[1]["result"]["pong"], "ping"
assert "result" in got[2], "extensiones de XStudio no registradas"
hits = [h["t"] for h in got[3]["result"]["hits"]]
assert len(hits) == len(truth) and all(abs(a - b) < 0.005 for a, b in zip(hits, truth)), f"golpes {hits}"
assert "result" in got[4], "analyze"
print("MOTOR OK")
