#!/bin/bash
for s in $(python3 -c "import json;print(' '.join(json.load(open('scenes.json'))))"); do
  XSTUDIO_RTC_SCENE=/home/claude/rtcmp/scene_$s.json XSTUDIO_RTC_OUT=/home/claude/rtcmp/cpp_$s.wav /home/claude/syntriclone-pro/build/SyntriDspTests_artefacts/Release/SyntriDspTests >/dev/null 2>&1 || echo "FAIL $s"
done
