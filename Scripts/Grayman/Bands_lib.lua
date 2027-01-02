-- @noindex
-- Bands: which instruments the players of the song library use. A band has one for the chords, one for the bass and one for the drums, and is for some styles or for all others.
-- Load with: local N = dofile(script_dir .. "Bands_lib.lua")(Songbook_lib). The first half is plain Lua.
-- A band: { id, name, styles = { swing = true }, default = true, parts = { chords = { name, volume }, bass, drums } }. A part that isn't there is played by the Basic one.
return function(B)
local N = {}
N.PARTS = { "chords", "bass", "drums" }
N.STYLES = { { "swing", "Swing" }, { "ballad", "Ballad" }, { "waltz", "Waltz" }, { "bossa", "Bossa" }, { "latin", "Latin" }, { "funk", "Funk" }, { "straight", "Pop" } }
local HEAD = "Grayman bands 1"
local KNOWN = { default = true } for _, s in ipairs(N.STYLES) do KNOWN[s[1]] = true end
local function clean(text) return (tostring(text or ""):gsub("%c", " ")) end

function N.basic() return { id = "basic", name = "Basic", styles = {}, parts = {} } end
function N.write(bands)
  local out = { HEAD }
  for _, b in ipairs(bands) do
    local styles, line = { b.default and "default" or nil }, {}
    for _, s in ipairs(N.STYLES) do if b.styles[s[1]] then styles[#styles + 1] = s[1] end end
    line[1], line[2], line[3] = b.id, clean(b.name), table.concat(styles, ",")
    for _, p in ipairs(N.PARTS) do local q = b.parts[p] line[#line + 1] = q and clean(q.name) or "" line[#line + 1] = q and ("%.5f"):format(q.volume) or "" end
    out[#out + 1] = table.concat(line, "\t")
  end
  return table.concat(out, "\n") .. "\n"
end
-- The Basic band is always there, and the first.
function N.read(text)
  local bands = {}
  if text:sub(1, #HEAD) == HEAD then
    for line in text:gmatch("[^\n]+") do
      local v = {}
      for f in (line .. "\t"):gmatch("([^\t]*)\t") do v[#v + 1] = f end
      if #v == 9 and v[1]:find("^%w+$") then
        local b = { id = v[1], name = v[2], styles = {}, parts = {} }
        for s in v[3]:gmatch("%w+") do if s == "default" then b.default = true elseif KNOWN[s] then b.styles[s] = true end end
        for i, p in ipairs(N.PARTS) do local volume = tonumber(v[3 + i * 2]) if volume then b.parts[p] = { name = v[2 + i * 2], volume = volume } end end
        if b.id == "basic" then table.insert(bands, 1, b) else bands[#bands + 1] = b end
      end
    end
  end
  if not bands[1] or bands[1].id ~= "basic" then table.insert(bands, 1, N.basic()) end
  bands[1].name = "Basic"
  return bands
end
function N.find(bands, id) for i, b in ipairs(bands) do if b.id == id then return b, i end end end
-- Who plays a style: the band that has it, or else the one for all others
function N.for_style(bands, style)
  local other
  for _, b in ipairs(bands) do if b.styles[style] then return b end if b.default then other = b end end
  return other or bands[1]
end
-- A style belongs to one band at a time. style may be "default".
function N.assign(bands, band, style, on)
  for _, b in ipairs(bands) do if style == "default" then b.default = nil else b.styles[style] = nil end end
  if on then if style == "default" then band.default = true else band.styles[style] = true end end
end
function N.new_id(bands) local n = 1 while N.find(bands, "band" .. n) do n = n + 1 end return "band" .. n end

-- What is kept of a track: its effects and settings, without its items, automation and identity
function N.strip(chunk)
  local out, skip, depth = {}, nil, 0
  for line in chunk:gmatch("[^\n]+") do
    local open, close = line:find("^%s*<") ~= nil, line:find("^%s*>%s*$") ~= nil
    if open then
      depth = depth + 1
      if not skip and (line:find("^%s*<ITEM") or line:find("^%s*<%u*ENV%u*%d*[%s$]") or line:find("^%s*<%u*ENV%u*%d*$") or line:find("^%s*<PROGRAMENV")) then skip = depth end
    end
    if not skip and not (line:find("^%s*TRACKID ") or line:find("^%s*FXID ") or line:find("^%s*AUXRECV ") or line:find("^%s*HWOUT ") or line:find("^%s*MIDIOUT ")) then out[#out + 1] = line end
    if close then if skip == depth then skip = nil end depth = depth - 1 end
  end
  return (table.concat(out, "\n"):gsub("^<TRACK[^\n]*", "<TRACK")) .. "\n"
end
-- "FILE:Bass;PEAK:-1.5;LUFSI:-14;FILE:..." as a list of { peak, loud }
function N.stats(text)
  local out = {}
  for key, value in text:gmatch("([^:;]+):([^;]*)") do
    if key == "FILE" then out[#out + 1] = {} elseif out[#out] then
      if key == "PEAK" then out[#out].peak = tonumber(value) elseif key == "LUFSI" then out[#out].loud = tonumber(value) end
    end
  end
  return out
end
-- How loud each should be, in LUFS. Together they stay clear of clipping.
N.LOUD = { chords = -23.5, bass = -21, drums = -23 }
function N.change(part, stat, volume) -- a fader's new place, or nil if nothing was heard
  if not stat or not stat.loud or stat.loud < -69 or stat.loud ~= stat.loud then return nil end
  local by = N.LOUD[part] - stat.loud
  if stat.peak then by = math.min(by, -4 - stat.peak) end -- a hard hit counts too
  return math.max(.001, math.min(15.8, volume * 10 ^ (by / 20))) -- +24 dB is as far as it goes
end

-- ------------------------------------------------------------- the project ---

local r = reaper
if not r then return N end
local BAND, EFFECTS = "P_EXT:GraymanPartBand", "P_EXT:GraymanPartEffects"
local BASIC = { chords = { "JS:Grayman/Preview_Instrument", .42 }, bass = { "JS:Grayman/Preview_Instrument", .5 }, drums = { "JS:Grayman/Preview_Drums", 1.45 } }
function N.load() return N.read(B.read_file("bands.txt")) end
function N.save(bands) return B.write_file("bands.txt", N.write(bands)) end
local function file(band, part) return "band-" .. band.id .. "-" .. part .. ".txt" end
local function note(track, key, value) return select(2, r.GetSetMediaTrackInfo_String(track, key, value or "", value ~= nil)) end
local function is_patterns(track, i) return select(2, r.TrackFX_GetNamedConfigParm(track, i, "fx_name")):find("Rhythm Patterns", 1, true) ~= nil end
local function others(track) local out = {} for i = 0, r.TrackFX_GetCount(track) - 1 do if not is_patterns(track, i) then out[#out + 1] = i end end return out end
local function short(name) return (name:gsub("^%u+%d?i?: ", ""):gsub(" %([^()]*%)", ""):gsub("%s+$", "")) end
-- What a track plays through, in words
function N.sound_of(track)
  local i = r.TrackFX_GetInstrument(track)
  if i < 0 or not r.TrackFX_GetEnabled(track, i) or is_patterns(track, i) then
    i = -1
    for _, k in ipairs(others(track)) do if r.TrackFX_GetEnabled(track, k) then i = k break end end
  end
  if i < 0 then return "Nothing" end
  return short(select(2, r.TrackFX_GetFXName(track, i)))
end
-- Has the user changed what the band put there, by adding or removing effects?
function N.changed(track)
  local kept, now = note(track, EFFECTS), {}
  for _, i in ipairs(others(track)) do now[#now + 1] = r.TrackFX_GetFXGUID(track, i) end
  return #now > 0 and table.concat(now, " ") ~= kept
end
function N.band_of(track) return note(track, BAND) end
local function remember(track, band)
  local now = {}
  for _, i in ipairs(others(track)) do now[#now + 1] = r.TrackFX_GetFXGUID(track, i) r.TrackFX_Show(track, i, 2) end
  note(track, EFFECTS, table.concat(now, " ")) note(track, BAND, band.id)
end
-- Gives a player the sounds of a band, inside an undo block. Without force, sounds that the user put there stay. Returns false then, or true and a problem if there is one.
function N.give(project, track, part, band, force)
  if not force then
    if N.changed(track) then return false end
    if note(track, BAND) == band.id then return true end
  end
  local old = others(track)
  for i = #old, 1, -1 do r.TrackFX_Delete(track, old[i]) end
  local q, problem = band.parts[part], nil
  local chunk = q and B.read_file(file(band, part)) or ""
  if chunk ~= "" then
    local at = r.CountTracks(project)
    r.InsertTrackInProject(project, at, 0)
    local from = r.GetTrack(project, at)
    r.SetTrackStateChunk(from, (chunk:gsub("^<TRACK", "<TRACK " .. r.GetTrackGUID(from))), false)
    from = r.GetTrack(project, at)
    for i = r.TrackFX_GetCount(from) - 1, 0, -1 do if is_patterns(from, i) then r.TrackFX_Delete(from, i) end end
    r.SetMediaTrackInfo_Value(track, "I_NCHAN", r.GetMediaTrackInfo_Value(from, "I_NCHAN"))
    while r.TrackFX_GetCount(from) > 0 do
      local left = r.TrackFX_GetCount(from)
      r.TrackFX_CopyToTrack(from, 0, track, r.TrackFX_GetCount(track), true)
      if r.TrackFX_GetCount(from) >= left then break end
    end
    r.DeleteTrack(from)
  end
  if #others(track) == 0 then
    if q then problem = q.name .. " couldn't be loaded, so the Basic sound plays instead" q = nil end
    local i = r.TrackFX_AddByName(track, BASIC[part][1], false, -1000 - r.TrackFX_GetCount(track))
    if i < 0 then i = r.TrackFX_AddByName(track, "ReaSynth", false, -1000 - r.TrackFX_GetCount(track)) elseif part == "bass" then r.TrackFX_SetParam(track, i, 0, 1) end
  end
  r.SetMediaTrackInfo_Value(track, "D_VOL", q and q.volume or BASIC[part][2])
  remember(track, band)
  return true, problem
end
-- Saves what the players in the project play through. Returns how many parts there were.
function N.take(project, band, tracks)
  local n = 0
  for _, part in ipairs(N.PARTS) do
    local track = tracks[part]
    if track and #others(track) > 0 then
      local ok, chunk = r.GetTrackStateChunk(track, "", false)
      if ok and B.write_file(file(band, part), N.strip(chunk)) then
        band.parts[part] = { name = N.sound_of(track), volume = r.GetMediaTrackInfo_Value(track, "D_VOL") }
        remember(track, band)
        n = n + 1
      end
    end
  end
  return n
end
function N.remove(bands, band)
  local _, i = N.find(bands, band.id)
  if i and band.id ~= "basic" then
    table.remove(bands, i)
    for _, part in ipairs(N.PARTS) do os.remove(B.FOLDER .. "/" .. file(band, part)) os.remove(B.FOLDER .. "/" .. file(band, part) .. ".old") end
  end
end
-- Measures the players over some of the song, by rendering it without a file, and sets their faders. Returns how many it heard.
function N.balance(project, tracks, from, to)
  local parts, chosen = {}, {}
  for i = 0, r.CountSelectedTracks2(project, true) - 1 do chosen[#chosen + 1] = r.GetSelectedTrack2(project, i, true) end
  for i = 0, r.CountTracks(project) - 1 do
    local t = r.GetTrack(project, i)
    for _, part in ipairs(N.PARTS) do if tracks[part] == t and r.GetMediaTrackInfo_Value(t, "B_MUTE") == 0 then parts[#parts + 1] = { part, t } end end
  end
  if #parts == 0 then return 0 end
  local a, b = r.GetSet_LoopTimeRange2(project, false, false, 0, 0, false)
  r.PreventUIRefresh(1)
  r.SetMediaTrackInfo_Value(r.GetMasterTrack(project), "I_SELECTED", 0)
  for i = 0, r.CountTracks(project) - 1 do r.SetTrackSelected(r.GetTrack(project, i), false) end
  for _, p in ipairs(parts) do r.SetTrackSelected(p[2], true) end
  r.GetSet_LoopTimeRange2(project, true, false, r.TimeMap2_QNToTime(project, from), r.TimeMap2_QNToTime(project, to), false)
  local _, text = r.GetSetProjectInfo_String(project, "RENDER_STATS", "42439", false)
  local stats, heard = N.stats(text or ""), 0
  for i, p in ipairs(parts) do
    local volume = N.change(p[1], stats[i], r.GetMediaTrackInfo_Value(p[2], "D_VOL"))
    if volume then r.SetMediaTrackInfo_Value(p[2], "D_VOL", volume) heard = heard + 1 end
  end
  r.GetSet_LoopTimeRange2(project, true, false, a, b, false)
  for i = 0, r.CountTracks(project) - 1 do r.SetTrackSelected(r.GetTrack(project, i), false) end
  for _, t in ipairs(chosen) do r.SetMediaTrackInfo_Value(t, "I_SELECTED", 1) end
  r.PreventUIRefresh(-1)
  return heard
end
-- A limiter at the end of the master, if there is none. It does nothing until something is too loud.
function N.limit(project)
  local master = r.GetMasterTrack(project)
  for i = 0, r.TrackFX_GetCount(master) - 1 do
    if (select(2, r.TrackFX_GetNamedConfigParm(master, i, "fx_name")) .. select(2, r.TrackFX_GetFXName(master, i))):lower():find("limit") then return true end
  end
  local i = r.TrackFX_AddByName(master, "ReaLimit", false, -1000 - r.TrackFX_GetCount(master))
  if i < 0 then return false end
  for k = 0, r.TrackFX_GetNumParams(master, i) - 1 do
    if select(2, r.TrackFX_GetParamName(master, i, k)):lower():find("ceiling") then
      local low, high = 0, 1 -- the value that reads -1 dB
      for _ = 1, 24 do local mid = (low + high) / 2 r.TrackFX_SetParamNormalized(master, i, k, mid) local v = tonumber((select(2, r.TrackFX_GetFormattedParamValue(master, i, k)):match("%-?[%d%.]+"))) or -99 if v < -1 then low = mid else high = mid end end
      break
    end
  end
  r.TrackFX_Show(master, i, 2)
  return true
end
return N
end
