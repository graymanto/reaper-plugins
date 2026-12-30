-- @noindex
-- Between the MIDI library and the project: playing a part through a track, putting it in, and taking it out of the project.
-- Load with: local P = dofile(script_dir .. "MIDI_place.lua")(MIDI_lib, folder for preview files)
local r = reaper
return function(M, folder)
local P = {}
local max, min = math.max, math.min

function P.guid(track) return r.GetTrackGUID(track) end
function P.find(guid) for i = 0, r.CountTracks(0) - 1 do local t = r.GetTrack(0, i) if r.GetTrackGUID(t) == guid then return t end end end
function P.has_instrument(track) return track and r.TrackFX_GetInstrument(track) >= 0 end

-- ----------------------------------------------------------- preview tracks ---
-- Used when no track of the project's own is chosen to listen through. They are ordinary tracks, there only while the window is open.

local MARK = "P_EXT:GraymanPreview"
local ROLES = { parts = "MIDI preview", drums = "MIDI preview drums" }
function P.preview_track(role)
  for i = r.CountTracks(0) - 1, 0, -1 do
    local t = r.GetTrack(0, i)
    if select(2, r.GetSetMediaTrackInfo_String(t, MARK, "", false)) == role then return t end
  end
end
local function kept(role) return folder .. "/instrument-" .. role .. ".txt" end
local function read(path) local f = io.open(path, "rb") if not f then return nil end local text = f:read("a") f:close() return text end
local function no_windows(track) -- REAPER may be set to open one for each new effect
  for i = 0, r.TrackFX_GetCount(track) - 1 do r.TrackFX_Show(track, i, 2) end
  if r.TrackFX_GetChainVisible(track) >= 0 then r.TrackFX_Show(track, 0, 0) end
end
-- What a new preview track plays through: name = as TrackFX_AddByName or a saved chain takes it
function P.set_instrument(role, name)
  r.Undo_BeginBlock2(0)
  local track = P.preview_track(role)
  if track then for i = r.TrackFX_GetCount(track) - 1, 0, -1 do r.TrackFX_Delete(track, i) end
  else os.remove(kept(role)) track = P.add_preview(role, true) end
  local before = r.TrackFX_GetCount(track)
  r.TrackFX_AddByName(track, name, false, -1000)
  local ok = r.TrackFX_GetCount(track) > before
  no_windows(track)
  r.Undo_EndBlock2(0, "Choose the MIDI preview instrument", -1)
  P.keep(role)
  return ok
end
function P.keep(role) -- remembers its effects and their settings for next time
  local track = P.preview_track(role)
  local ok, chunk = false, nil
  if track then ok, chunk = r.GetTrackStateChunk(track, "", false) end
  if not ok then return end
  local f = io.open(kept(role), "wb")
  if f then f:write(chunk) f:close() end
end
function P.add_preview(role, bare)
  local selected = {}
  for i = 0, r.CountSelectedTracks(0) - 1 do selected[#selected + 1] = r.GetSelectedTrack(0, i) end
  r.Undo_BeginBlock2(0) r.PreventUIRefresh(1)
  local at = r.CountTracks(0)
  if at > 0 then -- outside any folder that is still open at the end
    local depth = 0
    for i = 0, at - 1 do depth = depth + r.GetMediaTrackInfo_Value(r.GetTrack(0, i), "I_FOLDERDEPTH") end
    if depth > 0 then local last = r.GetTrack(0, at - 1) r.SetMediaTrackInfo_Value(last, "I_FOLDERDEPTH", r.GetMediaTrackInfo_Value(last, "I_FOLDERDEPTH") - depth) end
  end
  r.InsertTrackAtIndex(at, false)
  local track = r.GetTrack(0, at)
  local chunk = not bare and read(kept(role))
  if chunk then
    chunk = chunk:gsub("\nTRACKID [^\n]*", ""):gsub("^<TRACK [^\n]*", "<TRACK " .. P.guid(track))
    r.SetTrackStateChunk(track, chunk, false)
  end
  if not bare and r.TrackFX_GetCount(track) == 0 then
    r.TrackFX_AddByName(track, role == "drums" and "JS:Grayman/Preview_Drums" or "ReaSynth", false, -1000)
    if role == "parts" then r.TrackFX_SetParamNormalized(track, 0, 0, .35) end
  end
  r.GetSetMediaTrackInfo_String(track, "P_NAME", ROLES[role], true)
  r.GetSetMediaTrackInfo_String(track, MARK, role, true)
  r.SetMediaTrackInfo_Value(track, "I_FOLDERDEPTH", 0)
  r.SetTrackSelected(track, false)
  no_windows(track)
  for _, t in ipairs(selected) do r.SetTrackSelected(t, true) end
  r.PreventUIRefresh(-1)
  r.Undo_EndBlock2(0, "Add a MIDI preview track", -1)
  return track
end
-- Takes the preview tracks away, unless something has been put on them.
function P.remove_previews()
  local list = {}
  for role in pairs(ROLES) do
    P.keep(role)
    local track = P.preview_track(role)
    if track and r.CountTrackMediaItems(track) == 0 then list[#list + 1] = track end
  end
  if #list == 0 then return end
  r.Undo_BeginBlock2(0)
  for _, t in ipairs(list) do r.DeleteTrack(t) end
  r.Undo_EndBlock2(0, "Remove the MIDI preview tracks", -1)
end

-- ----------------------------------------------------------------- playing ---

P.can_play = r.CF_CreatePreview ~= nil
local now, count = nil, 0
function P.stop()
  if not now then return end
  for _, p in ipairs(now.list) do r.CF_Preview_Stop(p.preview) end
  for _, p in ipairs(now.list) do r.PCM_Source_Destroy(p.source) end
  now = nil
end
-- song: as M.shaped() gives it. tracks: { parts = track, drums = track }. o: loop, tempo (its own tempo, or nil for the project's)
function P.play(song, tracks, o)
  P.stop()
  if r.Audio_IsRunning() == 0 then r.Audio_Init() end -- REAPER may close the sound card while nothing plays
  local list, running = {}, r.GetPlayState() & 1 == 1
  for _, role in ipairs { "parts", "drums" } do
    local parts = {}
    for _, p in ipairs(song.parts) do if (p.kind == "drums") == (role == "drums") then parts[#parts + 1] = p end end
    if #parts > 0 and tracks[role] then
      count = count % 8 + 1
      local path = ("%s/preview-%d.mid"):format(folder, count)
      local f = io.open(path, "wb")
      if f then
        f:write(M.write { parts = parts, length = song.length, sig = song.sig }) f:close()
        local source = r.PCM_Source_CreateFromFileEx(path, true)
        local preview = source and r.CF_CreatePreview(source)
        if preview then
          r.CF_Preview_SetOutputTrack(preview, 0, tracks[role])
          r.CF_Preview_SetValue(preview, "B_LOOP", o.loop and 1 or 0)
          if running then r.CF_Preview_SetValue(preview, "D_MEASUREALIGN", 1) end
          if o.tempo and not running then r.CF_Preview_SetValue(preview, "D_PLAYRATE", o.tempo / r.Master_GetTempo()) end
          list[#list + 1] = { preview = preview, source = source }
        end
      end
    end
  end
  for _, p in ipairs(list) do r.CF_Preview_Play(p.preview) end
  now = #list > 0 and { list = list, length = song.length, since = r.time_precise(), tempo = r.Master_GetTempo(), running = running } or nil
  return now ~= nil
end
-- Where it is, in beats, or nil once it has stopped
function P.position()
  if not now then return nil end
  local ok, at = r.CF_Preview_GetValue(now.list[1].preview, "D_POSITION")
  local _, length = r.CF_Preview_GetValue(now.list[1].preview, "D_LENGTH")
  if not ok then P.stop() return nil end
  return length > 0 and at / length * now.length or 0
end

function P.seek(beat)
  if not now or now.running then return end
  for _, p in ipairs(now.list) do
    local _, length = r.CF_Preview_GetValue(p.preview, "D_LENGTH")
    r.CF_Preview_SetValue(p.preview, "D_POSITION", beat / now.length * length)
  end
end

-- ------------------------------------------------------- into the project ---

-- Puts a song at a place in beats. place: { track = track or nil for new ones, at = beats }. o: name, spread (each part on its own track), instrument = { parts, drums } tracks to copy the effects of
function P.insert(song, place, o)
  r.Undo_BeginBlock2(0) r.PreventUIRefresh(1)
  local made, track = {}, place.track
  local index = track and math.floor(r.GetMediaTrackInfo_Value(track, "IP_TRACKNUMBER")) or nil
  if not index then -- in front of the preview tracks
    index = r.CountTracks(0)
    while index > 0 and select(2, r.GetSetMediaTrackInfo_String(r.GetTrack(0, index - 1), MARK, "", false)) ~= "" do index = index - 1 end
  end
  local groups = {}
  if o.spread and #song.parts > 1 then for i, p in ipairs(song.parts) do groups[i] = { p } end else groups[1] = song.parts end
  r.SelectAllMediaItems(0, false)
  for i, parts in ipairs(groups) do
    if i > 1 or not track then
      r.InsertTrackAtIndex(index, true)
      track = r.GetTrack(0, index)
      index = index + 1
      r.GetSetMediaTrackInfo_String(track, "P_NAME", #groups > 1 and parts[1].name ~= "" and parts[1].name or o.name, true)
      local from = o.instrument and o.instrument[parts[1].kind == "drums" and "drums" or "parts"]
      if from then for k = 0, r.TrackFX_GetCount(from) - 1 do r.TrackFX_CopyToTrack(from, k, track, k, false) end end
    end
    local item = r.CreateNewMIDIItemInProj(track, place.at, place.at + song.length, true)
    local take = r.GetActiveTake(item)
    local function ppq(beat) return math.floor(r.MIDI_GetPPQPosFromProjQN(take, place.at + beat) + .5) end
    for _, p in ipairs(parts) do
      for _, n in ipairs(p.notes) do
        if n.at < song.length then r.MIDI_InsertNote(take, false, false, ppq(n.at), max(ppq(n.at) + 1, ppq(min(song.length, n.at + n.len))), n.channel or 0, n.pitch, n.velocity, true) end
      end
      for _, e in ipairs(p.others or {}) do
        if e.at < song.length and e.bytes:byte(1) & 0xf0 ~= 0xc0 then r.MIDI_InsertEvt(take, false, false, ppq(e.at), e.bytes) end -- its program numbers would change the user's instrument
      end
    end
    r.MIDI_Sort(take)
    r.GetSetMediaItemTakeInfo_String(take, "P_NAME", o.name, true)
    r.SetMediaItemSelected(item, true)
    made[#made + 1] = item
  end
  r.PreventUIRefresh(-1)
  r.TrackList_AdjustWindows(false) r.UpdateArrange()
  r.Undo_EndBlock2(0, "Insert " .. o.name, -1)
  return made
end
-- The start of the bar the edit cursor is in or at
function P.cursor()
  local beat = r.TimeMap2_timeToQN(0, r.GetCursorPositionEx(0))
  local _, start = r.TimeMap_QNToMeasures(0, beat + .001)
  return start
end
-- What is under the mouse in the arrange view: { track or nil, at in beats }, or nil if it isn't over the arrange view
local arrange
local function over_empty(x, y) -- REAPER has no name for the part of the arrange view below the tracks
  if not r.BR_Win32_WindowFromPoint then return false end
  arrange = arrange or r.BR_Win32_FindWindowEx(r.BR_Win32_HwndToString(r.GetMainHwnd()), "0", "REAPERTrackListWindow", "", true, false)
  return arrange ~= nil and r.BR_Win32_WindowFromPoint(x, y) == arrange
end
function P.under(x, y)
  local track, what = r.GetThingFromPoint(x, y)
  if what == "" and over_empty(x, y) then what = "arrange" end
  if not what or not (what:find("arrange", 1, true) or what:find("^tcp")) then return nil end
  if track and select(2, r.GetSetMediaTrackInfo_String(track, MARK, "", false)) ~= "" then track = nil end
  if what:find("^tcp") then return track and { track = track, at = P.cursor() } end
  local time = r.GetSet_ArrangeView2(0, false, x, x + 1)
  if r.GetToggleCommandState(1157) == 1 then time = r.SnapToGrid(0, max(0, time)) end
  return { track = track, at = r.TimeMap2_timeToQN(0, max(0, time)) }
end

-- ------------------------------------------------------ out of the project ---

-- The notes of an item as they sound, in beats of the project, with the times it loops
local function read_item(item, take, only_selected, part)
  local from = r.GetMediaItemInfo_Value(item, "D_POSITION")
  local to = from + r.GetMediaItemInfo_Value(item, "D_LENGTH")
  local first, last = r.TimeMap2_timeToQN(0, from), r.TimeMap2_timeToQN(0, to)
  local length, beats = r.GetMediaSourceLength(r.GetMediaItemTake_Source(take))
  length = beats and length / r.GetMediaItemTakeInfo_Value(take, "D_PLAYRATE") or 0
  local shift = r.GetMediaItemTakeInfo_Value(take, "D_PITCH")
  local passes = r.GetMediaItemInfo_Value(item, "B_LOOPSRC") == 1 and length > 0 and math.ceil((last - first) / length) or 0
  local _, notes, events = r.MIDI_CountEvts(take)
  local function each(visit) for k = -1, passes do visit(k * length) end end
  if length == 0 or only_selected then each = function(visit) visit(0) end end
  for i = 0, notes - 1 do
    local _, selected, muted, a, b, channel, pitch, velocity = r.MIDI_GetNote(take, i)
    if not muted and (selected or not only_selected) then
      local at, off = r.MIDI_GetProjQNFromPPQPos(take, a), r.MIDI_GetProjQNFromPPQPos(take, b)
      each(function(by)
        local x, y = max(at + by, only_selected and -1e9 or first), min(off + by, only_selected and 1e9 or last)
        if at + by >= x - 1e-6 and y - x > .004 then part.notes[#part.notes + 1] = { at = x, len = y - x, pitch = max(0, min(127, math.floor(pitch + shift + .5))), velocity = velocity, channel = channel } end
      end)
    end
  end
  for i = 0, events - 1 do
    local _, selected, muted, at, kind, channel, one, two = r.MIDI_GetCC(take, i)
    if not muted and (selected or not only_selected) then
      local beat = r.MIDI_GetProjQNFromPPQPos(take, at)
      each(function(by)
        if beat + by >= first - 1e-6 and beat + by < last then part.others[#part.others + 1] = { at = beat + by, bytes = (kind == 0xc0 or kind == 0xd0) and string.char(kind | channel, one) or string.char(kind | channel, one, two) } end
      end)
    end
  end
end
-- What the user has selected, as a song: notes in the MIDI editor if some are, or else MIDI items. Returns the song, a name for it and what it is, or nil and why.
function P.selected(key)
  local parts, order, from, name, what = {}, {}, math.huge, nil, nil
  local editor = r.MIDIEditor_GetActive()
  local take = editor and r.MIDIEditor_GetTake(editor)
  if take and r.ValidatePtr2(0, take, "MediaItem_Take*") and r.MIDI_EnumSelNotes(take, -1) >= 0 then
    local part = { name = "", notes = {}, others = {} }
    read_item(r.GetMediaItemTake_Item(take), take, true, part)
    order[1], name = part, r.GetTakeName(take)
    what = #part.notes == 1 and "1 note from the MIDI editor" or #part.notes .. " notes from the MIDI editor"
  else
    local items = 0
    for i = 0, r.CountSelectedMediaItems(0) - 1 do
      local item = r.GetSelectedMediaItem(0, i)
      take = r.GetActiveTake(item)
      if take and r.TakeIsMIDI(take) then
        local track = r.GetMediaItem_Track(item)
        if not parts[track] then parts[track] = { name = select(2, r.GetSetMediaTrackInfo_String(track, "P_NAME", "", false)), notes = {}, others = {} } order[#order + 1] = parts[track] end
        read_item(item, take, false, parts[track])
        from = min(from, r.TimeMap2_timeToQN(0, r.GetMediaItemInfo_Value(item, "D_POSITION")))
        name, items = name or r.GetTakeName(take), items + 1
      end
    end
    what = items == 1 and "1 MIDI item" or items .. " MIDI items"
  end
  local song = { parts = {} }
  for _, p in ipairs(order) do if #p.notes > 0 then song.parts[#song.parts + 1] = p for _, n in ipairs(p.notes) do from = min(from, n.at) end end end
  if #song.parts == 0 then return nil, "Select a MIDI item, or some notes in the MIDI editor" end
  local _, start = r.TimeMap_QNToMeasures(0, from + .01) -- from the start of its bar
  local time = r.TimeMap2_QNToTime(0, start)
  local top, bottom, tempo = r.TimeMap_GetTimeSigAtTime(0, time)
  for _, p in ipairs(song.parts) do
    for _, n in ipairs(p.notes) do n.at = max(0, n.at - start) end
    for _, e in ipairs(p.others) do e.at = max(0, e.at - start) end
    table.sort(p.notes, function(a, b) if a.at ~= b.at then return a.at < b.at end return a.pitch < b.pitch end)
  end
  song.sig, song.tempo = { top, bottom }, tempo
  M.measure(song)
  local facts = M.study(song, name, "")
  if key and facts.kind ~= "drums" then facts.key = { root = key.root, minor = key.mask & 0x18 == 0x08 } end
  song.key, song.about = facts.key, { kind = facts.kind, key = facts.key, tags = {} }
  name = (name or ""):gsub("%.midi?$", "")
  if name == "" or name:find("^untitled") then name = song.parts[1].name ~= "" and song.parts[1].name or M.NAMES[facts.kind] end
  return song, name, what
end
-- Asks for a name and tags, and saves what is selected in the library L. Returns the path and a message, or nil and why. No message if the user changed their mind.
function P.save_selected(L, key)
  local song, name, what = P.selected(key)
  if not song then return nil, name end
  local ok, text = r.GetUserInputs("Save " .. what .. " to the MIDI library", 2, "Name (or folder/name),Tags with commas between,extrawidth=200,separator=|", name .. "|")
  if not ok then return nil end
  local title, tags = text:match("^(.-)|(.*)$")
  local folder, short = title:match("^(.*)/([^/]*)$")
  local parts = {}
  for word in (folder or ""):gmatch("[^/]+") do local part = L.safe(word) if part ~= "" then parts[#parts + 1] = part end end
  song.about.tags = L.tag_list(tags)
  local path = L.save(song, short or title, "Saved" .. (#parts > 0 and "/" .. table.concat(parts, "/") or ""))
  if not path then return nil, "It couldn't be saved to " .. L.HOME end
  return path, "Saved " .. path:match("([^/]*)%.mid$")
end
return P
end
