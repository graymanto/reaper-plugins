-- @noindex
-- The song library: the songs the user has added, searching them, and putting one in the project.
-- Load with: local B = dofile(script_dir .. "Songbook_lib.lua")(Song_lib, iReal_lib). The first half is plain Lua. Only the second half needs REAPER.
return function(Song, I)
local B = {}
local H = Song.H
local max, min, floor = math.max, math.min, math.floor

-- --------------------------------------------------------------- the files ---

local HEAD, MINE = "Grayman songs 1", "Grayman songs, mine 1"
local function clean(text) return (tostring(text or ""):gsub("[%c]", " ")) end
local function split(line)
  local out = {}
  for part in (line .. "\t"):gmatch("([^\t]*)\t") do out[#out + 1] = part end
  return out
end
function B.id(song) return (song.title .. "|" .. song.composer):lower() end
-- What is worked out from a song for the list
function B.prepare(song)
  song.id, song.low = B.id(song), song.title:lower()
  song.hay = table.concat({ song.low, song.composer, song.style, song.key, song.list or "" }, "\n"):lower()
  return song
end
function B.write_songs(songs)
  local out = { HEAD }
  for _, s in ipairs(songs) do out[#out + 1] = table.concat({ clean(s.title), clean(s.composer), clean(s.style), clean(s.key), ("%g"):format(s.tempo or 0), ("%d"):format(s.choruses or 0), clean(s.list), ("%d"):format(s.added or 0), clean(s.music) }, "\t") end
  return table.concat(out, "\n") .. "\n"
end
function B.read_songs(text)
  local songs = {}
  if text:sub(1, #HEAD) ~= HEAD then return songs end
  for line in text:gmatch("[^\n]+") do
    local v = split(line)
    if #v == 9 then songs[#songs + 1] = B.prepare { title = v[1], composer = v[2], style = v[3], key = v[4], tempo = tonumber(v[5]) or 0, choruses = tonumber(v[6]) or 0, list = v[7] ~= "" and v[7] or nil, added = tonumber(v[8]) or 0, music = v[9] } end
  end
  return songs
end
-- What the user chose for a song: { favourite, count, last, by, tempo, choruses }
function B.write_mine(mine)
  local out, ids = { MINE }, {}
  for id in pairs(mine) do ids[#ids + 1] = id end
  table.sort(ids)
  for _, id in ipairs(ids) do
    local m = mine[id]
    if m.favourite or (m.count or 0) > 0 or m.by or m.tempo or m.choruses then
      out[#out + 1] = table.concat({ clean(id), m.favourite and 1 or 0, ("%d"):format(m.count or 0), ("%d"):format(m.last or 0), m.by and ("%d"):format(m.by) or "", m.tempo and ("%g"):format(m.tempo) or "", m.choruses and ("%d"):format(m.choruses) or "" }, "\t")
    end
  end
  return table.concat(out, "\n") .. "\n"
end
function B.read_mine(text)
  local mine = {}
  if text:sub(1, #MINE) ~= MINE then return mine end
  for line in text:gmatch("[^\n]+") do
    local v = split(line)
    if #v == 7 then mine[v[1]] = { favourite = v[2] == "1" or nil, count = tonumber(v[3]) or 0, last = tonumber(v[4]) or 0, by = tonumber(v[5]), tempo = tonumber(v[6]), choruses = tonumber(v[7]) } end
  end
  return mine
end
-- Adds the ones that aren't there yet. Returns how many were new, and how many were there.
function B.add(songs, found, now)
  local have, new, old = {}, 0, 0
  for _, s in ipairs(songs) do have[s.id .. "\n" .. s.music] = true end
  for _, s in ipairs(found) do
    B.prepare(s)
    local key = s.id .. "\n" .. s.music
    if have[key] then old = old + 1 else have[key], new, s.added = true, new + 1, now songs[#songs + 1] = s end
  end
  return new, old
end

-- ------------------------------------------------------------------ search ---

local function plain(s) return (s:gsub("^the ", ""):gsub("^[^%w]+", "")) end
-- o: search, style, key, list, favourites, order = "name", "new", "used". Words may come in any order, and the title counts most.
function B.find(songs, o, mine)
  local words, out, score = {}, {}, {}
  for w in (o.search or ""):lower():gmatch("%S+") do words[#words + 1] = w end
  for _, s in ipairs(songs) do
    local m = mine[s.id]
    if (not o.style or s.style == o.style) and (not o.key or s.key == o.key) and (not o.list or s.list == o.list) and (not o.favourites or m and m.favourite) and (o.order ~= "used" or m and (m.last or 0) > 0) then
      local total = 0
      for _, w in ipairs(words) do
        local at = s.low:find(w, 1, true)
        if at then total = total + (at == 1 and 100 or not s.low:sub(at - 1, at - 1):find("%w") and 80 or 50)
        elseif s.hay:find(w, 1, true) then total = total + 25
        else total = nil break end
      end
      if total then out[#out + 1], score[s] = s, total + (#words > 0 and m and m.favourite and 15 or 0) end
    end
  end
  local function by_name(a, b) local x, y = plain(a.low), plain(b.low) if x ~= y then return x < y end return a.music < b.music end
  table.sort(out, function(a, b)
    if #words > 0 and score[a] ~= score[b] then return score[a] > score[b] end
    if o.order == "used" then local x, y = mine[a.id].last, mine[b.id].last if x ~= y then return x > y end end
    if o.order == "new" and a.added ~= b.added then return a.added > b.added end
    return by_name(a, b)
  end)
  return out
end

-- -------------------------------------------------------------- the player ---

local TEMPOS = { -- where the song doesn't say
  { "ballad", 65 }, { "up tempo", 220 }, { "medium up", 170 }, { "medium slow", 100 }, { "slow swing", 85 }, { "slow", 80 }, { "medium swing", 130 }, { "swing", 140 }, { "waltz", 150 }, { "bossa", 135 }, { "samba", 200 }, { "latin", 180 }, { "afro", 120 }, { "calypso", 190 },
  { "funk", 100 }, { "even 16ths", 90 }, { "even 8ths", 130 }, { "rock", 115 }, { "pop", 115 }, { "reggae", 80 }, { "soul", 90 }, { "r&b", 85 }, { "blues", 110 }, { "shuffle", 125 }, { "bluegrass", 220 }, { "country", 120 } }
function B.tempo_of(song)
  if song.tempo and song.tempo >= 30 then return song.tempo end
  local low = song.style:lower()
  for _, t in ipairs(TEMPOS) do if low:find(t[1], 1, true) then return t[2] end end
  return 120
end
-- The key of a song, so many semitones up. Six flats rather than six sharps, unless the song has sharps itself.
function B.moved_key(song, by)
  local key = H.read_scale(song.key)
  if not key then return nil end
  key = { root = (key.root + by) % 12, mask = key.mask }
  if key.root == (key.mask & 0x10 ~= 0 and 6 or 3) and not (by % 12 == 0 and song.key:sub(2, 2) == "#") then key.flats = true end
  return key
end
-- Spelled as the song's key has it
local function scale_text(k, key) return H.spell(k.root, key or k) .. H.scale_name(k):match("^[A-G][#b]?(.*)$") end
-- The song as it will be: what I.play gives, with key = the key after the change, and texts to write
-- o: { by, choruses, scales = "key", "chord" or "none" }
function B.arrange(song, o)
  local played = I.play(I.chart(song.music), { choruses = o.choruses, by = o.by })
  local key = H.read_scale(song.key)
  played.key = key and B.moved_key(song, o.by or 0)
  played.scales = {}
  if o.scales == "key" then
    for _, p in ipairs(H.divide(played.chords, played.key)) do played.scales[#played.scales + 1] = { from = p.from, to = p.to, key = p.key, text = scale_text(p.key, played.key) } end
  elseif o.scales == "chord" then
    local keys = H.divide(played.chords, played.key)
    local at = 1
    for _, c in ipairs(played.chords) do
      while keys[at + 1] and keys[at + 1].from <= c.from + 1e-6 do at = at + 1 end
      local k, last = H.scale_for(c, keys[at] and keys[at].key), played.scales[#played.scales]
      if last and H.notes(last.key) == H.notes(k) then last.to = c.to else played.scales[#played.scales + 1] = { from = c.from, to = c.to, key = k, text = scale_text(k, played.key) } end
    end
  end
  if played.scales[1] then -- a scale lasts through silence, to the end
    played.scales[1].from = 0
    for i, s in ipairs(played.scales) do s.to = played.scales[i + 1] and played.scales[i + 1].from or played.to end
  end
  for _, c in ipairs(played.chords) do c.text = H.chord_name(c, played.key) end
  return played
end
-- Names for its regions: "Intro", "A", and from the second chorus on "A (2)"
function B.section_name(s, played)
  local name = s.name == "" and "Song" or s.name
  return s.chorus > 1 and name .. " (" .. s.chorus .. ")" or name
end

-- ------------------------------------------------------------- the project ---

local r = reaper
if not r then return B end
local COLOURS = { Intro = { 120, 132, 150 }, Verse = { 94, 148, 210 }, Coda = { 150, 110, 190 }, A = { 47, 140, 126 }, B = { 205, 150, 62 }, C = { 94, 128, 205 }, D = { 190, 96, 130 } }
local FOLDER = SONGBOOK_DATA or r.GetResourcePath() .. "/Data/GraymanSongs" -- a test uses its own
B.FOLDER = FOLDER
local function read_file(name) local f = io.open(FOLDER .. "/" .. name, "rb") if not f then return "" end local t = f:read("a") f:close() return t end
local function write_file(name, text) -- whole or not at all
  r.RecursiveCreateDirectory(FOLDER, 0)
  local path = FOLDER .. "/" .. name
  local f = io.open(path .. ".new", "wb")
  if not f then return false end
  local ok = f:write(text)
  f:close()
  if not ok then return false end
  os.remove(path .. ".old") os.rename(path, path .. ".old")
  return os.rename(path .. ".new", path) ~= nil
end
B.read_file, B.write_file = read_file, write_file
function B.load_songs() return B.read_songs(read_file("songs.txt")), B.read_mine(read_file("mine.txt")) end
function B.save_songs(songs) return write_file("songs.txt", B.write_songs(songs)) end
function B.save_mine(mine) return write_file("mine.txt", B.write_mine(mine)) end

-- What was loaded is noted on the Chords track, because undo brings back a track's notes but not a project's.
local function ext(project, name) local t = Song.track(project, "chords") return t and select(2, r.GetSetMediaTrackInfo_String(t, "P_EXT:GraymanBook_" .. name, "", false)) or "" end
local function set_ext(project, name, text) r.GetSetMediaTrackInfo_String(Song.track(project, "chords"), "P_EXT:GraymanBook_" .. name, text, true) end
-- The song that was put in last: { id, from, to, by, choruses }, or nil
function B.placed(project)
  local from, to, by, choruses, id = ext(project, "placed"):match("^(%S+) (%S+) (%S+) (%S+) (.*)$")
  return from and { from = tonumber(from), to = tonumber(to), by = tonumber(by), choruses = tonumber(choruses), id = id } or nil
end
function B.empty(project) return r.CountMediaItems(project) == 0 end
local OURS = "P_EXT:GraymanBook" -- marks the chords and scales of a song, so that the next one takes away only those
local function ours(item) return select(2, r.GetSetMediaItemInfo_String(item, OURS, "", false)) ~= "" end
-- Nothing in the project but a song and its players? Then a new tempo can't put anything out of place.
function B.alone(project)
  for i = 0, r.CountMediaItems(project) - 1 do
    local item = r.GetMediaItem(project, i)
    local lane = select(2, r.GetSetMediaTrackInfo_String(r.GetMediaItem_Track(item), "P_EXT:GraymanSong", "", false)) -- chords and scales keep to their beats
    if lane == "" and select(2, r.GetSetMediaItemInfo_String(item, "P_EXT:GraymanPart", "", false)) == "" then return false end
  end
  return true
end
-- How many chords and scales of the user's own are between two places
function B.in_the_way(project, from, to)
  local n, song = 0, Song.read(project)
  for _, lane in ipairs(Song.LANES) do for _, p in ipairs(song[lane]) do if p.to > from + 1e-6 and p.from < to - 1e-6 and not ours(p.item) then n = n + 1 end end end
  return n
end
local function forget_parts(project, before)
  local song = Song.read(project)
  for _, lane in ipairs(Song.LANES) do for _, p in ipairs(song[lane]) do
    if p.to > before.from + 1e-6 and p.from < before.to - 1e-6 and ours(p.item) then r.DeleteTrackMediaItem(song[lane .. "_track"], p.item) end
  end end
  Song.forget()
end
local function put(project, lane, parts) for _, item in ipairs(Song.put(project, lane, parts)) do r.GetSetMediaItemInfo_String(item, OURS, "1", true) end end
-- The start of the bar at a place
function B.bar_at(project, place) local b = Song.bars(project, place + 1e-4, place + 2e-4)[1] return b and b.from or 0 end

local function region_colour(name) local c = COLOURS[name:match("^%a+")] or { 105, 120, 140 } return r.ColorToNative(c[1], c[2], c[3]) | 0x1000000 end
local function forget_regions(project)
  local mine = {}
  for id in ext(project, "regions"):gmatch("%S+") do mine[id] = true end
  for i = select(2, r.CountProjectMarkers(project)) + select(3, r.CountProjectMarkers(project)) - 1, 0, -1 do
    local ok, guid = r.GetSetProjectInfo_String(project, "MARKER_GUID:" .. i, "", false)
    if ok and mine[guid] then r.DeleteProjectMarkerByIndex(project, i) end
  end
end
local function forget_tempos(project) -- the ones an earlier song made
  local mine = {}
  for at in ext(project, "tempos"):gmatch("%S+") do mine[#mine + 1] = tonumber(at) end
  for i = r.CountTempoTimeSigMarkers(project) - 1, 0, -1 do
    local _, time = r.GetTempoTimeSigMarker(project, i)
    for _, at in ipairs(mine) do if math.abs(time - at) < 1e-4 then r.DeleteTempoTimeSigMarker(project, i) break end end
  end
end
local function set_tempo(project, time, bpm, top, bottom)
  local index = -1
  for i = 0, r.CountTempoTimeSigMarkers(project) - 1 do local _, t = r.GetTempoTimeSigMarker(project, i) if math.abs(t - time) < 1e-5 then index = i end end
  r.SetTempoTimeSigMarker(project, index, time, -1, -1, bpm, top, bottom, false)
end
-- Puts an arranged song in the project, as one undo step. It takes the place of the song put there before.
-- o: { from = a place in quarter notes, tempo = BPM or nil to leave the project's tempo and time signature, regions = true, also = called at the end of it }. Returns the end.
function B.place(project, song, played, o)
  local before = B.placed(project)
  Song.edit(project, "Load " .. song.title, function()
    local from = o.from
    if before then forget_parts(project, before) end
    forget_regions(project)
    local new_tempos = ext(project, "tempos")
    if o.tempo then
      local start = r.TimeMap2_QNToTime(project, from)
      local old_top, old_bottom, old_bpm = r.TimeMap_GetTimeSigAtTime(project, start + 1e-6)
      forget_tempos(project)
      local times, time, top, bottom = {}, start, nil, nil
      for _, b in ipairs(played.bars) do
        if b.top ~= top or b.bottom ~= bottom then
          set_tempo(project, time, o.tempo, b.top, b.bottom)
          times[#times + 1] = ("%.6f"):format(time)
          top, bottom = b.top, b.bottom
        end
        time = time + (b.to - b.from) * 60 / o.tempo
      end
      if from > 1e-6 then set_tempo(project, time, old_bpm, old_top, old_bottom) times[#times + 1] = ("%.6f"):format(time) end
      new_tempos = table.concat(times, " ")
    end
    local function moved(list) local out = {} for i, p in ipairs(list) do out[i] = { from = from + p.from, to = from + p.to, text = p.text } end return out end
    Song.clear(project, "chords", from, from + played.to)
    Song.clear(project, "scales", from, from + played.to)
    put(project, "chords", moved(played.chords))
    if #played.scales > 0 then put(project, "scales", moved(played.scales)) end
    local ids = {}
    if o.regions then
      for _, s in ipairs(played.sections) do
        local index = r.AddProjectMarker2(project, true, r.TimeMap2_QNToTime(project, from + s.from), r.TimeMap2_QNToTime(project, from + s.to), B.section_name(s, played), -1, region_colour(s.name))
        for i = 0, select(2, r.CountProjectMarkers(project)) + select(3, r.CountProjectMarkers(project)) - 1 do
          local _, is_region, _, _, _, number = r.EnumProjectMarkers3(project, i)
          if is_region and number == index then ids[#ids + 1] = select(2, r.GetSetProjectInfo_String(project, "MARKER_GUID:" .. i, "", false)) end
        end
      end
    end
    set_ext(project, "regions", table.concat(ids, " "))
    set_ext(project, "tempos", new_tempos)
    set_ext(project, "placed", ("%.6f %.6f %d %d %s"):format(from, from + played.to, o.by or 0, o.choruses or 1, song.id))
    if o.also then o.also() end
    r.UpdateTimeline()
  end)
  return o.from + played.to
end
return B
end
