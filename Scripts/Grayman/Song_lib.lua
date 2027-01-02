-- @noindex
-- The song's chords and scales, as items on two tracks. An item's text is the chord or the scale.
-- Note FX, Chord Pads and Rhythm Patterns read the same tracks (compiled/Shared/ProjectSong.cpp).
-- Load with: local Song = dofile(script_dir .. "Song_lib.lua"). Places are in quarter notes from the start of the project.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local H = dofile(dir .. "Harmony_lib.lua")
local S = { H = H, LANES = { "chords", "scales" } }
local MARK, NAMES, COLOURS = "P_EXT:GraymanSong", { chords = "Chords", scales = "Scales" }, { chords = { 47, 122, 110 }, scales = { 62, 97, 143 } }
local floor, max, min = math.floor, math.max, math.min

local function beat(project, time) return floor(r.TimeMap2_timeToQN(project, time) * 1e6 + .5) / 1e6 end
function S.cursor(project) return beat(project, r.GetCursorPositionEx(project)) end
function S.track(project, lane) -- by its mark, so it can be renamed
  for i = 0, r.CountTracks(project) - 1 do
    local t = r.GetTrack(project, i)
    if select(2, r.GetSetMediaTrackInfo_String(t, MARK, "", false)) == lane then return t end
  end
end
-- The name is the first line. Whatever is written under it stays.
function S.set_text(item, text)
  local below = select(2, r.GetSetMediaItemInfo_String(item, "P_NOTES", "", false)):match("[\r\n].*") or ""
  r.GetSetMediaItemInfo_String(item, "P_NOTES", text .. below, true)
end
local function text_of(item) return (select(2, r.GetSetMediaItemInfo_String(item, "P_NOTES", "", false)):match("^%s*([^\r\n]*)"):gsub("%s+$", "")) end
local function part_of(project, lane, item)
  local at = r.GetMediaItemInfo_Value(item, "D_POSITION")
  local p = { item = item, lane = lane, from = beat(project, at), to = beat(project, at + r.GetMediaItemInfo_Value(item, "D_LENGTH")), text = text_of(item), muted = r.GetMediaItemInfo_Value(item, "B_MUTE") > 0 }
  if lane == "scales" then p.key = H.read_scale(p.text) p.good = p.key ~= nil
  else
    local c = H.read_chord(p.text)
    p.good = c ~= nil
    if c then p.root, p.name, p.mask, p.bass = c.root, c.name, c.mask, c.bass end
  end
  return p
end
-- { chords = parts, scales = parts, changed = a number that goes up }. A part is { item, lane, from, to, text, good, muted }, and { key } or { root, name, mask, bass }.
local seen = {}
function S.read(project)
  project = project ~= 0 and project or r.EnumProjects(-1)
  local count = r.GetProjectStateChangeCount(project)
  if seen.project == project and seen.count == count then return seen.song end
  local song = { changed = (seen.song and seen.song.changed or 0) + 1 }
  for _, lane in ipairs(S.LANES) do
    local list, track = {}, S.track(project, lane)
    if track then for i = 0, r.CountTrackMediaItems(track) - 1 do list[#list + 1] = part_of(project, lane, r.GetTrackMediaItem(track, i)) end end
    table.sort(list, function(a, b) return a.from < b.from end)
    song[lane], song[lane .. "_track"] = list, track
    song[lane .. "_off"] = track and r.GetMediaTrackInfo_Value(track, "B_MUTE") > 0
  end
  seen = { project = project, count = count, song = song }
  return song
end
function S.forget() seen = {} end
function S.at(list, place) -- the part that counts there
  local found
  for _, p in ipairs(list) do if p.from <= place + 1e-6 then if p.good and not p.muted then found = p end else break end end
  return found and place + 1e-6 < found.to and found or nil
end

local function make_track(project, lane)
  local index = 0
  local chords = lane == "scales" and S.track(project, "chords")
  if chords then index = floor(r.GetMediaTrackInfo_Value(chords, "IP_TRACKNUMBER")) end -- the scales go below the chords, at the top of the project
  r.InsertTrackInProject(project, index, 0)
  local t = r.GetTrack(project, index)
  r.GetSetMediaTrackInfo_String(t, "P_NAME", NAMES[lane], true)
  r.GetSetMediaTrackInfo_String(t, MARK, lane, true)
  r.SetMediaTrackInfo_Value(t, "I_CUSTOMCOLOR", r.ColorToNative(table.unpack(COLOURS[lane])) | 0x1000000)
  r.SetMediaTrackInfo_Value(t, "I_HEIGHTOVERRIDE", 34)
  r.SetMediaTrackInfo_Value(t, "B_SHOWINMIXER", 0)
  r.SetMediaTrackInfo_Value(t, "B_MAINSEND", 0)
  r.SetMediaTrackInfo_Value(t, "C_BEATATTACHMODE", 1) -- its items stay on their beats when the tempo changes
  r.TrackList_AdjustWindows(false)
  return t
end
-- Everything that writes goes through here, as one undo step.
function S.edit(project, what, change)
  r.Undo_BeginBlock2(project)
  r.PreventUIRefresh(1)
  local ok, problem = pcall(change)
  r.PreventUIRefresh(-1)
  r.UpdateArrange()
  r.Undo_EndBlock2(project, what, -1)
  seen = {}
  if not ok then error(problem, 0) end
end
local function set_place(project, item, from, to)
  local a, b = r.TimeMap2_QNToTime(project, from), r.TimeMap2_QNToTime(project, to)
  r.SetMediaItemInfo_Value(item, "D_POSITION", a) r.SetMediaItemInfo_Value(item, "D_LENGTH", b - a)
end
local function make_item(project, track, from, to, text)
  local item = r.AddMediaItemToTrack(track)
  set_place(project, item, from, to)
  r.GetSetMediaItemInfo_String(item, "P_NOTES", text, true)
  return item
end
-- Makes room between two places. What is only partly in the way is cut back, and what reaches past both sides is split in two.
local function clear(project, lane, from, to, but)
  local track = S.track(project, lane)
  if not track then return end
  for i = r.CountTrackMediaItems(track) - 1, 0, -1 do
    local item = r.GetTrackMediaItem(track, i)
    if item ~= but then
      local p = part_of(project, lane, item)
      if p.to > from + 1e-6 and p.from < to - 1e-6 then
        local before, after = p.from < from - 1e-6, p.to > to + 1e-6
        if before then
          set_place(project, item, p.from, from)
          if after then
            local rest = make_item(project, track, to, p.to, p.text)
            r.GetSetMediaItemInfo_String(rest, "P_EXT:GraymanBook", select(2, r.GetSetMediaItemInfo_String(item, "P_EXT:GraymanBook", "", false)), true) -- still the song library's
          end
        elseif after then set_place(project, item, to, p.to)
        else r.DeleteTrackMediaItem(track, item) end
      end
    end
  end
end
S.clear = clear -- inside S.edit
-- Inside S.edit. parts: { { from, to, text } }. They take the place of what was there.
function S.put(project, lane, parts)
  local items = {}
  local track = S.track(project, lane) or make_track(project, lane)
  for _, p in ipairs(parts) do
    clear(project, lane, p.from, p.to)
    items[#items + 1] = make_item(project, track, p.from, p.to, p.text)
  end
  return items
end
function S.add(project, lane, parts, what)
  local items
  S.edit(project, what, function() items = S.put(project, lane, parts) end)
  return items
end
function S.move(project, part, from, to, what)
  S.edit(project, what or "Move " .. part.text, function() clear(project, part.lane, from, to, part.item) set_place(project, part.item, from, to) end)
end
function S.rename(project, part, text, what)
  if text == part.text then return end
  S.edit(project, what or "Change to " .. text, function() S.set_text(part.item, text) end)
end
function S.remove(project, parts)
  S.edit(project, #parts == 1 and "Remove " .. parts[1].text or "Remove " .. #parts .. " parts", function() for _, p in ipairs(parts) do r.DeleteTrackMediaItem(r.GetMediaItemTrack(p.item), p.item) end end)
end
function S.shown(project) -- nil without tracks
  local any
  for _, lane in ipairs(S.LANES) do local t = S.track(project, lane) if t then any = any or r.GetMediaTrackInfo_Value(t, "B_SHOWINTCP") > 0 end end
  return any
end
function S.show(project, shown)
  S.edit(project, shown and "Show the Chords and Scales tracks" or "Hide the Chords and Scales tracks", function()
    for _, lane in ipairs(S.LANES) do local t = S.track(project, lane) if t then r.SetMediaTrackInfo_Value(t, "B_SHOWINTCP", shown and 1 or 0) end end
    r.TrackList_AdjustWindows(false)
  end)
end

-- ------------------------------------------------------------- from items ---

-- The bars from one place to another: { { from, to, top, bottom, number } }
function S.bars(project, from, to)
  local out = {}
  local measure, start, stop = r.TimeMap_QNToMeasures(project, max(0, from) + 1e-6)
  while start < to - 1e-6 and #out < 5000 do
    local _, _, _, top, bottom = r.TimeMap_GetMeasureInfo(project, measure - 1)
    out[#out + 1] = { from = start, to = stop, top = top, bottom = bottom, number = measure }
    local last = stop
    measure, start, stop = r.TimeMap_QNToMeasures(project, stop + 1e-6)
    if stop <= last then break end
  end
  return out
end
-- The project's regions, in quarter notes: { from, to, name, colour }
function S.regions(project)
  local list, i = {}, 0
  while true do
    local next_one, region, from, to, name, number, native = r.EnumProjectMarkers3(project, i)
    if next_one == 0 then break end
    if region then
      local colour
      if native ~= 0 then local red, green, blue = r.ColorFromNative(native & 0xffffff) colour = red << 24 | green << 16 | blue << 8 | 0xff end
      list[#list + 1] = { from = beat(project, from), to = beat(project, to), name = name ~= "" and name or "Region " .. number, colour = colour }
    end
    i = next_one
  end
  table.sort(list, function(a, b) if a.from ~= b.from then return a.from < b.from end return a.to > b.to end)
  return list
end
-- The chords that the selected MIDI items play. M is MIDI_lib. Returns parts, or nil and why.
function S.chords_in_items(project, M)
  local notes, first, last = {}, math.huge, 0
  local items, drums = 0, 0
  for i = 0, r.CountSelectedMediaItems(project) - 1 do
    local item = r.GetSelectedMediaItem(project, i)
    local take = r.GetActiveTake(item)
    if take and r.TakeIsMIDI(take) then
      items = items + 1
      local at = r.GetMediaItemInfo_Value(item, "D_POSITION")
      local from, to = r.TimeMap2_timeToQN(project, at), r.TimeMap2_timeToQN(project, at + r.GetMediaItemInfo_Value(item, "D_LENGTH"))
      local length, beats = r.GetMediaSourceLength(r.GetMediaItemTake_Source(take))
      length = beats and length / r.GetMediaItemTakeInfo_Value(take, "D_PLAYRATE") or 0
      local passes = r.GetMediaItemInfo_Value(item, "B_LOOPSRC") == 1 and length > 0 and math.ceil((to - from) / length) or 0
      local shift = floor(r.GetMediaItemTakeInfo_Value(take, "D_PITCH") + .5)
      local _, count = r.MIDI_CountEvts(take)
      for n = 0, count - 1 do
        local _, _, muted, a, b, channel, pitch = r.MIDI_GetNote(take, n)
        if channel == 9 then drums = drums + 1
        elseif not muted then
          local x, y = r.MIDI_GetProjQNFromPPQPos(take, a), r.MIDI_GetProjQNFromPPQPos(take, b)
          for k = -1, passes do
            local s, e = max(x + k * length, from), min(y + k * length, to)
            if e - s > .01 then notes[#notes + 1] = { at = s, len = e - s, pitch = max(0, min(127, pitch + shift)) } first, last = min(first, s), max(last, e) end
            if length == 0 then break end
          end
        end
      end
    end
  end
  if items == 0 then return nil, "Select the MIDI items that play the chords first" end
  if #notes == 0 then return nil, drums > 0 and "Those are drums, which have no chords" or "There are no notes in the selected items" end
  -- Bars of one length at a time, since a change of time signature moves the grid
  local bars, found, i = S.bars(project, first + .05, last - .05), {}, 1
  while i <= #bars do
    local j, length = i, bars[i].to - bars[i].from
    while j < #bars and math.abs(bars[j + 1].to - bars[j + 1].from - length) < 1e-6 do j = j + 1 end
    local from, to, here = bars[i].from, bars[j].to, {}
    for _, n in ipairs(notes) do
      local s, e = max(n.at, from), min(n.at + n.len, to)
      if e - s > .01 then here[#here + 1] = { at = s - from, len = e - s, pitch = n.pitch } end
    end
    for _, c in ipairs(M.chords(here, length)) do
      local before = found[#found]
      if before then before.to = min(before.to, from + c.at) end
      found[#found + 1] = { from = from + c.at, to = to, chord = H.chord(c.root, c.name, c.bass) }
    end
    i = j + 1
  end
  if #found == 0 then return nil, "Those notes don't make chords. A bass line or a melody alone isn't enough." end
  return found
end
return S
