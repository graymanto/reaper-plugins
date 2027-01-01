-- Tests for Capture_lib.lua. Runs in REAPER or any Lua 5.3 or later: lua tests/Capture_test.lua
local here = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or "./"
local L = dofile((CAPTURE_LIB or here .. "../Scripts/Grayman/Capture_lib.lua"))
local out, passed, failed = {}, 0, 0
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 out[#out + 1] = ("FAILED: %s (line %d)"):format(what, debug.getinfo(2, "l").currentline) end end
local function say(...) out[#out + 1] = string.format(...) end

local seed = 1
local function random() seed = (seed * 1103515245 + 12345) % 2147483648 return seed / 2147483648 end
local function normal() return math.sqrt(-2 * math.log(1 - random())) * math.cos(2 * math.pi * random()) end

-- Parts as { beat, pitch, length, velocity }, in beats
local function part(text, unit, notes) local list, at = {}, 0 for c in text:gmatch("%S") do if c ~= "." then local n = notes[c] for _, p in ipairs(type(n) == "table" and n or { n }) do list[#list + 1] = { at, p, unit * .9, c:match("%u") and 108 or 82 } end end at = at + unit end return list, at end
local function join(...) local all = {} for _, p in ipairs { ... } do for _, n in ipairs(type(p) == "table" and p or {}) do all[#all + 1] = n end end return all end
local C, Am, F, G = { 48, 60, 64, 67 }, { 45, 60, 64, 69 }, { 41, 60, 65, 69 }, { 43, 59, 62, 67 }
local PARTS = {
  { "drums", (join(part("K...K...K...K...K...K...K...K...", .25, { K = 36 }), part("....S.......S.......S.......S...", .25, { S = 38 }), part("h.h.h.h.h.h.h.h.h.h.h.h.h.h.h.hh", .25, { h = 42 }))), 8 },
  { "sixteenth bass", (part("A..aa.a.A..a.aa.F..ff.f.G..g.gg.", .25, { A = 33, a = 33, F = 29, f = 41, G = 31, g = 43 })), 8 },
  { "chords", (part("C...a...F...g.g.C...a...F...g...", .5, { C = C, a = Am, F = F, g = G })), 16 },
  { "tune", (part("C.e.g.e.F.a.g...E.d.c.d.e.d.c...", .5, { C = 60, e = 64, g = 67, F = 65, a = 69, E = 64, d = 62, c = 60 })), 16 },
  { "syncopated", (part("C..c..c.C..c..c.G..g..g.F..f..f.", .25, { C = 48, c = 60, G = 43, g = 55, F = 41, f = 53 })), 8 },
  { "arpeggio", (part("CegcegceAcecaecaFacfacfaGbdgbdgb", .25, { C = 48, e = 64, g = 67, c = 60, A = 45, a = 57, F = 41, f = 65, G = 43, b = 59, d = 62 })), 8 },
}
local function play(notes, length, o)
  local list, step = {}, 60 / o.bpm
  for round = 0, (o.rounds or 1) - 1 do for _, n in ipairs(notes) do
    if random() >= (o.drop or 0) then
      local beat = n[1] + round * length
      local late = (o.swing and (beat * 4) % 2 == 1) and o.swing * .25 or 0
      local at = (o.start or 3.7) + (beat + late) * step * (1 + (o.drift or 0) * beat / (length * (o.rounds or 1))) + (o.jitter or .008) * normal()
      list[#list + 1] = { at = at, off = at + n[3] * step, pitch = n[2], velocity = math.max(1, math.min(127, math.floor(n[4] + 6 * normal()))), channel = 0 }
    end
  end end
  return list
end

-- Many performances: how often the tempo, the downbeat and the loop come out right.
local tries, tempo, octave, down, loop = 0, 0, 0, 0, 0
local by = {}
for _, p in ipairs(PARTS) do
  local right, all = 0, 0
  for bpm = 72, 160, 8 do for kind = 1, 5 do
    local o = { bpm = bpm + random() * 6, jitter = kind == 1 and .004 or .011, swing = kind == 3 and .25 or nil, rounds = kind == 4 and 3 or kind == 5 and 2 or 1, drop = kind == 5 and .05 or 0, drift = kind == 5 and .02 or 0 }
    local notes = play(p[2], p[3], o)
    local f = L.analyse(notes, { bar = 4 })
    tries, all = tries + 1, all + 1
    local ratio = f and (60 / f.beat) / (o.bpm / (1 + (o.drift or 0))) or 0
    local same = math.abs(ratio - 1) < .012
    for _, r in ipairs { 1, 2, .5 } do if math.abs(ratio / r - 1) < .012 then octave = octave + 1 end end
    if same then
      tempo, right = tempo + 1, right + 1
      local off = ((f.zero - notes[1].at) / f.beat) % 4
      if math.min(off, 4 - off) < .15 then down = down + 1 end
      -- The loop is the part, or a shorter piece of it that repeats
      if (p[3] / 4) % f.loop.bars == 0 then loop = loop + 1 end
    end
  end end
  by[#by + 1] = ("%s %d/%d"):format(p[1], right, all)
end
say("%d performances: tempo %.0f%%, or half or double %.0f%%; of those with the tempo right, downbeat %.0f%%, loop %.0f%%", tries, 100 * tempo / tries, 100 * octave / tries, 100 * down / tempo, 100 * loop / tempo)
say("tempo by part: %s", table.concat(by, ", "))
check(tempo / tries > .78 and octave / tries > .95 and down / tempo > .9 and loop / tempo > .9, "good enough on average")
-- A tempo to expect settles most of the halves and doubles
local near, all_near = 0, 0
for _, p in ipairs(PARTS) do for bpm = 72, 160, 8 do local f = L.analyse(play(p[2], p[3], { bpm = bpm }), { bar = 4, hint = bpm * 1.1 }) all_near = all_near + 1 if math.abs(60 / f.beat / bpm - 1) < .012 then near = near + 1 end end end
say("with a tempo to expect: %d of %d", near, all_near) check(near / all_near > .93, "with a tempo to expect")
-- A tempo to expect must not talk it into something else
local held, all_held = 0, 0
for _, p in ipairs(PARTS) do for bpm = 88, 124, 6 do for _, hint in ipairs { bpm * 1.3, bpm * .75, bpm * 1.46 } do local notes = play(p[2], p[3], { bpm = bpm }) local a, b = L.analyse(notes, { bar = 4 }), L.analyse(notes, { bar = 4, hint = hint }) all_held = all_held + 1 local r = a.beat / b.beat for _, k in ipairs { .5, 1, 2 } do if math.abs(r / k - 1) < .012 then held = held + 1 end end end end end
say("with another tempo expected: the same, half or double in %d of %d", held, all_held) check(held / all_held > .93, "a wrong expectation")
-- A riff that stays the same over changing chords, or over a changing bass, is not one bar long
local riff = part("abcdcba.abcdcba.abcdcba.abcdcba.", .5, { a = 72, b = 74, c = 76, d = 79 })
local whole, all_whole = 0, 0
for _, under in ipairs { part("C.......A.......F.......G.......", .5, { C = C, A = Am, F = F, G = G }), (part("C.C.C.C.A.A.A.A.F.F.F.F.G.G.G.G.", .5, { C = 36, A = 33, F = 29, G = 31 })) } do
  for bpm = 80, 140, 6 do for rounds = 1, 2 do
    local f = L.analyse(play(join(under, riff), 16, { bpm = bpm, rounds = rounds }), { bar = 4, hint = bpm })
    all_whole = all_whole + 1 if f.loop.bars == 4 then whole = whole + 1 end
  end end
end
say("a riff over changing chords: whole in %d of %d", whole, all_whole) check(whole / all_whole > .9, "a riff over changing chords")
-- Triplets, and a pick-up of one beat
local shuffle = join((part("C.eg.eC.eg.eF.ac.aG.bd.b", 1 / 3, { C = 48, e = 64, g = 67, F = 41, a = 65, c = 60, G = 43, b = 59, d = 62 })))
local three = 0 for bpm = 80, 140, 5 do local f = L.analyse(play(shuffle, 8, { bpm = bpm }), { bar = 4 }) if f.split == 3 and math.abs(60 / f.beat / bpm - 1) < .012 then three = three + 1 end end
say("triplets: %d of 13", three) check(three >= 10, "triplets")
-- The start can be moved by hand when there is a pick-up
local up = { { -1, 67, .45, 70 }, { -.5, 69, .45, 70 } } for _, n in ipairs(PARTS[3][2]) do up[#up + 1] = n end
local g = L.analyse(play(up, 16, { bpm = 100, jitter = 0 }), { bar = 4, beat = .6, keep_tempo = true }) L.move_start(g, 1) check(math.abs(g.zero - 3.7) < .01 or g.pickup, "moved to the one")

-- With the tempo known
local good, all = 0, 0
for _, p in ipairs(PARTS) do for bpm = 70, 170, 20 do local notes = play(p[2], p[3], { bpm = bpm }) local f = L.analyse(notes, { bar = 4, beat = 60 / bpm, keep_tempo = true }) all = all + 1 local off = ((f.zero - notes[1].at) / f.beat) % 4 if math.min(off, 4 - off) < .15 and (p[3] / 4) % f.loop.bars == 0 then good = good + 1 end end end
say("with the tempo known: %d of %d", good, all) check(good / all > .9, "with the tempo known")

-- Played along with the song: nothing is guessed
local f = L.analyse(play(PARTS[4][2], 16, { bpm = 120, start = 2 }), { bar = 4, beat = .5, zero = 0 })
check(f.zero == 0 and f.beat == .5 and f.loop.from == 0 and f.loop.bars == 5, "along with the song")

-- The cut
local exact = play(PARTS[4][2], 16, { bpm = 100, jitter = 0 })
f = { zero = 3.7, beat = .6, split = 4, bar = 4, loop = { from = 0, bars = 4 } }
local notes, others, length = L.cut(exact, f)
check(#notes == #exact and length == 16 and math.abs(notes[2].at - 1) < 1e-6 and math.abs(notes[2].off - 1.45) < 1e-6, "places in beats")
f.loop = { from = 1, bars = 1 } notes = L.cut(exact, f) check(#notes == 3 and notes[1].at == 0 and notes[1].pitch == 65, "one bar of it")
local loose = { { at = 0, off = .2, pitch = 60, velocity = 90, channel = 0 }, { at = .46, off = 9, pitch = 62, velocity = 90, channel = 0 }, { at = 1.98, off = 2.2, pitch = 64, velocity = 90, channel = 0 }, others = { { at = 1, bytes = "x" }, { at = 5, bytes = "y" } } }
f = { zero = .02, beat = .5, split = 4, bar = 4, loop = { from = 0, bars = 1 } }
notes, others = L.cut(loose, f) check(#notes == 2 and notes[1].at == 0 and notes[2].off == 4 and #others == 1 and math.abs(others[1].at - 1.96) < 1e-9, "a note just before the end belongs to the next bar, and one that rings on stops at the end")
notes = L.cut(loose, f, 1) check(notes[2].at == 1, "tightened") notes = L.cut(loose, f, .5) check(math.abs(notes[2].at - .94) < 1e-9, "half way")
f.pickup = true notes = L.cut({ { at = -.48, off = -.3, pitch = 55, velocity = 90, channel = 0 }, loose[1] }, f) check(#notes == 2 and notes[2].pitch == 55 and math.abs(notes[2].at - 3) < 1e-9, "a pick-up leads back in")
notes = L.cut({ { at = .02, off = 1, pitch = 60, velocity = 90, channel = 0 }, { at = .52, off = 1.2, pitch = 60, velocity = 90, channel = 0 } }, { zero = .02, beat = .5, split = 4, bar = 4, loop = { from = 0, bars = 1 } }) check(math.abs(notes[1].off - 1) < 1e-9, "no key held twice")

-- Phrases and odd input
local history = {} for i = 0, 2 do for k = 0, 3 do history[#history + 1] = { at = i * 10 + k * .5, off = i * 10 + k * .5 + .3, pitch = 60 + i, velocity = 80, channel = 0 } end end
local phrases = L.phrases(history) check(#phrases == 3 and #phrases[3] == 4 and phrases[3][1].pitch == 62, "phrases")
check(#L.phrases({}) == 0 and L.analyse({}, {}) == nil and L.analyse({ history[1] }, {}) == nil, "too little to go on")
f = L.analyse({ history[1] }, { beat = .5, keep_tempo = true }) check(f and f.loop.bars == 1 and f.zero == 0, "one note at a known tempo")
check(L.analyse({ history[1], history[1], history[1], history[1] }, {}) == nil, "one chord has no tempo")
check(L.tidy_tempo(60 / 119.9) == 120 and L.tidy_tempo(60 / 97.46) == 97.5 and L.tidy_tempo(60 / 95.8, 5) == 96 and L.tidy_tempo(60 / 95.8, 30) == 95.8 and L.loop_for(3) == 4 and L.loop_for(9) == 12, "tidy")
-- A last note on the next downbeat, and a pick-up
local closed = play(PARTS[4][2], 16, { bpm = 100, jitter = .003 }) closed[#closed + 1] = { at = 3.7 + 16 * .6, off = 3.7 + 17 * .6, pitch = 60, velocity = 90, channel = 0 }
f = L.analyse(closed, { bar = 4 }) check(f.loop.bars == 4 and f.closed, "the last note closes the loop")
local start = os.clock() local long = play(PARTS[1][2], 8, { bpm = 124, rounds = 45 }) f = L.analyse(long, { bar = 4 }) local took = os.clock() - start
check(took < 1 and math.abs(60 / f.beat - 124) < 1 and f.loop.bars <= 2, "three minutes of drums") say("%d notes took %.2f s", #long, took)

out[#out + 1] = ("%d checks passed, %d failed"):format(passed, failed)
CAPTURE_RESULT = table.concat(out, "\n")
if RESULT then local f = io.open(RESULT, "w") f:write(CAPTURE_RESULT, "\nDONE\n") f:close() end
if not reaper then print(CAPTURE_RESULT) os.exit(failed == 0 and 0 or 1) end
