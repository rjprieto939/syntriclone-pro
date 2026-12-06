import asyncio, json, sys
from playwright.async_api import async_playwright
scenes=json.load(open('/home/claude/rtcmp/scenes.json'))
if len(sys.argv)>1: scenes=sys.argv[1:]
JS = """async (name) => {
  const sc = await (await fetch('/rtcmp/scene_'+name+'.json')).json();
  const len = Math.round(sc.sr*sc.seconds);
  const octx = new OfflineAudioContext(2, len, sc.sr);
  await crushReady(octx);
  const tracks = [];
  for (const c of sc.channels) {
    const raw = await (await fetch('/rtcmp/'+c.file)).arrayBuffer();
    let buf = await octx.decodeAudioData(raw); buf = monoFold(buf);
    tracks.push({ role: c.role, buffer: buf, s: migrateChannel(c.role, c.settings) });
  }
  const masterS = migrateMaster(sc.master);
  const g = buildGraph(octx, tracks, masterS, sc.bpm, { instant: true });
  g.ch.forEach((c, i) => { const src = octx.createBufferSource(); src.buffer = tracks[i].buffer; src.connect(c.input); src.start(0);
     if (sc.channels[i].throw) c.dubSend.gain.value = 1; });
  const out = await octx.startRendering();
  const wav = encodeWav(out);
  await fetch('/save/js_'+name+'.wav', { method: 'POST', body: wav });
  return out.length;
}"""
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome')
        pg = await b.new_page()
        pg.on('console', lambda m: print('CONSOLE', m.text) if m.type=='error' else None)
        await pg.goto('http://127.0.0.1:8799/'); await pg.wait_for_timeout(800)
        for s in scenes:
            n = await pg.evaluate(JS, s); print(s, n)
        await b.close()
asyncio.run(main())
