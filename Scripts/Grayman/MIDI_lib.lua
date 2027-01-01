-- @noindex
-- MIDI files, and what their notes say: the key, the kind of part, the chords, and whether two files are the same.
-- Load with: local M = dofile(script_dir .. "MIDI_lib.lua")
-- Plain Lua. Times and lengths are in beats (quarter notes). Pitch classes run from 0 (C) to 11.
local M = { VERSION = 2 } -- raise it when M.study() hears something differently, and files that were read before are read again
local floor, max, min, abs = math.floor, math.max, math.min, math.abs
local function round(v) return floor(v + .5) end

M.KINDS = { "chords", "bass", "melody", "arp", "drums", "song" }
M.NAMES = { chords = "Chords", bass = "Bass", melody = "Melody", arp = "Arp", drums = "Drums", song = "Song" }
local PC = { [0] = "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }
local LETTER = { C = 0, D = 2, E = 4, F = 5, G = 7, A = 9, B = 11 }
function M.pc_name(pc) return PC[pc % 12] end
function M.pitch_name(p) return PC[p % 12] .. (p // 12 - 1) end
function M.key_name(root, minor) return PC[root % 12] .. (minor and " minor" or " major") end

-- ------------------------------------------------------------------- files ---

local function variable(data, at)
  local v = 0
  for _ = 1, 4 do
    local b = data:byte(at)
    if not b then error("cut short", 0) end
    v, at = v << 7 | b & 0x7f, at + 1
    if b < 0x80 then break end
  end
  return v, at
end
-- What the library notes in the files it writes, so that it doesn't have to guess: "MIDI Library: kind=chords; key=0 minor; tags=house, deep"
function M.write_about(about)
  local out = {}
  if about.kind then out[1] = "kind=" .. about.kind end
  if about.key then out[#out + 1] = "key=" .. about.key.root .. (about.key.minor and " minor" or " major") end
  if about.tags and #about.tags > 0 then out[#out + 1] = "tags=" .. table.concat(about.tags, ", "):gsub("[;%c]", " ") end
  return "MIDI Library: " .. table.concat(out, "; ")
end
function M.read_about(text)
  local about = { tags = {} }
  for name, value in text:sub(14):gmatch("(%a+)=([^;]*)") do
    if name == "kind" and M.NAMES[value] then about.kind = value
    elseif name == "key" then
      local root, mode = value:match("^(%d+) (%a+)")
      if root and tonumber(root) < 12 then about.key = { root = tonumber(root), minor = mode == "minor" } end
    elseif name == "tags" then for t in value:gmatch("[^,]+") do about.tags[#about.tags + 1] = t:gsub("^%s+", ""):gsub("%s+$", "") end end
  end
  return about
end
-- Notes and other events of one track, in ticks
local function read_track(data, at, stop, song)
  local track = { notes = {}, others = {} }
  local tick, status, open = 0, 0, {}
  while at <= stop do
    local delta
    delta, at = variable(data, at)
    tick = tick + delta
    local b = data:byte(at)
    if not b then break end
    if b == 0xff then
      local kind = data:byte(at + 1)
      local size, from = variable(data, at + 2)
      local text = data:sub(from, from + size - 1)
      at = from + size
      if kind == 0x2f then break
      elseif kind == 3 and not track.name then track.name = text:gsub("[%c]", " "):gsub("^%s+", ""):gsub("%s+$", "")
      elseif kind == 1 and text:sub(1, 13) == "MIDI Library:" then song.about = M.read_about(text)
      elseif kind == 0x51 and size == 3 then
        local us = text:byte(1) << 16 | text:byte(2) << 8 | text:byte(3)
        if us > 0 then
          if not song.tempo then song.tempo = 6e7 / us end
          song.tempos = song.tempos + 1
        end
      elseif kind == 0x58 and size >= 2 and not song.sig then song.sig = { max(1, text:byte(1)), 1 << min(6, text:byte(2)) }
      elseif kind == 0x59 and size >= 2 and not song.key then
        local sharps = string.unpack("b", text)
        song.key = { root = (sharps * 7 + (text:byte(2) == 1 and 9 or 0)) % 12, minor = text:byte(2) == 1, sharps = sharps }
      end
    elseif b == 0xf0 or b == 0xf7 then
      local size, from = variable(data, at + 1)
      at = from + size
    else
      if b >= 0x80 then status, at = b, at + 1 end
      if status < 0x80 or status >= 0xf0 then error("damaged", 0) end
      local kind, channel = status & 0xf0, status & 0x0f
      local one = data:byte(at) or 0
      local two = kind ~= 0xc0 and kind ~= 0xd0 and (data:byte(at + 1) or 0) or nil
      at = at + (two and 2 or 1)
      local id = channel << 7 | one
      if kind == 0x90 and two > 0 then
        local n = { at = tick, pitch = one, velocity = two, channel = channel }
        track.notes[#track.notes + 1] = n
        open[id] = open[id] or {}
        table.insert(open[id], n)
      elseif kind == 0x90 or kind == 0x80 then
        local n = open[id] and table.remove(open[id], 1)
        if n then n.len = tick - n.at end
      else
        if kind == 0xc0 and not track.program then track.program = one end
        track.others[#track.others + 1] = { at = tick, channel = channel, bytes = two and string.char(status, one, two) or string.char(status, one) }
      end
    end
  end
  for _, list in pairs(open) do for _, n in ipairs(list) do n.len = max(0, tick - n.at) end end
  track.stop = tick
  return track
end

-- Reads a file's bytes. Returns { parts, length, bar, bars, tempo, sig, key }, or nil and the reason.
-- A part is { name, notes = { { at, len, pitch, velocity, channel } }, others = { { at, bytes } } }.
function M.read(data)
  local from = data:sub(1, 2000):find("MThd", 1, true) -- some are wrapped in a RIFF file
  if not from or #data < from + 13 then return nil, "This isn't a MIDI file" end
  local size, format, count, ppq = string.unpack(">I4I2I2I2", data, from + 4)
  if ppq & 0x8000 ~= 0 or ppq == 0 then return nil, "This file is timed in film frames, not beats" end
  local song, at, stop = { parts = {}, tempos = 0, format = format }, from + 8 + size, 0
  local ok, problem = pcall(function()
    while at + 7 <= #data do
      local id, length = data:sub(at, at + 3), string.unpack(">I4", data, at + 4)
      if id == "MTrk" then
        local track = read_track(data, at + 8, min(#data, at + 7 + length), song)
        stop = max(stop, track.stop / ppq)
        local by, order = {}, {} -- one part for each channel
        for _, n in ipairs(track.notes) do
          if not by[n.channel] then by[n.channel] = { name = track.name, program = track.program, channel = n.channel, notes = {}, others = {} } order[#order + 1] = n.channel end
          local part = by[n.channel]
          part.notes[#part.notes + 1] = { at = n.at / ppq, len = max(n.len or 0, 1) / ppq, pitch = n.pitch, velocity = n.velocity, channel = n.channel }
        end
        for _, e in ipairs(track.others) do if by[e.channel] then table.insert(by[e.channel].others, { at = e.at / ppq, bytes = e.bytes }) end end
        table.sort(order)
        for _, c in ipairs(order) do song.parts[#song.parts + 1] = by[c] end
      end
      at = at + 8 + length
    end
  end)
  if not ok and #song.parts == 0 then return nil, "This file is " .. tostring(problem) end
  if #song.parts == 0 then return nil, "There are no notes in this file" end
  M.measure(song, stop)
  return song
end
-- The length in whole bars. stop: where the file says it ends, which counts if it is on a bar and not far past the notes.
function M.measure(song, stop)
  local last = 0
  for _, p in ipairs(song.parts) do for _, n in ipairs(p.notes) do last = max(last, n.at + min(n.len, 64)) end end
  local sig = song.sig or { 4, 4 }
  song.bar = 4 * sig[1] / sig[2]
  song.bars = max(1, math.ceil((last - .12) / song.bar))
  local said = (stop or 0) / song.bar
  if abs(said - round(said)) < .01 and round(said) > song.bars and round(said) <= song.bars * 2 then song.bars = round(said) end
  song.length = song.bars * song.bar
end

local function number(v) -- of variable length
  local out = string.char(v & 0x7f)
  v = v >> 7
  while v > 0 do out, v = string.char(v & 0x7f | 0x80) .. out, v >> 7 end
  return out
end
local PPQ = 960
-- song: { parts, length, tempo, sig, key = { root, minor } }. Returns the bytes of a file.
function M.write(song)
  local function chunk(events, length)
    table.sort(events, function(a, b) if a[1] ~= b[1] then return a[1] < b[1] end if a[2] ~= b[2] then return a[2] < b[2] end return a[4] < b[4] end)
    local out, now = {}, 0
    for _, e in ipairs(events) do out[#out + 1] = number(e[1] - now) .. e[3] now = e[1] end
    out[#out + 1] = number(max(0, round(length * PPQ) - now)) .. "\xff\x2f\0"
    local body = table.concat(out)
    return "MTrk" .. string.pack(">I4", #body) .. body
  end
  local function meta(kind, text) return "\xff" .. string.char(kind) .. number(#text) .. text end
  local first, sig = {}, song.sig or { 4, 4 }
  if song.name then first[1] = { 0, 0, meta(3, song.name), 0 } end
  if song.about then first[#first + 1] = { 0, 0, meta(1, M.write_about(song.about)), 0.5 } end
  if song.tempo then first[#first + 1] = { 0, 0, meta(0x51, string.pack(">I3", round(6e7 / song.tempo))), 1 } end
  first[#first + 1] = { 0, 0, meta(0x58, string.char(sig[1], round(math.log(sig[2], 2)), 24, 8)), 2 }
  if song.key then
    local major = (song.key.root + (song.key.minor and 3 or 0)) % 12
    local sharps = (major * 7) % 12
    if sharps > 6 then sharps = sharps - 12 end
    first[#first + 1] = { 0, 0, meta(0x59, string.pack("bB", sharps, song.key.minor and 1 or 0)), 3 }
  end
  local chunks = { chunk(first, 0) }
  for _, p in ipairs(song.parts) do
    local events = {}
    if p.name and p.name ~= "" then events[1] = { 0, 0, meta(3, p.name), 0 } end
    for i, e in ipairs(p.others or {}) do events[#events + 1] = { max(0, round(e.at * PPQ)), 1, e.bytes, i } end
    for i, n in ipairs(p.notes) do
      local from = max(0, round(n.at * PPQ))
      local to = max(from + 1, round((n.at + n.len) * PPQ))
      events[#events + 1] = { from, 3, string.char(0x90 | n.channel or 0, n.pitch, n.velocity), i }
      events[#events + 1] = { to, 2, string.char(0x80 | n.channel or 0, n.pitch, 0), i }
    end
    chunks[#chunks + 1] = chunk(events, song.length)
  end
  return "MThd" .. string.pack(">I4I2I2I2", 6, 1, #chunks, PPQ) .. table.concat(chunks)
end

-- ------------------------------------------------------------------ chords ---

-- Notes above the root. The first ones win when two fit as well.
local CHORDS = {
  { "", 0, 4, 7 }, { "m", 0, 3, 7 }, { "7", 0, 4, 7, 10 }, { "maj7", 0, 4, 7, 11 }, { "m7", 0, 3, 7, 10 },
  { "sus4", 0, 5, 7 }, { "sus2", 0, 2, 7 }, { "dim", 0, 3, 6 }, { "aug", 0, 4, 8 }, { "m7b5", 0, 3, 6, 10 }, { "dim7", 0, 3, 6, 9 },
  { "add9", 0, 2, 4, 7 }, { "madd9", 0, 2, 3, 7 }, { "9", 0, 2, 4, 7, 10 }, { "maj9", 0, 2, 4, 7, 11 }, { "m9", 0, 2, 3, 7, 10 },
  { "6", 0, 4, 7, 9 }, { "m6", 0, 3, 7, 9 }, { "7sus4", 0, 5, 7, 10 }, { "9sus4", 0, 2, 5, 7, 10 }, { "m11", 0, 2, 3, 5, 7, 10 }, { "13", 0, 2, 4, 7, 9, 10 },
  { "6/9", 0, 2, 4, 7, 9 }, { "maj7#11", 0, 4, 6, 7, 11 }, { "7b9", 0, 1, 4, 7, 10 }, { "7#9", 0, 3, 4, 7, 10 }, { "7#5", 0, 4, 8, 10 }, { "7b5", 0, 4, 6, 10 }, { "mMaj7", 0, 3, 7, 11 }, { "5", 0, 7 },
  { "7#11", 0, 4, 6, 7, 10 }, { "9#11", 0, 2, 4, 6, 7, 10 }, { "13#11", 0, 2, 4, 6, 9, 10 }, { "7b13", 0, 4, 7, 8, 10 }, { "9#5", 0, 2, 4, 8, 10 }, { "13b9", 0, 1, 4, 9, 10 }, { "7b5b9", 0, 1, 4, 6, 10 }, { "7#5b9", 0, 1, 4, 8, 10 }, { "7#5#9", 0, 3, 4, 8, 10 }, { "7alt", 0, 1, 3, 4, 8, 10 }, { "maj7#5", 0, 4, 8, 11 }, { "maj9#11", 0, 2, 4, 6, 7, 11 }, { "m13", 0, 2, 3, 9, 10 }, { "m6/9", 0, 2, 3, 7, 9 }, { "mMaj9", 0, 2, 3, 7, 11 }, { "13sus4", 0, 2, 5, 9, 10 }, { "7b9sus4", 0, 1, 5, 7, 10 }, { "m9b5", 0, 2, 3, 6, 10 },
}
M.CHORDS = {}
for i, c in ipairs(CHORDS) do
  local mask = 0
  for k = 2, #c do mask = mask | 1 << c[k] end
  CHORDS[i] = { name = c[1], mask = mask, notes = { table.unpack(c, 2) } }
  M.CHORDS[c[1]] = CHORDS[i]
end
local function bits(v) local n = 0 while v > 0 do n, v = n + (v & 1), v >> 1 end return n end
-- mask: the pitch classes that sound, bass: the lowest of them. Returns { root, name, bass }.
function M.chord(mask, bass)
  local best, top
  for root = 0, 11 do
    if mask >> root & 1 == 1 then
      local own = (mask >> root | mask << (12 - root)) & 0xfff
      for i, c in ipairs(CHORDS) do
        local missing, extra = c.mask & ~own, own & ~c.mask
        if missing & ~0x80 == 0 or missing == 0 then -- only the fifth may be left out
          local score = -bits(extra) * 3 - bits(missing) * 2.6 + (root == bass and 2.2 or i > 30 and -2.4 or 0) - i * .01 -- the rarer ones are seldom upside down
          if not top or score > top then top, best = score, { root = root, name = c.name, bass = bass } end
        end
      end
    end
  end
  return best
end
function M.chord_name(c, shift)
  shift = shift or 0
  return PC[(c.root + shift) % 12] .. c.name .. (c.bass and c.bass ~= c.root and "/" .. PC[(c.bass + shift) % 12] or "")
end
-- The harmony, half a bar at a time, without passing notes: { { at, root, name, bass } }
function M.chords(notes, bar)
  local list, step = {}, bar % 2 == 0 and bar / 2 or bar
  local cells = {}
  for _, n in ipairs(notes) do
    local to = n.at + min(n.len, 64)
    for i = floor((n.at + .06) / step), floor((to - .06) / step) do
      local c = cells[i] or { low = {}, sum = {} }
      cells[i], cells.last = c, max(cells.last or 0, i)
      local share = min(to, (i + 1) * step) - max(n.at, i * step)
      if share > 0 then c.sum[n.pitch % 12] = (c.sum[n.pitch % 12] or 0) + share c.low[n.pitch] = (c.low[n.pitch] or 0) + share end
    end
  end
  for i = 0, cells.last or -1 do
    local c = cells[i]
    if c then
      local top, mask, low = 0, 0, nil
      for pc, v in pairs(c.sum) do c.sum[pc] = min(v, step) top = max(top, c.sum[pc]) end -- doubled in octaves, a note counts once
      for pc, v in pairs(c.sum) do if v >= top * .34 then mask = mask | 1 << pc end end
      for _, least in ipairs { .15, 0 } do for p, v in pairs(c.low) do if not (low and least == 0) and mask >> p % 12 & 1 == 1 and v >= top * least and (not low or p < low) then low = p end end end
      if bits(mask) >= 2 then
        local x, last = M.chord(mask, low % 12), list[#list]
        if x and not (last and last.root == x.root and M.is_minor(last) == M.is_minor(x)) then x.at = i * step list[#list + 1] = x end
      end
    end
  end
  return list
end
-- A line that comes round again, once
function M.once(chords)
  for size = 2, #chords // 2 do
    local same = #chords % size == 0
    for i = size + 1, #chords do same = same and chords[i].root == chords[i - size].root and M.is_minor(chords[i]) == M.is_minor(chords[i - size]) end
    if same then return { table.unpack(chords, 1, size) } end
  end
  return chords
end

local ROMAN = { [0] = "I", "bII", "II", "bIII", "III", "IV", "bV", "V", "bVI", "VI", "bVII", "VII" }
local MINOR = { m = "", m7 = "7", madd9 = "add9", m9 = "9", m6 = "6", m11 = "11", dim = "dim", dim7 = "dim7", m7b5 = "7b5", mMaj7 = "maj7", m13 = "13", ["m6/9"] = "6/9", mMaj9 = "maj9", m9b5 = "9b5" }
function M.is_minor(c) return MINOR[c.name] ~= nil end
function M.numeral(chord, root, plain)
  local base = ROMAN[(chord.root - root) % 12]
  local low = MINOR[chord.name]
  if low then base = base:gsub("[IV]+", string.lower) end
  return base .. (plain and "" or low or chord.name)
end
local DEGREE = { i = 0, ii = 2, iii = 4, iv = 5, v = 7, vi = 9, vii = 11 }
local SUFFIX = { M = "", M7 = "maj7", M9 = "maj9", ["+"] = "aug", o = "dim", ["°"] = "dim", ["ø7"] = "m7b5", ["11"] = "m11" }
-- "bVImaj7" as { root = 8, name = "maj7" }, or nil
function M.parse_numeral(text)
  local flat, digits, rest = text:match("^([b#]?)([IViv]+)(.*)$")
  local degree = digits and DEGREE[digits:lower()]
  if not degree or digits ~= digits:lower() and digits ~= digits:upper() then return nil end
  degree = (degree + (flat == "b" and -1 or flat == "#" and 1 or 0)) % 12
  if digits == digits:lower() then
    local name = SUFFIX[rest]
    for full, short in pairs(MINOR) do if short == rest and (full ~= "dim" and full ~= "dim7" or rest ~= "") then name = full end end
    if rest == "" then name = "m" end
    name = name or M.CHORDS[rest] and rest -- sus chords are neither
    return name and M.CHORDS[name] and { root = degree, name = name }
  end
  local name = SUFFIX[rest] or rest
  return M.CHORDS[name] and { root = degree, name = name }
end
-- A whole line of them, or nil if any word isn't one
function M.parse_progression(text)
  local list = {}
  for word in text:gmatch("[^%s%-,]+") do
    local c = M.parse_numeral(word)
    if not c then return nil end
    list[#list + 1] = c
  end
  return #list > 1 and list or nil
end
local OPEN = { ["5"] = true, sus2 = true, sus4 = true, ["7sus4"] = true, ["9sus4"] = true }
-- For comparing: roots and major or minor only, counted from the major key with the same notes, so C major and A minor give the same.
function M.progression_id(chords, key)
  local home, out = key.root + (key.minor and 3 or 0), {}
  for _, c in ipairs(chords) do
    local step = ("%x"):format((c.root - home) % 12) .. (M.is_minor(c) and "m" or OPEN[c.name] and "x" or "M") -- x: could be either
    if out[#out] ~= step then out[#out + 1] = step end
  end
  if #out > 2 and out[1] == out[#out] then out[#out] = nil end -- it comes round to where it began
  return table.concat(out)
end
-- The same for something typed. In a line with "i", that is the home chord.
function M.typed_progression(text)
  local list = M.parse_progression(text)
  if not list then return nil end
  local minor = false
  for _, c in ipairs(list) do if c.root == 0 then minor = M.is_minor(c) end end
  if minor and not text:find("b[IViv]") then -- in a minor key many write VI for bVI
    for _, c in ipairs(list) do if not M.is_minor(c) and (c.root == 4 or c.root == 9 or c.root == 11) then c.root = c.root - 1 end end
  end
  return M.progression_id(list, { root = 0, minor = minor }), list
end
-- The longest line of numerals in a file's name
function M.progression_in(name)
  local best, now = {}, {}
  for word in (name .. " ."):gmatch("[^%s%-,()]+") do
    if M.parse_numeral(word) then now[#now + 1] = word else if #now > #best then best = now end now = {} end
  end
  if #best > 1 then return table.concat(best, " ") end
end
-- Is one in the other, wherever the loop starts?
function M.has_progression(id, wanted)
  if #wanted > #id * 2 then return false end
  local line = id .. id
  for from = 1, math.min(#id, #line - #wanted + 1), 2 do
    local same = true
    for i = 1, #wanted, 2 do
      local a, b = line:sub(from + i, from + i), wanted:sub(i + 1, i + 1)
      if line:sub(from + i - 1, from + i - 1) ~= wanted:sub(i, i) or a ~= b and a ~= "x" and b ~= "x" then same = false break end
    end
    if same then return true end
  end
  return false
end

-- --------------------------------------------------------------------- key ---

local MAJOR = { [0] = 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 } -- how much each note belongs (Krumhansl)
local MINORS = { [0] = 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 }
-- How long each pitch class sounds, as shares
function M.weights(notes)
  local w, total = {}, 0
  for i = 0, 11 do w[i] = 0 end
  for _, n in ipairs(notes) do local d = min(4, n.len) + .1 w[n.pitch % 12] = w[n.pitch % 12] + d total = total + d end
  for i = 0, 11 do w[i] = w[i] / max(total, 1e-9) end
  return w
end
local function fits(w, profile, root)
  local mx, my = 1 / 12, 0
  for i = 0, 11 do my = my + profile[i] / 12 end
  local xy, xx, yy = 0, 0, 0
  for i = 0, 11 do
    local x, y = w[(i + root) % 12] - mx, profile[i] - my
    xy, xx, yy = xy + x * y, xx + x * x, yy + y * y
  end
  return xx > 0 and xy / math.sqrt(xx * yy) or 0
end
-- hint: { root, minor } from the name, where minor may be nil. sure: the hint is a whole key, and is taken as it is.
function M.key(notes, hint)
  if hint and hint.minor ~= nil then return { root = hint.root, minor = hint.minor } end
  local w = M.weights(notes)
  local first, last, from, to = nil, nil, math.huge, -math.huge -- the lowest of the first and of the last notes
  for _, n in ipairs(notes) do from, to = min(from, n.at), max(to, n.at) end
  for _, n in ipairs(notes) do
    if n.at < from + .1 and (not first or n.pitch < first) then first = n.pitch end
    if n.at > to - .1 and (not last or n.pitch < last) then last = n.pitch end
  end
  local best, top
  for root = 0, 11 do
    for _, minor in ipairs { false, true } do
      local s = fits(w, minor and MINORS or MAJOR, root) + (first and first % 12 == root and .12 or 0) + (last and last % 12 == root and .05 or 0)
      if hint and hint.root == root then s = s + .22 end
      if not top or s > top then top, best = s, { root = root, minor = minor } end
    end
  end
  return best
end
-- The key a name gives: "A# Maj", "Dbm", "E minor", "C - I V vi IV". minor is nil if the name doesn't say.
function M.key_in(name)
  local function pc(letter, sign) return (LETTER[letter] + (sign == "#" and 1 or sign == "b" and -1 or 0)) % 12 end
  local letter, sign, mode = name:match("%f[%w]([A-G])([#b]?)[%s_%-]*([Mm][aA][jJ])")
  if letter then return { root = pc(letter, sign), minor = false } end
  letter, sign, mode = name:match("%f[%w]([A-G])([#b]?)[%s_%-]*([Mm][iI][nN])%f[%A]")
  if not letter then letter, sign, mode = name:match("%f[%w]([A-G])([#b]?)[%s_%-]*([Mm][iI][nN][oO][rR])") end
  if not letter then letter, sign = name:match("%f[%w]([A-G])([#b]?)m%f[%W]") end
  if letter then return { root = pc(letter, sign), minor = true } end
  letter, sign = name:match("%[([A-G])([#b]?)%]")
  if letter then return { root = pc(letter, sign), minor = false } end
  letter, sign = name:match("^([A-G])([#b]?)%s+%-")
  if not letter then letter, sign = name:match("[_%s]([A-G])([#b]?)$") end
  if letter then return { root = pc(letter, sign) } end
end
-- How far to move a part so that it fits a key ({ root, mask }, as Key_lib keeps it). own: the part's key. From -5 to 6.
function M.fit(weights, own, key)
  local best, top
  for i = 0, 11 do
    local t = i > 6 and i - 12 or i
    local s = 0
    for pc = 0, 11 do if key.mask >> ((pc + t - key.root) % 12) & 1 == 1 then s = s + weights[pc] end end
    local minor = key.mask & 0x18 == 0x08 -- a minor third and no major one
    if own and (own.root + t) % 12 == key.root and own.minor == minor then s = s + .15 end
    s = s - abs(t) * .002
    if not top or s > top + 1e-9 then top, best = s, t end
  end
  return best
end

-- -------------------------------------------------------------------- kind ---

local WORDS = { -- what a name or folder calls it
  { "drums", "drum", "drums", "perc", "percussion", "breakbeat", "breakbeats", "kick", "snare", "hat", "hats", "hihat", "clap", "claps", "4otf", "toms" },
  { "chords", "chord", "chords", "progression", "progressions", "pad", "pads", "stab", "stabs" },
  { "bass", "bass", "bassline", "basslines", "sub", "808" }, { "arp", "arp", "arps", "arpeggio", "arpeggios" },
  { "melody", "melody", "melodies", "lead", "riff", "riffs", "hook", "topline", "motif" },
}
function M.words(text)
  local set = {}
  for w in text:gsub("(%l)(%u)", "%1 %2"):gsub("(%a)(%d)", "%1 %2"):gsub("(%d)(%a)", "%1 %2"):lower():gmatch("%w+") do set[w] = true end
  if text:lower():find("4otf", 1, true) then set["4otf"] = true end
  return set
end
function M.kind_in(text)
  local set = M.words(text)
  for _, k in ipairs(WORDS) do for i = 2, #k do if set[k[i]] then return k[1] end end end
end
-- Notes struck together: { { at, n, low, high } }
function M.strikes(notes)
  local list = {}
  for _, n in ipairs(notes) do list[#list + 1] = n end
  table.sort(list, function(a, b) if a.at ~= b.at then return a.at < b.at end return a.pitch < b.pitch end)
  local out = {}
  for _, n in ipairs(list) do
    local last = out[#out]
    if last and n.at - last.at < .07 then last.n, last.low, last.high = last.n + 1, min(last.low, n.pitch), max(last.high, n.pitch)
    else out[#out + 1] = { at = n.at, n = 1, low = n.pitch, high = n.pitch } end
  end
  return out
end
-- One part's kind. said: what its name calls it.
function M.kind(part, said)
  local notes = part.notes
  local ten, counts, distinct, low, pitch, long = 0, {}, 0, true, 0, 0
  for _, n in ipairs(notes) do
    if n.channel == 9 then ten = ten + 1 end
    if not counts[n.pitch] then counts[n.pitch], distinct = 0, distinct + 1 end
    counts[n.pitch] = counts[n.pitch] + 1
    if n.pitch < 35 or n.pitch > 59 then low = false end
    pitch, long = pitch + n.pitch, long + (n.len > .55 and 1 or 0)
  end
  if ten > #notes / 2 then return "drums" end
  local kit = (counts[35] or counts[36]) and (counts[37] or counts[38] or counts[39] or counts[40]) and (counts[42] or counts[44] or counts[46]) or said == "drums"
  if kit and (low or said == "drums") and long < #notes * .3 and distinct <= 16 and (not said or said == "drums") then return "drums" end
  local strikes = M.strikes(notes)
  local each, sounding, total = #notes / #strikes, 0, 0
  for _, n in ipairs(notes) do sounding = sounding + n.len end
  local first, last = strikes[1].at, 0
  for _, n in ipairs(notes) do last = max(last, n.at + n.len) end
  sounding = sounding / max(.25, last - first)
  if each >= 1.8 or each >= 1.5 and sounding >= 2.4 then return "chords" end
  pitch = pitch / #notes
  if each < 1.5 and (said == "arp" or said == "melody" and pitch > 48 or said == "bass" and pitch < 60) then return said end
  if each < 1.3 and pitch < 51 then return "bass" end
  if each < 1.2 and #strikes >= 8 then
    local steps, leaps, common = {}, 0, 0
    for i = 2, #strikes do
      local d = round((strikes[i].at - strikes[i - 1].at) * 12)
      steps[d] = (steps[d] or 0) + 1
      if abs(strikes[i].low - strikes[i - 1].low) >= 3 then leaps = leaps + 1 end
    end
    local step
    for d, n in pairs(steps) do if n > common then step, common = d, n end end
    total = #strikes - 1
    if step <= 6 and common >= total * .8 and leaps >= total * (said == "arp" and .2 or .55) then return "arp" end
  end
  return "melody"
end

-- -------------------------------------------------------------- everything ---

local function mix(hash, v) return ((hash ~ (v & 0xffff)) * 0x100000001b3) ~ (hash >> 29) end
-- The same for two files with the same notes, whatever their key, loudness and small differences in timing. Drums have no key.
function M.fingerprint(notes, drums)
  local list, base = {}, 127
  for _, n in ipairs(notes) do list[#list + 1] = { round(n.at * 12), n.pitch, max(1, round(n.len * 2)) } base = min(base, n.pitch) end
  if drums then base = 0 end
  table.sort(list, function(a, b) if a[1] ~= b[1] then return a[1] < b[1] end if a[2] ~= b[2] then return a[2] < b[2] end return a[3] < b[3] end)
  local hash = 0x4bf29ce484222325
  for _, n in ipairs(list) do hash = mix(mix(mix(hash, n[1]), n[2] - base), drums and 1 or n[3]) end
  return ("%016x"):format(hash)
end
function M.all_notes(song, tonal)
  local all = {}
  for _, p in ipairs(song.parts) do if not (tonal and p.kind == "drums") then for _, n in ipairs(p.notes) do all[#all + 1] = n end end end
  return all
end
-- "I V vi IV" and so on, for a list of chords. At most count of them.
function M.numerals(chords, key, count)
  local out = {}
  for i = 1, min(#chords, count or 16) do out[i] = M.numeral(chords[i], key.root) end
  return table.concat(out, " ")
end
-- Works out what a file holds. name and folder can help. Also sets part.kind for each part.
-- Returns { kind, key = { root, minor } or nil, tempo or nil, bars, bar, count, parts, id, chords, numerals, progression }.
function M.study(song, name, folder)
  name, folder = name or "", folder or ""
  local said = M.kind_in(name) or M.kind_in(folder:match("[^/\\]*$") or "") or M.kind_in(folder)
  local facts, kinds = { bars = song.bars, bar = song.bar, parts = #song.parts, count = 0 }, {}
  for _, p in ipairs(song.parts) do
    p.kind = M.kind(p, #song.parts == 1 and said or M.kind_in(p.name or ""))
    kinds[p.kind] = (kinds[p.kind] or 0) + 1
    facts.count = facts.count + #p.notes
  end
  local all, tonal = M.all_notes(song), M.all_notes(song, true)
  local different = 0
  for _ in pairs(kinds) do different = different + 1 end
  if song.bars > 40 or #song.parts > 2 and different > 1 then facts.kind = "song"
  elseif different == 1 then facts.kind = song.parts[1].kind
  else facts.kind = kinds.chords and "chords" or song.parts[1].kind end
  local about = song.about or {}
  facts.kind = about.kind or facts.kind
  if about.kind and #song.parts == 1 then song.parts[1].kind = about.kind end
  if #tonal > 0 and facts.kind ~= "drums" then
    local hint = about.key or M.key_in(name) or M.key_in(folder:match("[^/\\]*$") or "")
    if not (hint and hint.minor ~= nil) and song.key and (song.key.sharps ~= 0 or song.key.minor) then hint = song.key end -- C major is what a program writes when nobody chose
    if hint and hint.minor == nil then
      local mode = (folder:match("[^/\\]*$") or ""):lower()
      if mode == "major" or mode == "minor" then hint = { root = hint.root, minor = mode == "minor" } end
    end
    facts.key = M.key(tonal, hint)
    if facts.kind == "chords" or facts.kind == "song" and song.bars <= 64 then
      local chords = M.once(M.chords(tonal, song.bar))
      if #chords > 1 and #chords <= 64 then
        facts.numerals, facts.progression = M.numerals(chords, facts.key), M.progression_id(chords, facts.key)
        local names = {}
        for i = 1, min(16, #chords) do names[i] = M.chord_name(chords[i]) end
        facts.chords = table.concat(names, " ")
      end
    end
  end
  local named = facts.kind ~= "drums" and M.progression_in(name) -- whoever named it knows best
  if named then facts.progression, facts.numerals = M.typed_progression(named), facts.numerals or named end
  facts.tempo = M.tempo_in(name) or song.tempo and abs(song.tempo - 120) > .01 and round(song.tempo * 10) / 10 or nil -- 120 is what a file says when nobody chose
  facts.tags = about.tags
  facts.id = M.fingerprint(all, facts.kind == "drums")
  return facts
end
function M.tempo_in(name)
  local v = name:match("(%d%d%d?)%s*[bB][pP][mM]")
  v = tonumber(v)
  if v and v >= 40 and v <= 260 then return v end
end

-- The song with some of its parts, moved by shift. only: { [part number] = true }, or nil for all.
function M.shaped(song, shift, only)
  local out = { parts = {}, length = song.length, bars = song.bars, bar = song.bar, sig = song.sig, tempo = song.tempo }
  for i, p in ipairs(song.parts) do
    if not only or only[i] then
      local part = { name = p.name, kind = p.kind, channel = p.channel, notes = {}, others = p.others, number = i }
      for k, n in ipairs(p.notes) do
        local pitch = n.pitch + (p.kind == "drums" and 0 or shift)
        while pitch > 127 do pitch = pitch - 12 end while pitch < 0 do pitch = pitch + 12 end
        part.notes[k] = { at = n.at, len = n.len, pitch = pitch, velocity = n.velocity, channel = n.channel }
      end
      out.parts[#out.parts + 1] = part
    end
  end
  return out
end
-- Several songs at once, as M.shaped() gives them. Shorter ones go round until the longest ends.
function M.layer(songs)
  if #songs == 1 then return songs[1] end
  local out = { parts = {}, length = 0, bars = 0, bar = songs[1].bar, sig = songs[1].sig, tempo = songs[1].tempo }
  for _, s in ipairs(songs) do if s.length > out.length then out.length, out.bars = s.length, s.bars end end
  for _, s in ipairs(songs) do
    for _, p in ipairs(s.parts) do
      local part = { name = s.name or p.name, kind = p.kind, channel = p.channel, notes = {}, others = {}, number = #out.parts + 1 }
      for pass = 0, math.ceil(out.length / s.length - .001) - 1 do
        local by = pass * s.length
        for _, n in ipairs(p.notes) do if n.at + by < out.length then part.notes[#part.notes + 1] = { at = n.at + by, len = min(n.len, out.length - n.at - by), pitch = n.pitch, velocity = n.velocity, channel = n.channel } end end
        for _, e in ipairs(p.others or {}) do if e.at + by < out.length then part.others[#part.others + 1] = { at = e.at + by, bytes = e.bytes } end end
      end
      out.parts[#out.parts + 1] = part
    end
  end
  return out
end
return M
