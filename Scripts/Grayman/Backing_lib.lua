-- @noindex
-- Players for the chords of a song: a chords part and a bass part, by Rhythm Patterns following the Chords track, and a drum item. What they play goes by the song's style.
-- Load with: local A = dofile(script_dir .. "Backing_lib.lua")(Song_lib). The first half is plain Lua.
return function(Song)
local A = {}
local floor, max, min = math.floor, math.max, math.min

-- ------------------------------------------------------------- what to play ---
-- rate: 0 = 1/8, 1 = 1/16, 2 = 1/8 triplet, 5 = 1/4, as in Rhythm Patterns. Rows as in compiled/RhythmPatterns/Core/Pattern.h: A is the whole chord, a digit a step of the scale, L how loud.
-- The bass begins again with each chord, so a chord of two beats gets the start of the line.
local WALK = { rate = 5, rows = "1:x....... 3:.x.....x 5:..x...x. 6:...x.x.. 8:....x... L:76667666" }
local GROOVES = {
  swing = { name = "Swing", chords = { rate = 2, rows = "A:x-......x-....x-..x--... L:7.......5.....5...6....." }, bass = WALK, drums = "swing" },
  ballad = { name = "Ballad", chords = { rate = 5, rows = "A:x-x- L:6.5." }, bass = { rate = 5, rows = "1:x-.. 5:..x- L:6.5." }, drums = "ballad" },
  waltz = { name = "Waltz", chords = { rate = 2, rows = "A:...x-.x-. L:...6..5.." }, bass = { rate = 5, rows = "1:x..... 3:.x...x 5:..x.x. 8:...x.. L:766766" }, drums = "waltz" },
  bossa = { name = "Bossa nova", chords = { rate = 1, rows = "A:x--x--x---x--x-- L:7..5..6...6..5.." }, bass = { rate = 1, rows = "1:x-----.. 5:......x- L:7.....5." }, drums = "bossa" },
  latin = { name = "Latin", chords = { rate = 1, rows = "A:x..x..x...x..x.. L:7..6..7...6..6.." }, bass = { rate = 1, rows = "1:x--..... 5:...x--.. 8:......x- L:7..6..6." }, drums = "latin" },
  funk = { name = "Funk", chords = { rate = 1, rows = "A:x..x......x.x... L:7..5......6.5..." }, bass = { rate = 1, rows = "1:x..x..x...x.x... 8:.......x........ 7:..............x. L:8..55.67..6.75.5" }, drums = "funk" },
  straight = { name = "Straight", chords = { rate = 0, rows = "A:x--x--x- L:6..5..5." }, bass = { rate = 0, rows = "1:x--xx-x- L:7..56.5." }, drums = "rock" },
}
local WORDS = { { "waltz", "waltz" }, { "ballad", "ballad" }, { "bossa", "bossa" }, { "latin", "latin" }, { "samba", "latin" }, { "calypso", "latin" }, { "afro", "latin" }, { "cuban", "latin" }, { "funk", "funk" }, { "16ths", "funk" }, { "even", "straight" }, { "rock", "straight" }, { "pop", "straight" }, { "soul", "straight" }, { "folk", "straight" } }
function A.groove(style, top)
  local low = style:lower()
  local id = "swing"
  for _, w in ipairs(WORDS) do if low:find(w[1], 1, true) then id = w[2] break end end
  if top == 3 and (id == "swing" or id == "ballad") then id = "waltz" end
  if top ~= 3 and id == "waltz" then id = "swing" end
  return id, GROOVES[id]
end

local KICK, SIDE, SNARE, HAT, PEDAL, RIDE, BELL = 36, 37, 38, 42, 44, 51, 56
local DRUMS = { -- { note, velocity, beats }, over this many bars of four, or of three for the waltz
  swing = { 1, { RIDE, 88, 0, 2 }, { RIDE, 100, 1, 3 }, { RIDE, 62, 5 / 3, 11 / 3 }, { PEDAL, 74, 1, 3 }, { KICK, 34, 0, 1, 2, 3 } },
  ballad = { 1, { RIDE, 64, 0, 1, 2, 3 }, { RIDE, 42, 11 / 3 }, { PEDAL, 52, 1, 3 }, { KICK, 34, 0 } },
  waltz = { 1, { RIDE, 88, 0 }, { RIDE, 76, 1, 2 }, { RIDE, 56, 5 / 3 }, { PEDAL, 66, 1, 2 }, { KICK, 52, 0 } },
  bossa = { 2, { HAT, 58, 0, .5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5 }, { KICK, 74, 0, 2, 4, 6 }, { KICK, 56, 1.5, 3.5, 5.5, 7.5 }, { SIDE, 76, 0, 1.5, 3, 5, 6.5 } },
  latin = { 2, { RIDE, 66, 0, .5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5 }, { BELL, 58, 0, 2, 4, 6 }, { KICK, 76, 1.5, 3, 5.5, 7 }, { SIDE, 76, 1, 2, 4, 5.5, 7 }, { PEDAL, 60, 1, 3, 5, 7 } },
  funk = { 1, { HAT, 78, 0, 1, 2, 3 }, { HAT, 58, .5, 1.5, 2.5, 3.5 }, { HAT, 38, .25, .75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75 }, { KICK, 100, 0, 2.5 }, { KICK, 76, .75, 1.75 }, { SNARE, 98, 1, 3 }, { SNARE, 30, 2.25, 3.75 } },
  rock = { 1, { HAT, 74, 0, 1, 2, 3 }, { HAT, 56, .5, 1.5, 2.5, 3.5 }, { KICK, 96, 0, 2 }, { KICK, 76, 2.5 }, { SNARE, 92, 1, 3 } },
}
-- The notes of one turn of a groove, in quarter notes: { { at, pitch, velocity } }, and its length
function A.drums(id, top, bottom)
  local d, unit, notes = DRUMS[GROOVES[id].drums], 4 / bottom, {}
  if bottom == 4 and top == (id == "waltz" and 3 or 4) then
    for i = 2, #d do for k = 3, #d[i] do notes[#notes + 1] = { at = d[i][k], pitch = d[i][1], velocity = d[i][2] } end end
    return notes, d[1] * top
  end
  local cymbal = (id == "funk" or id == "straight" or id == "bossa") and HAT or RIDE
  for beat = 0, top - 1 do -- any other time signature, plainly
    notes[#notes + 1] = { at = beat * unit, pitch = cymbal, velocity = beat == 0 and 84 or 66 }
    if beat % 2 == 1 then notes[#notes + 1] = { at = beat * unit, pitch = PEDAL, velocity = 62 } end
  end
  notes[#notes + 1] = { at = 0, pitch = KICK, velocity = 70 }
  return notes, top * unit
end

-- A pattern as Rhythm Patterns saves it
function A.saved(p, line)
  local length, rows, levels = 1, {}, {}
  for letter, body in p.rows:gmatch("(%w):(%S+)") do
    length = max(length, #body)
    if letter == "L" then for i = 1, #body do local n = tonumber(body:sub(i, i)) if n then levels[i] = n == 6 and 100 or n * 100 // 6 end end
    else rows[#rows + 1] = letter .. ":" .. body .. ("."):rep(32 - #body) end
  end
  local out = { p.rate, length }
  for i = 1, 32 do out[#out + 1] = levels[i] or 100 end
  return (line and "line " or "") .. table.concat(rows, " ") .. " S:" .. ("."):rep(32) .. " =" .. table.concat(out, ",")
end
-- Rhythm Patterns' settings with a pattern in place of its first one. xml is what it saved, or nil and why not.
function A.settings(xml, p, line, name)
  local set = { mode = line and 0 or 1, pattern = 1, from = 1, start = line and 1 or 0, steps = 0, strum = 0, swing = 0, human = 12, noteLength = line and 92 or 100, bass = 0, fillEvery = 0, lasts = 0, keys = 0, sound = 0 }
  local head, rest = xml:match("^(.-<RhythmPatterns%s)(.*)$")
  if not head then return nil end
  local attributes, body = rest:match("^([^>]*)(>.*)$")
  for k, v in pairs(set) do
    local n
    attributes, n = (" " .. attributes):gsub("(%s" .. k .. '=")[^"]*"', "%1" .. ("%.1f"):format(v) .. '"')
    if n == 0 then attributes = attributes .. (" %s=\"%.1f\""):format(k, v) end
    attributes = attributes:gsub("^%s+", "")
  end
  local tag, steps, found = line and "Line" or "Pattern", A.saved(p, line), 0
  body, found = body:gsub("<" .. tag .. ' number="1"[^>]*/>', function() return ("<%s number=\"1\" name=\"%s\" steps=\"%s\"/>"):format(tag, name, steps) end, 1)
  return found == 1 and head .. attributes .. body or nil
end

local LETTERS, VALUE = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/", {}
for i = 1, 64 do VALUE[LETTERS:byte(i)] = i - 1 end
function A.decode(text)
  text = text:gsub("[^%w%+/=]", "")
  local out = {}
  for block in text:gmatch("....") do
    local a, b, c, d = block:byte(1, 4)
    local n = VALUE[a] << 18 | VALUE[b] << 12 | (VALUE[c] or 0) << 6 | (VALUE[d] or 0)
    out[#out + 1] = string.char(n >> 16, n >> 8 & 255, n & 255):sub(1, d == 61 and (c == 61 and 1 or 2) or 3)
  end
  return table.concat(out)
end
function A.encode(data)
  local out = {}
  for i = 1, #data, 3 do
    local a, b, c = data:byte(i, i + 2)
    local n = a << 16 | (b or 0) << 8 | (c or 0)
    local function s(shift) local k = (n >> shift & 63) + 1 return LETTERS:sub(k, k) end
    out[#out + 1] = s(18) .. s(12) .. (b and s(6) or "=") .. (c and s(0) or "=")
  end
  return table.concat(out)
end
-- REAPER's copy of a VST3's state: the length of the whole, and then JUCE's own block, which has the length of the text
function A.rewrite(chunk, change)
  local data = A.decode(chunk)
  local at = data:find("VC2!", 1, true)
  if not at or #data < at + 8 then return nil end
  local length = string.unpack("<I4", data, at + 4)
  local xml = data:sub(at + 8, at + 7 + length)
  local zero = xml:sub(-1) == "\0"
  local new = change((xml:gsub("%z+$", "")))
  local whole = string.unpack("<I4", data, 1)
  if not new or at ~= 9 or whole > #data then return nil end
  if zero then new = new .. "\0" end
  return A.encode(string.pack("<I4", whole + #new - #xml) .. data:sub(5, 8) .. "VC2!" .. string.pack("<I4", #new) .. new .. data:sub(at + 8 + length))
end

-- ------------------------------------------------------------- the project ---

local r = reaper
if not r then return A end
local MARK, GROOVE = "P_EXT:GraymanPart", "P_EXT:GraymanPartGroove"
A.NAMES = { chords = "Comping", bass = "Bass", drums = "Drums" }
A.PARTS = { "chords", "bass", "drums" }
function A.track(project, part)
  for i = 0, r.CountTracks(project) - 1 do
    local t = r.GetTrack(project, i)
    if select(2, r.GetSetMediaTrackInfo_String(t, MARK, "", false)) == part then return t end
  end
end
local function read(path) local f = io.open(path, "rb") if not f then return nil end local t = f:read("a") f:close() return t end
-- A new track at the end, that plays through what the MIDI library previews with
local function add_track(project, part)
  local at = r.CountTracks(project)
  local depth = 0
  for i = 0, at - 1 do depth = depth + r.GetMediaTrackInfo_Value(r.GetTrack(project, i), "I_FOLDERDEPTH") end
  if depth > 0 then local last = r.GetTrack(project, at - 1) r.SetMediaTrackInfo_Value(last, "I_FOLDERDEPTH", r.GetMediaTrackInfo_Value(last, "I_FOLDERDEPTH") - depth) end
  r.InsertTrackInProject(project, at, 0)
  local track = r.GetTrack(project, at)
  local chunk = read(r.GetResourcePath() .. "/Data/Grayman_MIDILibrary/instrument-" .. (part == "drums" and "drums" or "parts") .. ".txt")
  if chunk then r.SetTrackStateChunk(track, (chunk:gsub("\nTRACKID [^\n]*", ""):gsub("^<TRACK [^\n]*", "<TRACK " .. r.GetTrackGUID(track))), false) end
  if r.TrackFX_GetInstrument(track) < 0 and not (part == "drums" and r.TrackFX_GetCount(track) > 0) then
    for i = r.TrackFX_GetCount(track) - 1, 0, -1 do r.TrackFX_Delete(track, i) end
    r.TrackFX_AddByName(track, part == "drums" and "JS:Grayman/Preview_Drums" or "ReaSynth", false, -1000)
    if part ~= "drums" then r.TrackFX_SetParamNormalized(track, 0, 0, .35) end
  end
  r.GetSetMediaTrackInfo_String(track, "P_NAME", A.NAMES[part], true)
  r.GetSetMediaTrackInfo_String(track, MARK, part, true)
  r.GetSetMediaTrackInfo_String(track, "P_EXT:GraymanPreview", "", true)
  r.SetMediaTrackInfo_Value(track, "D_VOL", ({ chords = .5, bass = .8, drums = 1.2 })[part]) -- the chords behind the others
  for key, value in pairs { I_FOLDERDEPTH = 0, B_SHOWINTCP = 1, B_SHOWINMIXER = 1, B_MUTE = 0, I_SOLO = 0, I_RECARM = 0, B_MAINSEND = 1, I_SELECTED = 0 } do r.SetMediaTrackInfo_Value(track, key, value) end
  return track
end
local function patterns_on(track) for i = 0, r.TrackFX_GetCount(track) - 1 do if select(2, r.TrackFX_GetNamedConfigParm(track, i, "fx_name")):find("Rhythm Patterns", 1, true) then return i end end end
local function quiet(track) for i = 0, r.TrackFX_GetCount(track) - 1 do r.TrackFX_Show(track, i, 2) end if r.TrackFX_GetChainVisible(track) >= 0 then r.TrackFX_Show(track, 0, 0) end end
function A.installed(project) -- can Rhythm Patterns be used?
  if A.has == nil then
    A.has = false
    for i = 0, 1e5 do local ok, name = r.EnumInstalledFX(i) if not ok then break end if name:find("Rhythm Patterns (Grayman)", 1, true) then A.has = true break end end
  end
  return A.has
end
local function player(project, part, id)
  local track = A.track(project, part)
  local new = not track
  track = track or add_track(project, part)
  if not new and select(2, r.GetSetMediaTrackInfo_String(track, GROOVE, "", false)) == id then return true end -- as the user left it
  local fx = patterns_on(track)
  if not fx then fx = r.TrackFX_AddByName(track, "VST3:Rhythm Patterns (Grayman)", false, -1000) end
  if fx < 0 then return false end
  local line, g = part == "bass", GROOVES[id]
  local _, chunk = r.TrackFX_GetNamedConfigParm(track, fx, "vst_chunk")
  local changed = A.rewrite(chunk, function(xml) return A.settings(xml, g[part], line, g.name) end)
  if changed then r.TrackFX_SetNamedConfigParm(track, fx, "vst_chunk", changed) end
  quiet(track)
  r.GetSetMediaTrackInfo_String(track, GROOVE, id, true)
  return changed ~= nil
end
local function drums(project, style, played, from)
  local track = A.track(project, "drums") or add_track(project, "drums")
  local i = 1
  while i <= #played.bars do -- one item for each stretch of one time signature
    local a, j = played.bars[i], i
    while played.bars[j + 1] and played.bars[j + 1].top == a.top and played.bars[j + 1].bottom == a.bottom do j = j + 1 end
    local id = A.groove(style, a.bottom == 4 and a.top or 0)
    local notes, length = A.drums(id, a.top, a.bottom)
    local at, to = from + a.from, from + played.bars[j].to
    local item = r.CreateNewMIDIItemInProj(track, at, at + length, true)
    local take = r.GetActiveTake(item)
    local function ppq(beat) return floor(r.MIDI_GetPPQPosFromProjQN(take, at + beat) + .5) end
    for _, n in ipairs(notes) do r.MIDI_InsertNote(take, false, false, ppq(n.at), ppq(n.at + .12), 9, n.pitch, n.velocity, true) end
    r.MIDI_Sort(take)
    r.SetMediaItemInfo_Value(item, "B_LOOPSRC", 1)
    r.SetMediaItemInfo_Value(item, "D_LENGTH", r.TimeMap2_QNToTime(project, to) - r.TimeMap2_QNToTime(project, at))
    r.GetSetMediaItemTakeInfo_String(take, "P_NAME", GROOVES[id].name, true)
    r.GetSetMediaItemInfo_String(item, "P_EXT:GraymanPart", "drums", true)
    i = j + 1
  end
  quiet(track)
end
-- Inside Song.edit, once the chords are in. want: { chords, bass, drums = true }. Returns what couldn't be made, or nil.
function A.set(project, song, played, from, want)
  local old = A.track(project, "drums") -- the drums of the song before
  if old then for i = r.CountTrackMediaItems(old) - 1, 0, -1 do local item = r.GetTrackMediaItem(old, i) if select(2, r.GetSetMediaItemInfo_String(item, "P_EXT:GraymanPart", "", false)) == "drums" then r.DeleteTrackMediaItem(old, item) end end end
  local count, top = {}, 4
  for _, b in ipairs(played.bars) do local k = b.bottom == 4 and b.top or 0 count[k] = (count[k] or 0) + 1 end
  for k, n in pairs(count) do if n > (count[top] or 0) then top = k end end
  local id, problem = A.groove(song.style, top), nil
  for _, part in ipairs { "chords", "bass" } do if want[part] and not player(project, part, id) then problem = "Rhythm Patterns isn't installed, or is too old" end end
  if want.drums then drums(project, song.style, played, from) end
  r.TrackList_AdjustWindows(false)
  return problem
end
return A
end
