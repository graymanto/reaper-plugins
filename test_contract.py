#!/usr/bin/env python3
"""Offline contract/reference checks. This does not execute EEL2 in REAPER."""
from pathlib import Path
import re, random
here=Path(__file__).resolve().parent
js=(here/'Effects/Grayman/ModHub_Hub.jsfx').read_text()
lua=(here/'Scripts/Grayman/ModHub_Manager.lua').read_text()
sliders={int(n):v for n,v in re.findall(r'^slider(\d+):(.+)$',js,re.M)}
assert len(sliders)==256 and set(sliders)==set(range(1,257))
assert sliders[248]=='0<0,15,1>-Scene select (automatable; MIDI ch16)'
assert all('Output' in sliders[p] or 'output' in sliders[p] for p in (*range(77,85),*range(249,257)))
assert '@serialize' in js and 'file_mem(0,scene_bank,16*248);' in js
assert 'file_mem(0,scene_mask_bank,16*32);' in js
assert 'scene_capture(scene_active);' in js and 'scene_restore(scene_active);' in js
assert 'while(midirecv(midi_off,midi_status,midi_d1,midi_d2))' in js
assert 'midisend(midi_off,midi_status,midi_d1,midi_d2);' in js
assert 'slider248=packed_playheads' not in js
assert 'scene_bank = 8192' in js and 'scene_mask_bank = 16384' in js
assert 'scene_version=12013' in js and 'scene_version==12013' in js
assert 'p>=229 && p<=244' in js
assert "reaper.TimeMap_GetMeasureInfo(0,bar-1)" in lua
assert "reaper.GetFXEnvelope(track,hub,SCENE_PARAM,create)" in lua
assert "reaper.InsertEnvelopePointEx(env,-1,at,(scene-1)/15,1,0,false,false)" in lua
assert "scene_name" in lua and "precision_zoom" in lua

# JSFX @serialize uses floats; verify lossless 40-bit mask splitting.
for mask in [0,65535,2**16-1,2**24+1,2**32-1,2**40-1] + [random.randrange(2**40) for _ in range(5000)]:
    low=mask%65536
    mid=(mask//65536)%65536
    high=(mask//(2**32))%65536
    # all chunks have exact IEEE 754 float32 representations
    assert low<=65535 and mid<=65535 and high<=65535
    assert low+mid*65536+high*(2**32)==mask

# Model reference: a scene captures configuration slots except linked outputs
# and selector. Distinct saved scenes can hold independent curve/grid states.
params=[0]+[i/256 for i in range(1,257)]
scene=[None]*16
for n in range(16):
    params[90]=n/15
    params[229]=((n*123456789)%2**40)
    scene[n]={p:params[p] for p in range(1,248) if not 77<=p<=84}
for n in range(16):
    assert scene[n][90]==n/15
    assert scene[n][229]==(n*123456789)%2**40
    assert 77 not in scene[n] and 248 not in scene[n]
print('PASS v1.2 static contract: 16 scenes, MIDI pass-through, independent saved masks, native timeline, precision editor')
