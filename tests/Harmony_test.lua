-- Tests Harmony_lib.lua. Run with: lua tests/Harmony_test.lua
local here = (arg and arg[0] or debug.getinfo(1, "S").source:sub(2)):match("^(.*)tests[/\\]") or "./"
local H = dofile(here .. "Scripts/Grayman/Harmony_lib.lua")
local passed, failed = 0, 0
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 print("FAILED " .. what) end end

local names, families, seen = 0, 0, {}
for line in io.lines(here .. "tests/song_names.txt") do
  if line ~= "" and line:sub(1, 1) ~= "#" then
    local kind, text, name, rest = line:match("^(%w+)|([^|]*)|?([^|]*)|?([^|]*)$")
    names = names + 1
    local s, c = H.read_scale(text), H.read_chord(text)
    if kind == "family" then
      families = families + 1
      local f, want = H.FAMILIES[families], {}
      for w in name:gmatch("%S+") do want[#want + 1] = H.read_chord("C" .. w).name end
      check(f[1] == text and table.concat(f, " ", 2) == table.concat(want, " "), "the row " .. text)
      for i = 2, #f do if seen[f[i]] then check(false, f[i] .. " is there twice") end seen[f[i]] = true end
    elseif kind == "none" then check(not s and not c, "not a name: " .. text)
    elseif kind == "scale" then check(s and H.scale_name(s) == name and s.root .. " " .. s.mask == rest, "scale " .. text .. " gives " .. (s and H.scale_name(s) .. " " .. s.mask or "nothing"))
    else check(c and H.chord_name(c) == name and c.root .. " " .. c.mask .. " " .. (c.bass or -1) == rest, "chord " .. text .. " gives " .. (c and H.chord_name(c) .. " " .. c.mask or "nothing")) end
  end
end
check(names > 50, "the list of names was found")
check(families == #H.FAMILIES, "every row") for _, t in ipairs(H.TYPES) do check(seen[t[1]], "can be chosen: " .. t[1]) end
for root = 0, 11 do
  for _, t in ipairs(H.TYPES) do for bass = -1, 11 do if bass ~= root then
    local c = H.chord(root, t[1], bass >= 0 and bass or nil)
    local back = H.read_chord(H.chord_name(c, { root = 5, mask = 0x5ad }))
    check(back and back.root == root and back.name == t[1] and (back.bass or -1) == bass, "comes back: " .. H.chord_name(c))
  end end end
  for _, s in ipairs(H.SCALES) do local k = H.read_scale(H.scale_name({ root = root, mask = s[2] })) check(k and k.root == root and k.mask == s[2], "scale comes back: " .. root .. " " .. s[1]) end
end

local function song(text, beats) -- "Am F C G", each as long
  local list, at = {}, 0
  for w in text:gmatch("%S+") do local c = assert(H.read_chord(w), w) c.from, c.to = at, at + (beats or 4) at = c.to list[#list + 1] = c end
  return list
end
local function best(text, home) local l = H.suggest_scales(song(text), home) return l[1] and H.scale_name(l[1].key) or "none" end
local function is(got, want, what) check(got == want, ("%s: %s, not %s"):format(what, got, want)) end
is(best("C G Am F"), "C major", "pop") is(best("Am F C G"), "A minor", "the same chords from A") is(best("Dm7 G7 Cmaj7"), "C major", "jazz") is(best("Am Dm E7 Am"), "A harmonic minor", "a real fifth")
is(best("Dm7 G7"), "D dorian", "so what") is(best("G F C G"), "G mixolydian", "rock") is(best("Em D C D"), "E minor", "minor") is(best("E F E F"), "E phrygian dominant", "Spanish") is(best("Bb Eb F Bb"), "Bb major", "flats") is(best("F G Em Am"), "A minor", "royal road")
is(best("Cm Fm G7 Cm"), "C harmonic minor", "C minor") is(best("F#m D A E"), "F# minor", "sharps") is(best("C5 G5 C5"), "C major", "fifths alone") is(best("Bdim"), "C major", "the seventh of C, alone")
is(best("C F", { root = 5, mask = 0xab5 }), "F major", "the project's key counts") is(#H.suggest_scales({}), 0, "nothing for no chords")
for _, s in ipairs(H.suggest_scales(song("C G Am E7"))) do for n = 0, 11 do local outside = s.outside >> n & 1 == 1 local need = false for _, c in ipairs(song("C G Am E7")) do need = need or H.chord_notes(c) >> n & 1 == 1 end check(outside == (need and not H.has(s.key, n)), "what doesn't fit " .. H.scale_name(s.key)) end end

local function parts(text, home, beats) local out = {} for _, p in ipairs(H.divide(song(text, beats), home)) do out[#out + 1] = p.from // (beats or 4) + 1 .. ":" .. H.scale_name(p.key) end return table.concat(out, ", ") end
is(parts("C G Am F C G Am F"), "1:C major", "one key all through") is(parts("C G Am F D A Bm G"), "1:C major, 5:D major", "up a tone") is(parts("Am F C G Am F C E7 Am"), "1:A minor", "one borrowed chord isn't a change")
is(parts("C Am F G Eb Cm Ab Bb C Am F G"), "1:C major, 5:Eb major, 9:C major", "there and back") is(parts("Em C G D Em C G D F#m D A E F#m D A E"), "1:E minor, 9:F# minor", "minor up a tone") is(parts("C"), "1:C major", "one chord") is(parts(""), "", "none")
for _, beats in ipairs { 2, 3, 8 } do is(parts("Am F C G D Bm G A", nil, beats):gsub("%.0", ""), "1:A minor, 5:D major", "chords of " .. beats .. " beats") end
do local d = H.divide(song("C G Am F D A Bm G")) check(d[1].to == d[2].from and d[2].to == 32 and d[1].from == 0, "without gaps") end
do local t = os.clock() local long = {} for i = 1, 400 do long[i] = ({ "C", "G", "Am", "F", "D", "A" })[(i // 40 + i % 4) % 6 + 1] end H.divide(song(table.concat(long, " "))) check(os.clock() - t < .3, "quick enough for a long song") end

for _, t in ipairs { { "C7#9", 3, "#9" }, { "Cm7", 3, "b3" }, { "Cm7b5", 6, "b5" }, { "C7#11", 6, "#11" }, { "C7sus4", 5, "4" }, { "Cm7", 5, "11" }, { "Cdim7", 9, "bb7" }, { "C6", 9, "6" }, { "C13", 9, "13" }, { "Caug", 8, "#5" }, { "C7b13", 8, "b13" }, { "F7", 3, "b7" } } do is(H.step(H.read_chord(t[1]), t[2]), t[3], "a step of " .. t[1]) end
is(H.spell_in(H.read_chord("A7alt"), 10, { root = 2, mask = 0xab5 }), "Bb", "A7alt has a Bb") is(H.spell_in(H.read_chord("E7"), 8, { root = 0, mask = 0xab5 }), "G#", "E7 has a G#") is(H.spell_in(H.read_chord("Fm"), 8, { root = 0, mask = 0xab5 }), "Ab", "and Fm an Ab")
for _, c in ipairs(dofile(here .. "Scripts/Grayman/MIDI_lib.lua").CHORDS and { "", "m", "7", "maj7", "m7", "sus4", "sus2", "dim", "aug", "m7b5", "dim7", "add9", "madd9", "9", "maj9", "m9", "6", "m6", "7sus4", "9sus4", "m11", "13", "6/9", "maj7#11", "7b9", "7#9", "7#5", "7b5", "mMaj7", "5" }) do check(H.read_chord("C" .. c), "a chord found in MIDI has a name here: " .. c) end
is(H.chord_name(H.on_step({ root = 0, mask = 0xab5 }, 1, true)), "Dm7", "second of C") is(H.chord_name(H.on_step({ root = 9, mask = 0x9ad }, 4, false)), "E", "fifth of A harmonic minor") check(H.on_step({ root = 0, mask = 0x295 }, 0) == nil, "no chords on five notes")
local after = H.suggest_chords(H.read_chord("G7"), { root = 0, mask = 0xab5 }) check(after[1].chord.root == 0, "G7 goes to C") check(#after == 8, "eight ideas") check(H.suggest_chords(nil, { root = 9, mask = 0x5ad })[1].chord.root == 9, "a song starts at home") check(#H.suggest_chords(nil, { root = 0, mask = 0xfff }) > 3, "any scale gets some")
local function first(after, root, mask, n) local out = {} for i, s in ipairs(H.suggest_chords(H.read_chord(after), { root = root, mask = mask }, n)) do out[i] = H.chord_name(s.chord) end return table.concat(out, " ") end
is(first("Dm9", 0, 0xab5, 1), "G13", "a ninth is answered in kind") is(first("G13", 0, 0xab5, 1), "Cmaj9", "and comes home with one") is(first("Bm7b5", 9, 0x5ad, 1), "E7", "a seventh with a seventh") is(first("Bm9b5", 9, 0x5ad, 1), "E7b9", "the key decides the ninth") is(first("G7", 0, 0xab5, 1), "Cmaj7", "G7 comes home to a seventh") check(first("Dm9", 0, 0xab5, 8):find("G7alt"), "an altered one") check(not first("Dm7", 0, 0xab5, 20):find("alt"), "only among rich chords")
local result = ("%d checks passed, %d failed"):format(passed, failed)
if RESULT then local f = io.open(RESULT, "w") f:write(result, "\nDONE\n") f:close() elseif reaper then reaper.ShowConsoleMsg(result .. "\n") else print(result) os.exit(failed == 0 and 0 or 1) end
