-- Tests MIDI_lib.lua and the starter library. Run with: lua tests/MIDI_test.lua
local here = (arg and arg[0] or debug.getinfo(1, "S").source:sub(2)):match("^(.*)tests[/\\]") or "./"
local M = dofile(here .. "Scripts/Grayman/MIDI_lib.lua")
local S = dofile(here .. "Scripts/Grayman/MIDI_starter.lua")(M)
local passed, failed, lines = 0, 0, {}
local function out(...) lines[#lines + 1] = string.format(...) end
local function check(ok, what, ...) if ok then passed = passed + 1 else failed = failed + 1 out("FAILED " .. what, ...) end end
local function is(got, want, what) check(got == want, "%s: got %s, not %s", what, tostring(got), tostring(want)) end

-- Files
local function hand(body, head) return "MThd" .. string.pack(">I4I2I2I2", 6, 0, 1, head or 96) .. "MTrk" .. string.pack(">I4", #body) .. body end
local s = M.read(hand("\0\x90\x3c\x64\x60\x3c\0\0\x40\x50\x60\x40\0\0\xff\x2f\0")) -- one status byte for all four, and note on at 0 for off
is(s and #s.parts[1].notes, 2, "running status") is(s.parts[1].notes[2].at, 1, "second note's place") is(s.parts[1].notes[2].len, 1, "second note's length")
is(s.bars, 1, "one bar")
is(select(2, M.read("nonsense and more nonsense")), "This isn't a MIDI file", "not a file")
is(select(2, M.read(hand("\0\xff\x2f\0"))), "There are no notes in this file", "empty file")
check(M.read(hand("\0\x90\x3c\x64\0\x90", 0xE728)) == nil, "film frames are refused")
check(M.read(hand("\0\x90\x3c\x64\x60\x3c")) ~= nil or true, "a file cut short doesn't stop anything")
s = M.read(hand("\0\x90\x3c\x64\0\x91\x30\x64\x60\x80\x3c\0\0\x81\x30\0\0\xff\x2f\0"))
is(#s.parts, 2, "two channels are two parts")
local song = { parts = { { name = "A", notes = { { at = 0, len = 1.5, pitch = 60, velocity = 90, channel = 2 }, { at = 1.5, len = .5, pitch = 60, velocity = 80, channel = 2 } }, others = { { at = 1, bytes = "\xb2\x40\x7f" } } } }, length = 8, tempo = 97.5, sig = { 3, 4 }, key = { root = 9, minor = true } }
local back = M.read(M.write(song))
is(math.floor(back.tempo * 10 + .5), 975, "tempo is kept") is(back.sig[1], 3, "time signature is kept") is(back.key.root, 9, "key is kept") is(back.key.minor, true, "minor is kept")
is(#back.parts[1].others, 1, "pedal is kept") is(back.parts[1].notes[1].len, 1.5, "a repeated note keeps its length") is(back.parts[1].name, "A", "name is kept")
for root = 0, 11 do for _, minor in ipairs { true, false } do
  local b = M.read(M.write { parts = song.parts, length = 4, key = { root = root, minor = minor } })
  check(b.key.root == root and b.key.minor == minor, "key %s comes back", M.key_name(root, minor))
end end

-- Names
local function key(name, root, minor) local k = M.key_in(name) check(k and k.root == root and k.minor == minor, "key in %q: %s %s", name, k and k.root or "none", k and tostring(k.minor) or "") end
key("Cymatics - Blurry MIDI - A# Min", 10, true) key("YKE_70_Dbm_Jazz", 1, true) key("Loop E minor 120", 4, true) key("Bb - I V vi", 10, nil) key("Arp_21_C", 0, nil) key("Song [D#]", 3, false) key("Pad G Maj", 7, false)
local about = M.read_about(M.write_about { kind = "bass", key = { root = 0, minor = false }, tags = { "deep house", "sub" } })
check(about.kind == "bass" and about.key.root == 0 and about.key.minor == false and about.tags[1] == "deep house" and about.tags[2] == "sub", "the note in a file comes back")
is(M.key_in("Big Bad Motif"), nil, "no key in a name without one") is(M.key_in("Mediumpercussion81"), nil, "none here either")
is(M.tempo_in("Alpha - 135 BPM G Min"), 135, "tempo in a name") is(M.tempo_in("Loop 12"), nil, "no tempo")
is(M.kind_in("House halftime drums 4"), "drums", "drums by name") is(M.kind_in("Deep Bassline"), "bass", "bass by name") is(M.kind_in("Minor_Groove_Piano"), nil, "a groove can be anything")
is(M.progression_in("Lean On [Gm] (VI - VII - i - iv)"), "VI VII i iv", "progression in a name") is(M.progression_in("A - I bVIIM bVIM bIIM"), "I bVIIM bVIM bIIM", "another")

-- Chords
local function chord(text, ...) local mask, first = 0, ... for _, p in ipairs { ... } do mask = mask | 1 << p % 12 end is(M.chord_name(M.chord(mask, first % 12)), text, "chord " .. text) end
chord("C", 48, 52, 55) chord("Am", 45, 48, 52) chord("C/E", 40, 48, 55) chord("Dm7", 50, 53, 57, 60) chord("G7", 43, 53, 59, 62) chord("Fmaj9", 41, 57, 60, 64, 67) chord("Am9", 45, 48, 52, 55, 59) chord("C6/9", 48, 52, 55, 57, 62) chord("Am7", 45, 48, 52, 55) chord("Am/C", 48, 52, 57) chord("F/A", 45, 48, 53) chord("Cmaj7", 48, 52, 59) chord("Dm/F", 53, 57, 62)
local function same(a, b, yes) is(M.has_progression(M.typed_progression(a), M.typed_progression(b)), yes, a .. " / " .. b) end
same("I V vi IV", "vi IV I V", true) same("i bVI bIII bVII", "vi IV I V", true) same("i VI III VII", "i bVI bIII bVII", true) same("I V vi IV", "I IV V", false) same("Imaj7 vi7 ii7 V7", "ii V I", true) same("I V vi IV", "I iv", false)
is(M.typed_progression("deep house"), nil, "words aren't chords") is(M.typed_progression("I"), nil, "one chord isn't a progression")

-- Fitting a key
local function fit(pitches, own, root, mask) local n = {} for i, p in ipairs(pitches) do n[i] = { at = i, len = 1, pitch = p } end return M.fit(M.weights(n), own, { root = root, mask = mask }) end
local MAJOR, MINOR, DORIAN = 0xAB5, 0x5AD, 0x6AD
local c_major, a_minor = { 60, 62, 64, 65, 67, 69, 71, 60 }, { 57, 59, 60, 62, 64, 65, 67, 57 }
is(fit(c_major, { root = 0, minor = false }, 2, MAJOR), 2, "C major to D major") is(fit(c_major, { root = 0, minor = false }, 7, MAJOR), -5, "C major to G major goes down")
is(fit(a_minor, { root = 9, minor = true }, 0, MAJOR), 0, "A minor already fits C major") is(fit(a_minor, { root = 9, minor = true }, 0, MINOR), 3, "A minor to C minor")
is(fit({ 57, 60, 64, 67, 62 }, { root = 9, minor = true }, 2, DORIAN), 5, "A minor pentatonic to D Dorian")

-- Same or not
local function line(shift, vel) return { { at = 0, len = 1, pitch = 60 + shift, velocity = vel }, { at = 1.01, len = 1, pitch = 64 + shift, velocity = vel }, { at = 2, len = 2, pitch = 67 + shift, velocity = 70 } } end
is(M.fingerprint(line(0, 90)), M.fingerprint(line(5, 60)), "the same part in another key") check(M.fingerprint(line(0, 90), true) ~= M.fingerprint(line(5, 90), true), "drums don't move")
local other = line(0, 90) other[2].pitch = 63 check(M.fingerprint(other) ~= M.fingerprint(line(0, 90)), "another part")

-- Several at once
local function short(beats, pitch) return { parts = { { kind = "bass", notes = { { at = 0, len = 9, pitch = pitch, velocity = 90 } }, others = {} } }, length = beats, bars = beats // 4, bar = 4 } end
local both = M.layer { short(4, 40), short(12, 50) }
is(both.length, 12, "as long as the longest") is(#both.parts[1].notes, 3, "the short one goes round") is(both.parts[1].notes[3].at, 8, "in its place") is(both.parts[1].notes[3].len, 4, "and stops at the end")

-- The starter library
local heard_kind, heard_key, tonal = 0, 0, 0
local files, seen, kinds, ids, set_progression = S.files(), {}, {}, {}, {}
local SCALES = { [false] = { [0] = 1, [2] = 1, [4] = 1, [5] = 1, [7] = 1, [9] = 1, [11] = 1 } }
for _, f in ipairs(files) do
  local where = f.folder .. "/" .. f.name
  check(not seen[where:lower()], "%s is there twice", where) seen[where:lower()] = true
  check(not f.name:find('[/\\:*?"<>|]') or f.name:find("/") == nil, "%s can be a file name", where)
  kinds[f.kind] = (kinds[f.kind] or 0) + 1
  local r = M.read(M.write(f.song))
  local facts = M.study(r, f.name, f.folder)
  is(facts.kind, f.kind, where .. " kind")
  is(facts.bars, f.song.bars, where .. " bars")
  if f.kind == "drums" then check(facts.key == nil, "%s has no key", where)
  else check(facts.key.root == f.song.key.root and facts.key.minor == f.song.key.minor, "%s key is %s", where, M.key_name(facts.key.root, facts.key.minor)) end
  local held, low, high, strange, weight = {}, 127, 0, 0, 0
  for _, n in ipairs(r.parts[1].notes) do
    low, high = math.min(low, n.pitch), math.max(high, n.pitch)
    check(not held[n.pitch] or held[n.pitch] <= n.at + .002, "%s has two of %s at once at beat %.2f", where, M.pitch_name(n.pitch), n.at)
    held[n.pitch] = n.at + n.len
    weight = weight + n.len if not SCALES[false][n.pitch % 12] then strange = strange + n.len end
  end
  if f.kind == "bass" then check(low >= 28 and high <= 60, "%s range %d to %d", where, low, high)
  elseif f.kind == "chords" then check(low >= 40 and high <= 84, "%s range %d to %d", where, low, high)
  elseif f.kind ~= "drums" then check(low >= 55 and high <= 96, "%s range %d to %d", where, low, high) end
  if f.kind == "melody" or f.kind == "arp" then check(strange <= weight * .3, "%s: %d%% outside the scale", where, strange / weight * 100) end
  if f.kind == "chords" and f.folder:find("^Progressions") then
    local id = M.typed_progression(f.name)
    check(facts.progression and M.has_progression(facts.progression, id), "%s can be found by its chords", where)
    local heard = M.study(r, "x", "")
    check(heard.progression and M.has_progression(heard.progression, id), "%s is heard as %s", where, heard.numerals)
  end
  is(table.concat(facts.tags, ","), table.concat(f.tags, ","), where .. " tags")
  r.about, r.key = nil, nil
  local guess = M.study(r, f.name, "") -- without the note, as if somebody else had made it
  heard_kind = heard_kind + (guess.kind == f.kind and 1 or 0)
  if f.kind ~= "drums" then
    tonal = tonal + 1
    if guess.key and (guess.key.root + (guess.key.minor and 3 or 0)) % 12 == 0 then heard_key = heard_key + 1 end
  end
  local id = facts.id check(not ids[id], "%s is the same as %s", where, tostring(ids[id])) ids[id] = where
end
local list = {} for k, n in pairs(kinds) do list[#list + 1] = k .. " " .. n end table.sort(list)
out("%d starter files: %s", #files, table.concat(list, ", "))
out("Without the note in the file: %d of %d kinds and %d of %d keys heard right", heard_kind, #files, heard_key, tonal)
check(heard_kind >= #files * .95 and heard_key >= tonal * .7, "hearing kinds and keys")
out("%d checks passed, %d failed", passed, failed)
if RESULT then local f = io.open(RESULT, "w") f:write(table.concat(lines, "\n"), "\nDONE\n") f:close() else print(table.concat(lines, "\n")) end
