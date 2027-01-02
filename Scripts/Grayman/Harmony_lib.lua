-- @noindex
-- The names of chords and scales, which scales suit some chords, and what could come after a chord. Plain Lua.
-- compiled/Shared/Song.h reads the same names. tests/song_names.txt checks both.
-- A scale is { root = 0..11, mask = bit n set when the note n semitones above the root belongs to it }. A chord is { root, name = "m7", mask, bass = 0..11 or nil }.
local H = {}
local max, min, abs = math.max, math.min, math.abs

H.SCALES = {
  { "major", 0xab5 }, { "minor", 0x5ad }, { "harmonic minor", 0x9ad }, { "melodic minor", 0xaad },
  { "dorian", 0x6ad }, { "phrygian", 0x5ab }, { "lydian", 0xad5 }, { "mixolydian", 0x6b5 }, { "locrian", 0x56b },
  { "major pentatonic", 0x295 }, { "minor pentatonic", 0x4a9 }, { "blues", 0x4e9 },
  { "whole tone", 0x555 }, { "diminished", 0xb6d }, { "phrygian dominant", 0x5b3 }, { "chromatic", 0xfff },
}
H.TYPES = {
  { "", 0, 4, 7 }, { "m", 0, 3, 7 }, { "5", 0, 7 }, { "sus2", 0, 2, 7 }, { "sus4", 0, 5, 7 }, { "dim", 0, 3, 6 }, { "aug", 0, 4, 8 }, { "6", 0, 4, 7, 9 },
  { "m6", 0, 3, 7, 9 }, { "7", 0, 4, 7, 10 }, { "maj7", 0, 4, 7, 11 }, { "m7", 0, 3, 7, 10 }, { "mMaj7", 0, 3, 7, 11 }, { "m7b5", 0, 3, 6, 10 }, { "dim7", 0, 3, 6, 9 }, { "7sus4", 0, 5, 7, 10 },
  { "add9", 0, 4, 7, 14 }, { "madd9", 0, 3, 7, 14 }, { "9", 0, 4, 7, 10, 14 }, { "maj9", 0, 4, 7, 11, 14 }, { "m9", 0, 3, 7, 10, 14 }, { "6/9", 0, 4, 7, 9, 14 }, { "9sus4", 0, 5, 7, 10, 14 }, { "11", 0, 7, 10, 14, 17 },
  { "m11", 0, 3, 7, 10, 14, 17 }, { "13", 0, 4, 10, 14, 21 }, { "maj13", 0, 4, 11, 14, 21 }, { "7b9", 0, 4, 7, 10, 13 }, { "7#9", 0, 4, 7, 10, 15 }, { "7b5", 0, 4, 6, 10 }, { "7#5", 0, 4, 8, 10 }, { "maj7#11", 0, 4, 7, 11, 18 },
  { "7#11", 0, 4, 7, 10, 18 }, { "9#11", 0, 4, 7, 10, 14, 18 }, { "13#11", 0, 4, 10, 14, 18, 21 }, { "7b13", 0, 4, 7, 10, 20 }, { "9#5", 0, 4, 8, 10, 14 }, { "13b9", 0, 4, 10, 13, 21 }, { "7b5b9", 0, 4, 6, 10, 13 },
  { "7#5b9", 0, 4, 8, 10, 13 }, { "7#5#9", 0, 4, 8, 10, 15 }, { "7alt", 0, 4, 8, 10, 13, 15 }, { "maj7#5", 0, 4, 8, 11 }, { "maj9#11", 0, 4, 7, 11, 14, 18 }, { "m13", 0, 3, 10, 14, 21 }, { "m6/9", 0, 3, 7, 9, 14 },
  { "mMaj9", 0, 3, 7, 11, 14 }, { "13sus4", 0, 5, 10, 14, 21 }, { "7b9sus4", 0, 5, 7, 10, 13 }, { "m9b5", 0, 3, 6, 10, 14 },
}
H.FAMILIES = { -- as they are laid out to choose from
  { "Simple", "", "m", "5", "sus2", "sus4", "dim", "aug", "add9", "madd9" },
  { "Major", "6", "6/9", "maj7", "maj9", "maj13", "maj7#11", "maj9#11", "maj7#5" },
  { "Minor", "m6", "m6/9", "m7", "m9", "m11", "m13", "mMaj7", "mMaj9" },
  { "Dominant", "7", "9", "11", "13", "7#11", "9#11", "13#11", "7b5", "7#5" },
  { "Altered", "7b9", "7#9", "7b13", "9#5", "13b9", "7b5b9", "7#5b9", "7#5#9", "7alt" },
  { "Sus, dim", "7sus4", "9sus4", "13sus4", "7b9sus4", "m7b5", "m9b5", "dim7" },
}
local NAMED, TYPED = {}, {}
for _, s in ipairs(H.SCALES) do NAMED[s[1]:gsub(" ", "")] = s[2] end
for _, t in ipairs(H.TYPES) do
  local mask = 0
  for i = 2, #t do mask = mask | 1 << t[i] % 12 end
  t.mask = mask
  TYPED[t[1]:lower()] = t
end

local LETTER = { C = 0, D = 2, E = 4, F = 5, G = 7, A = 9, B = 11 }
local function take_note(s) -- the note at the front, and the rest
  local letter, sign = s:match("^([A-G])([#b]?)")
  if not letter then return nil, s end
  return (LETTER[letter] + (sign == "#" and 1 or sign == "b" and 11 or 0)) % 12, s:sub(1 + #letter + #sign)
end
local function plain(text)
  local s = (text or ""):match("^%s*([^\r\n]*)"):gsub("%s+$", ""):gsub("♯", "#"):gsub("♭", "b")
  return (s:gsub("^[a-g]", string.upper))
end

function H.has(key, pitch) return key.mask >> (pitch - key.root) % 12 & 1 == 1 end
function H.notes(key) return ((key.mask << key.root) | (key.mask >> (12 - key.root))) & 0xfff end -- so that D dorian and C major count as the same
local function bits(v) local n = 0 while v > 0 do n, v = n + (v & 1), v >> 1 end return n end
H.bits = bits

local SHARPS = { [0] = "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local FLATS = { [0] = "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" }
local COMMON = { [0] = "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }
local SHARP_KEYS = { [7] = true, [2] = true, [9] = true, [4] = true, [11] = true, [6] = true }
-- C# or Db: what the key uses, or the commoner one. key.flats = true asks for flats, where a key can have either.
function H.spell(note, key)
  note = note % 12
  if key and key.flats then return FLATS[note] end
  if not key or key.mask == 0xfff then return COMMON[note] end
  local r = key.root
  local function has(n) return H.has(key, r + n) end
  local parent = (r + (has(4) and (has(10) and 5 or 0) or has(1) and 8 or has(9) and has(10) and 10 or 3)) % 12 -- the major key with the same notes, more or less
  if parent == 0 then return COMMON[note] end
  return (SHARP_KEYS[parent] and SHARPS or FLATS)[note]
end

-- ------------------------------------------------------------------- names ---

local SCALE_ALSO = { [""] = "major", maj = "major", ionian = "major", m = "minor", min = "minor", aeolian = "minor", naturalminor = "minor", pentatonic = "majorpentatonic", majpentatonic = "majorpentatonic",
  mpentatonic = "minorpentatonic", minpentatonic = "minorpentatonic", wholetones = "wholetone", dim = "diminished" }
-- "D Dorian", "F# minor", "Bb", "Am", or a note and twelve digits for a scale without a name. nil if it isn't one.
function H.read_scale(text)
  local root, s = take_note(plain(text))
  if not root then return nil end
  s = s:gsub("[ _%-]", "")
  if s == "M" then s = "major" end
  s = s:lower()
  if #s == 12 and s:find("^1[01]+$") then
    local mask = 0
    for i = 1, 12 do if s:sub(i, i) == "1" then mask = mask | 1 << (i - 1) end end
    return { root = root, mask = mask }
  end
  local mask = NAMED[SCALE_ALSO[s] or s]
  return mask and { root = root, mask = mask }
end
function H.scale_word(mask) for _, s in ipairs(H.SCALES) do if s[2] == mask then return s[1] end end end
function H.scale_name(key)
  local word = H.scale_word(key.mask)
  if not word then word = "" for i = 0, 11 do word = word .. (key.mask >> i & 1) end end
  return H.spell(key.root, key) .. " " .. word
end

local MAJOR, MINOR = { "Major", "major", "Maj", "MAJ", "maj", "MA", "Ma", "M" }, { "Minor", "minor", "Min", "min", "mi", "-", "m" }
local CHORD_ALSO = { maj = "", maj6 = "6", majadd9 = "add9", dom7 = "7", ["+"] = "aug", ["+7"] = "7#5", ["7+"] = "7#5", aug7 = "7#5", o = "dim", o7 = "dim7", sus = "sus4", ["7sus"] = "7sus4", ["9sus"] = "9sus4",
  ["69"] = "6/9", ["6add9"] = "6/9", add2 = "add9", madd2 = "madd9", ["m7-5"] = "m7b5", ["7-9"] = "7b9", ["7+9"] = "7#9", ["maj7+11"] = "maj7#11", mmaj = "mmaj7", maj11 = "maj9",
  ["sus9"] = "9sus4", ["sus13"] = "13sus4", ["13sus"] = "13sus4", ["7b9sus"] = "7b9sus4", ["7susb9"] = "7b9sus4", ["7sus4b9"] = "7b9sus4", ["susb9"] = "7b9sus4", ["alt"] = "7alt", ["7altered"] = "7alt", ["7+11"] = "7#11", ["9+11"] = "9#11", ["13+11"] = "13#11", ["maj9+11"] = "maj9#11", ["7-13"] = "7b13", ["13-9"] = "13b9", ["7-5"] = "7b5", ["7+5"] = "7#5", ["9+5"] = "9#5", ["aug9"] = "9#5", ["+9"] = "9#5", ["9+"] = "9#5", ["7b9b5"] = "7b5b9", ["7b9#5"] = "7#5b9", ["7+b9"] = "7#5b9", ["7b9b13"] = "7#5b9", ["7b13b9"] = "7#5b9", ["7#9#5"] = "7#5#9", ["7+#9"] = "7#5#9", ["7#9b13"] = "7#5#9", ["maj7+5"] = "maj7#5", ["+maj7"] = "maj7#5", ["+m7"] = "maj7#5", ["augmaj7"] = "maj7#5", ["maj7+"] = "maj7#5", ["m69"] = "m6/9", ["m6add9"] = "m6/9", ["maj69"] = "6/9", ["m9-5"] = "m9b5", ["m7b5add9"] = "m9b5" }
local function front(s, list, with) for _, w in ipairs(list) do if s:sub(1, #w) == w then return with .. s:sub(#w + 1), true end end return s, false end
-- "Am7", "Ebmaj7", "C/G", "F#m7b5", and the other ways people write them. nil if it isn't one.
function H.read_chord(text)
  local root, s = take_note(plain(text))
  if not root then return nil end
  s = s:gsub("[ (),]", "")
  local bass
  local before, low = s:match("^(.*)/([^/]*)$")
  if low then
    local n, rest = take_note((low:gsub("^[a-g]", string.upper)))
    if n and rest == "" then bass, s = n ~= root and n or nil, before end
  end
  s = s:gsub("Δ", "maj7"):gsub("maj77", "maj7"):gsub("°", "dim"):gsub("ø", "m7b5"):gsub("m7b57", "m7b5")
  local major, minor
  s, major = front(s, MAJOR, "maj")
  if not major then
    s, minor = front(s, MINOR, "")
    if minor then s = "m" .. front(s, MAJOR, "maj") end
  end
  s = s:lower()
  local t = TYPED[CHORD_ALSO[s] or s]
  return t and { root = root, name = t[1], mask = t.mask, bass = bass }
end
H.type = function(name) return TYPED[name:lower()] end
function H.chord(root, name, bass) return { root = root % 12, name = name, mask = TYPED[name:lower()].mask, bass = bass ~= root and bass or nil } end
function H.chord_name(c, key) return H.spell(c.root, key) .. c.name .. (c.bass and "/" .. H.spell(c.bass, key) or "") end
function H.chord_notes(c) return H.notes(c) | (c.bass and 1 << c.bass or 0) end -- as they are, from C
-- A note of a chord. One from outside the key is written as the chord has it, so that E7 has a G# in C major too.
function H.spell_in(chord, note, key)
  if key and H.has(key, note) then return H.spell(note, key) end
  if (note - chord.root) % 12 == 1 then return FLATS[note % 12] end -- a flat ninth
  return H.spell(note, { root = chord.root, mask = chord.mask & 0x18 == 0x08 and 0x5ad or 0xab5 })
end

-- What a note is to a chord: "1", "b3", "5", "b7", "9", "#11"
function H.step(chord, note)
  local n, mask = (note - chord.root) % 12, chord.mask
  local function has(k) return mask >> k & 1 == 1 end
  if n == 3 then return has(4) and "#9" or "b3" elseif n == 5 then return (has(3) or has(4)) and "11" or "4"
  elseif n == 6 then return has(6) and not has(7) and "b5" or "#11" elseif n == 8 then return has(8) and not has(7) and "#5" or "b13"
  elseif n == 9 then return chord.name == "dim7" and "bb7" or not (has(10) or has(11)) and "6" or "13" end
  return ({ [0] = "1", "b9", "9", [4] = "3", [7] = "5", [10] = "b7", [11] = "7" })[n]
end

-- ------------------------------------------------------------- suggestions ---

local LIKELY = { [0xab5] = 0, [0x5ad] = 0, [0x6ad] = -.55, [0x6b5] = -.55, [0x9ad] = -.5, [0xad5] = -.8, [0x5ab] = -.9, [0xaad] = -1, [0x5b3] = -1.1, [0x56b] = -2, [0x295] = -1.2, [0x4a9] = -1.2, [0x4e9] = -2.2 }
-- How much each chord counts: 1 for one as long as the song's chords usually are (a bar of 3/4, half a bar), less for a passing one.
local function weights(list)
  local long = {}
  for i, c in ipairs(list) do long[i] = c.to and c.to - c.from or 4 end
  local sorted = table.move(long, 1, #long, 1, {})
  table.sort(sorted)
  local usual = math.max(2, min(4, sorted[(#sorted + 1) // 2]))
  for i, l in ipairs(long) do long[i] = min(usual, l) / usual end
  return long
end
-- The scales that suit some chords, best first: { { key, outside = notes the scale doesn't have, score, why } }. home: the project's key, if there is one.
function H.suggest_scales(list, home, count)
  local all = {}
  if #list == 0 then return all end
  local total, lasts = 0, weights(list)
  for _, l in ipairs(lasts) do total = total + l end
  local first, last = list[1], list[#list]
  local function fits_as_home(c, key) return c.root == key.root and (H.has(key, c.root + 4) and c.mask & 0x10 ~= 0 or not H.has(key, c.root + 4) and c.mask & 0x08 ~= 0 or c.mask & 0x18 == 0) end
  for root = 0, 11 do
    for order, s in ipairs(H.SCALES) do
      local likely = LIKELY[s[2]]
      if likely then
        local key = { root = root, mask = s[2] }
        local own, out, wrong, tonic = H.notes(key), 0, 0, 0
        for n, c in ipairs(list) do
          local missing = H.chord_notes(c) & ~own
          wrong, out = wrong + bits(missing) * lasts[n], out | missing
          if fits_as_home(c, key) then tonic = tonic + lasts[n] end
        end
        local score = likely - wrong / total * 5 - bits(out) * .5 + tonic / total * .8 + (fits_as_home(first, key) and .7 or 0) + (fits_as_home(last, key) and .25 or 0)
        for i = 2, #list do if list[i - 1].root == (root + 7) % 12 and list[i - 1].mask & 0x10 ~= 0 and fits_as_home(list[i], key) then score = score + .5 break end end -- a fifth that comes home
        if home and home.root == root and home.mask == key.mask then score = score + .4 end
        all[#all + 1] = { key = key, outside = out, score = score - order * 1e-4, tonic = tonic > 0 }
      end
    end
  end
  table.sort(all, function(a, b) if a.score ~= b.score then return a.score > b.score end return a.key.root * 4096 + a.key.mask < b.key.root * 4096 + b.key.mask end)
  local kept = {}
  for _, s in ipairs(all) do
    if #kept >= (count or 6) then break end
    if s.tonic or #kept == 0 then -- a scale whose home chord never comes is only noise in a short list
      local names = {}
      for n = 0, 11 do
        if s.outside >> n & 1 == 1 then for _, c in ipairs(list) do if H.chord_notes(c) >> n & 1 == 1 then names[#names + 1] = H.spell_in(c, n, s.key) break end end end
      end
      s.why = #names == 0 and "Every note fits" or "All but " .. table.concat(names, #names == 2 and " and " or ", ")
      kept[#kept + 1] = s
    end
  end
  return kept
end

-- Divides a song into stretches with one scale each: { { from, to, key } }. chords: { { from, to, root, mask, bass } } in order.
function H.divide(chords, home)
  if #chords == 0 then return {} end
  local keys = {}
  for root = 0, 11 do keys[#keys + 1] = { root = root, mask = 0xab5 } keys[#keys + 1] = { root = root, mask = 0x9ad } end -- a minor key has the notes of its major one, but for the harmonic step
  local CHANGE = 1.8 -- how many notes for how many bars may be wrong before it counts as another key
  local cost, came, lasts = {}, {}, weights(chords)
  for i, c in ipairs(chords) do
    local least, from = math.huge, 1
    if i > 1 then for k = 1, #keys do if cost[k] < least then least, from = cost[k], k end end end
    local now = {}
    came[i] = {}
    for k, key in ipairs(keys) do
      local stay = i > 1 and cost[k] or 0
      local step = i > 1 and least + CHANGE <= stay + 1e-9 -- as late as it can be, so a chord that suits both stays with the key it follows
      came[i][k] = step and from or k
      now[k] = (step and least + CHANGE or stay) + bits(H.chord_notes(c) & ~H.notes(key)) * lasts[i] + (key.mask == 0x9ad and .06 or 0)
    end
    cost = now
  end
  local k, least = 1, math.huge
  for i = 1, #keys do if cost[i] < least then k, least = i, cost[i] end end
  local which = {}
  for i = #chords, 1, -1 do which[i] = k k = came[i][k] end
  local out, at = {}, 1
  while at <= #chords do
    local stop = at
    while stop < #chords and which[stop + 1] == which[at] do stop = stop + 1 end
    local part = { table.unpack(chords, at, stop) }
    local key = H.suggest_scales(part, home, 1)[1].key
    local last = out[#out]
    if last and H.notes(last.key) == H.notes(key) then last.to = chords[stop].to else
      if last then last.to = chords[at].from end
      out[#out + 1] = { from = chords[at].from, to = chords[stop].to, key = key }
    end
    at = stop + 1
  end
  return out
end

-- A scale for one chord, as a jazz player would choose it: the key's own notes if the chord is made of them, or else what goes with that kind of chord.
-- An altered chord gets the melodic minor a semitone above it, which has the same notes as its altered scale.
local GOES = { -- semitones up, scale
  ["7#11"] = { 7, "melodic minor" }, ["9#11"] = { 7, "melodic minor" }, ["13#11"] = { 7, "melodic minor" }, ["7alt"] = { 1, "melodic minor" }, ["7#5#9"] = { 1, "melodic minor" }, ["7b5b9"] = { 1, "melodic minor" },
  ["7b9"] = { 0, "phrygian dominant" }, ["7b13"] = { 0, "phrygian dominant" }, ["7#5b9"] = { 0, "phrygian dominant" }, ["13b9"] = { 1, "diminished" }, ["7#9"] = { 1, "diminished" }, ["7b5"] = { 0, "whole tone" }, ["7#5"] = { 0, "whole tone" }, ["9#5"] = { 0, "whole tone" }, aug = { 0, "whole tone" },
  ["m7b5"] = { 0, "locrian" }, ["m9b5"] = { 3, "melodic minor" }, dim = { 0, "diminished" }, dim7 = { 0, "diminished" }, mMaj7 = { 0, "melodic minor" }, mMaj9 = { 0, "melodic minor" }, m6 = { 0, "melodic minor" }, ["m6/9"] = { 0, "melodic minor" },
  ["maj7#5"] = { 9, "melodic minor" }, ["7b9sus4"] = { 10, "melodic minor" } }
function H.scale_for(c, key)
  local own = key and H.notes(key)
  if own and bits(own) == 7 and H.notes(c) & ~own == 0 then
    local mask = ((own >> c.root) | (own << (12 - c.root))) & 0xfff
    for _, s in ipairs(H.SCALES) do if s[2] == mask then return { root = c.root, mask = mask } end end
    return key
  end
  local g = GOES[c.name]
  if g then return { root = (c.root + g[1]) % 12, mask = NAMED[g[2]:gsub(" ", "")] } end
  return { root = c.root, mask = c.mask & 0x18 == 0x08 and 0x6ad or c.mask & 0x400 ~= 0 and 0x6b5 or c.mask & 0x40 ~= 0 and 0xad5 or c.mask & 0x10 ~= 0 and c.mask & 0x800 ~= 0 and 0xad5 or c.mask & 0x10 ~= 0 and 0xab5 or 0x6b5 }
end

-- The chord on a step of the scale (0 for the first), by taking every second note. nil for a scale that makes none.
function H.on_step(key, step, sevenths)
  local tones = {}
  for i = 0, 11 do if key.mask >> i & 1 == 1 then tones[#tones + 1] = i end end
  if #tones ~= 7 then return nil end
  local root, want = tones[step % 7 + 1], 0
  for i = 0, sevenths and 3 or 2 do want = want | 1 << (tones[(step + i * 2) % 7 + 1] - root) % 12 end
  for _, t in ipairs(H.TYPES) do if t.mask == want then return H.chord(key.root + root, t[1]) end end
  return sevenths and H.on_step(key, step, false) or nil
end
-- A scale without seven notes borrows its chords from the major or minor one it is closest to.
function H.harmony_of(key)
  if bits(key.mask) == 7 then return key end
  return { root = key.root, mask = H.has(key, key.root + 3) and not H.has(key, key.root + 4) and 0x5ad or 0xab5 }
end
-- A seventh chord with its ninth, or more, as far as the key has the notes
function H.extended(c, key)
  local nine, six = H.has(key, c.root + 2), H.has(key, c.root + 9)
  local name = c.name
  if name == "7" then name = nine and (six and "13" or "9") or H.has(key, c.root + 1) and "7b9" or name
  elseif nine then name = ({ maj7 = "maj9", m7 = "m9", m6 = "m6/9" })[name] or name end
  return H.chord(c.root, name, c.bass)
end
-- What could come after a chord, best first: { { chord, why, inside } }. The same ideas as Chord Pads.
function H.suggest_chords(after, from, count)
  local key, all = H.harmony_of(from), {}
  local rich = after and bits(after.mask) > 3
  local full = after and bits(after.mask) > 4 -- answered in kind
  local function put(chord, score, why)
    if chord and full then chord = H.extended(chord, key) end
    if not chord or after and chord.root == after.root and chord.name == after.name then return end
    if after then score = score + .25 * bits(H.notes(after) & H.notes(chord)) end
    for _, s in ipairs(all) do if s.chord.root == chord.root and s.chord.name == chord.name then if score > s.score then s.score, s.why = score, why end return end end
    all[#all + 1] = { chord = chord, score = score, why = why, inside = H.notes(chord) & ~H.notes(key) == 0 }
  end
  local HOME = { [0] = 2, 1, .6, 1.8, 1.8, 1.6, .2 }
  for step = 0, 6 do
    local c = H.on_step(key, step, rich)
    if c then
      local score, why = 2 + HOME[step] + (not after and step == 0 and 4 or 0), step == 0 and "Home" or "In the key"
      if after then
        local move = (c.root - after.root) % 12
        if move == 0 then score = score - 1.5
        elseif move == 5 then score, why = score + 2, step == 0 and "Comes home" or "A fifth down"
        elseif move == 1 or move == 2 then score, why = score + 1, step == 0 and "Home" or "A step up"
        elseif move == 8 or move == 9 then score, why = score + 1.2, step == 0 and "Home" or "Shares its notes"
        elseif move == 7 then score = score + 1 end
      end
      if c.mask & 0x80 == 0 then score, why = score - 1, "Tense" end
      put(c, score, why)
    end
  end
  local minor = H.has(key, key.root + 3) and not H.has(key, key.root + 4)
  local to_fifth = after and after.root == (key.root + 2) % 12 and 2 or 0 -- two, five, one
  for _, b in ipairs(minor and { { 7, "", "7", 4.2 + to_fifth, "Pulls home" }, { 5, "", "7", 2.4, "Brighter" }, { 1, "", "maj7", 2, "Dark" } } or { { 5, "m", "m6", 3, "Wistful" }, { 10, "", "7", 2.8, "Open" }, { 8, "", "maj7", 2.6, "Lifts" } }) do
    put(H.chord(key.root + b[1], rich and b[3] or b[2]), b[4], b[5])
  end
  if after then
    for step = 1, 5 do local to = H.on_step(key, step, false) if to and to.mask & 0x80 ~= 0 then put(H.chord(to.root + 7, "7"), 1.6 + (step > 3 and .8 or 0), "Pulls to " .. H.chord_name(to, key)) end end
    if after.mask & 0x410 == 0x410 then put(H.chord(after.root + 5, rich and (minor and "m7" or "maj7") or ""), 4.5, "Where it pulls") end
    if full then put(H.chord(key.root + 7, "7alt"), 2.8 + to_fifth, "Pulls hardest") end
  end
  table.sort(all, function(a, b) if a.score ~= b.score then return a.score > b.score end return a.chord.root < b.chord.root end)
  while #all > (count or 8) do all[#all] = nil end
  return all
end
return H
