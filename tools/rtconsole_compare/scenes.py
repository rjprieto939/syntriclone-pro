import json
base=[{"file":"vox.wav","role":"vocals"},{"file":"drums.wav","role":"drums"},{"file":"bass.wav","role":"bass"},{"file":"pad.wav","role":"piano"}]
def scene(name, ch=None, master=None, throw=None, seconds=3.0):
    chans=[]
    for i,b in enumerate(base):
        c=dict(b); c["settings"]=(ch or {}).get(i,{}); c["throw"]=bool(throw and i in throw); chans.append(c)
    m={"ret2":-40}
    m.update(master or {})
    json.dump({"sr":48000,"bpm":120,"seconds":seconds,"channels":chans,"master":m},open(f"scene_{name}.json","w"),indent=1)
    return name
ins=lambda t,p={}:{"ins":[{"native":t,"p":p,"bypass":False}]}
S=[]
S.append(scene("default"))
S.append(scene("clean",{i:{"tube":0} for i in range(4)},{"analog":0}))
S.append(scene("eq",{0:{"hf":8,"mid":-6,"midf":2500,"lf":6},1:{"lf":10,"lff":100,"hf":4,"hff":6000},2:{"mid":9,"midf":300},3:{"hf":-8,"lf":-6}}))
S.append(scene("eqcolor",{i:{"hf":12,"mid":12,"lf":12,"eqColor":100} for i in range(4)}))
S.append(scene("tube",{i:{"tube":100,"trim":6} for i in range(4)},{"analog":100}))
S.append(scene("lpf",{0:{"lpf":900,"res":8},1:{"lpf":2500,"res":2},2:{"lpf":300,"res":12},3:{"lpf":1500}}))
S.append(scene("phaser",{0:{"ph":70,"phRate":0.8},3:{"ph":100,"phRate":2}}))
S.append(scene("flanger",{0:{"fl":70,"flRate":0.5},3:{"fl":100,"flRate":1.5}}))
S.append(scene("gatecrush",{1:{"gate":True,"gThr":-25,"gRng":-60,"gRel":80},0:{"bits":8,"srate":11025},3:{"bits":6}}))
S.append(scene("pangroups",{0:{"pan":-0.6,"b12":True,"blr":False},1:{"pan":0.4,"b34":True},2:{"pan":0.8},3:{"pan":-0.3,"b12":True}},{"groups":[{"vol":-3,"pan":-0.5},{"vol":2,"pan":0.7},{"vol":0,"pan":-1},{"vol":-6,"pan":1}]}))
S.append(scene("faders",{0:{"vol":-6,"pad":True,"trim":12},1:{"vol":4},2:{"mute":True},3:{"vol":-20}},{"vol":-3}))
S.append(scene("echo",{0:{"fb":6},1:{"fb":3}},{"ret2":0,"fbM":2}))
S.append(scene("digital",{},{"machine":"digital20"}))
S.append(scene("fat",{0:{"cOn":True,"cThr":-30,"cRatio":6,"lOn":True,"lThr":-6,"hpf":150,"dEq":True,"eqB":[{"f":100,"g":4,"q":0.7,"sh":True},{"f":400,"g":-5,"q":2},{"f":2500,"g":6,"q":1},{"f":8000,"g":3,"q":0.7,"sh":True}]}}))
for t,p in [("comp",{"thr":-30,"ratio":6}),("gate",{"thr":-30}),("eq",{"low":6,"mid":-8,"high":5}),("echo",{}),("flanger",{}),("phaser",{}),("chorus",{}),("sat",{"drive":18}),
            ("fet76",{"input":24}),("opto2a",{"peak":70}),("busvca",{"thr":-25}),("varimu",{"thr":-30,"tube":80}),("strip737",{"drive":70,"comp":60,"low":5,"mid":4,"high":6}),
            ("clarity",{"focus":8,"clarity":9})]:
    S.append(scene("ins_"+t,{0:ins(t,p),1:ins(t,p),3:ins(t,p)}))
S.append(scene("reverb",{0:{"efx":7},1:{"efx":5}}))
S.append(scene("insreverb",{0:ins("reverb",{"mix":40})}))
S.append(scene("dub",{},{"dub":{"fb":0.6}},throw=[0,1]))
S.append(scene("masterins",{},{"ins":[{"native":"busvca","p":{"thr":-20},"bypass":False},{"native":"eq","p":{"high":4},"bypass":False}]}))
S.append(scene("tape15",{},{"machine":"reel15"}))
S.append(scene("cassette",{},{"machine":"cassette","mQuality":"lofi"}))
json.dump(S,open("scenes.json","w"))
print(len(S))
