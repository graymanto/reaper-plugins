-- @noindex
-- Modulation Inspector: finds and changes everything that moves a plugin parameter, apart from envelopes.
-- Load with: local L = dofile(script_dir .. "Modulation_lib.lua")
--
-- REAPER can drive one parameter with an LFO, the track's audio, and a link to another parameter
-- or MIDI, all added to a baseline. So a row here is one parameter, with one or more sources.
-- CurveShaper sets parameters itself, on any track, and is read from its saved state.

local r = reaper
local M = {}
M.VERSION = "0.1"

local INPUT_FX = 0x1000000 -- where REAPER's ids for input effects begin
M.SHAPES = { [0] = "Sine", "Square", "Saw left", "Saw right", "Triangle", "Random" }
M.PARTS = { "lfo", "acs", "plink" }

-- ---------------------------------------------------------------- basics ---

-- Effects live on a track or on a take, and REAPER has a set of functions for each.
local function call(o, name, ...) return r[o.kind .. "FX_" .. name](o.ptr, ...) end
local function config(o, fx, key)
  local ok, value = call(o, "GetNamedConfigParm", fx, key)
  return ok and value or nil
end
local function number(o, fx, key) return tonumber(config(o, fx, key) or "") end
local function param_key(param, key) return ("param.%d.%s"):format(param, key) end

function M.valid(o)
  return r.ValidatePtr2(0, o.track, "MediaTrack*") and (o.kind == "Track" or r.ValidatePtr2(0, o.ptr, "MediaItem_Take*"))
end
function M.short_name(name) return (name:gsub("^%u[%w]*: ", ""):gsub("%s+%([^()]*%)$", "")) end
local function fx_name(o, fx) return M.short_name((select(2, call(o, "GetFXName", fx)))) end
local function param_name(o, fx, param) return (select(2, call(o, "GetParamName", fx, param))) end

local function track_place(track, input)
  if track == r.GetMasterTrack(0) then return input and "Monitoring" or "Master" end
  return (select(2, r.GetTrackName(track))) .. (input and ", input" or "")
end

-- --------------------------------------------------------------- effects ---

-- Calls visit(fx, siblings) for every effect of one chain, containers and what is in them included.
-- siblings(i) gives the id of effect i beside it, which is how links count.
local function walk(o, first, count, visit)
  local function inside(box, items)
    local function siblings(i) return i >= 0 and i < items and number(o, box, "container_item." .. i) or nil end
    for i = 0, items - 1 do
      local fx = siblings(i)
      if fx then
        visit(fx, siblings, box)
        local more = number(o, fx, "container_count")
        if more then inside(fx, more) end
      end
    end
  end
  local function siblings(i) return i >= 0 and i < count and first + i or nil end
  for i = 0, count - 1 do
    visit(first + i, siblings, nil)
    local items = number(o, first + i, "container_count")
    if items then inside(first + i, items) end
  end
end

-- Every chain in the project: { o, first, count, place }
local function chains()
  local list = {}
  for i = -1, r.CountTracks(0) - 1 do
    local track = i < 0 and r.GetMasterTrack(0) or r.GetTrack(0, i)
    local o = { kind = "Track", ptr = track, track = track }
    list[#list + 1] = { o = o, first = 0, count = r.TrackFX_GetCount(track), place = track_place(track) }
    list[#list + 1] = { o = o, first = INPUT_FX, count = r.TrackFX_GetRecCount(track), place = track_place(track, true) }
  end
  for i = 0, r.CountMediaItems(0) - 1 do
    local item = r.GetMediaItem(0, i)
    for t = 0, r.CountTakes(item) - 1 do
      local take = r.GetTake(item, t)
      local count = take and r.TakeFX_GetCount(take) or 0
      if count > 0 then
        local track = r.GetMediaItemTrack(item)
        list[#list + 1] = { o = { kind = "Take", ptr = take, track = track }, first = 0, count = count, place = track_place(track) .. ", item " .. r.GetTakeName(take) }
      end
    end
  end
  return list
end

-- A parameter on a container stands for one on an effect in it. Follows that to the real one.
local function real_parameter(o, fx, param)
  for _ = 1, 16 do
    local index, inner = number(o, fx, param_key(param, "container_map.fx_index")), number(o, fx, param_key(param, "container_map.fx_parm"))
    local child = index and inner and number(o, fx, "container_item." .. math.floor(index))
    if not child then break end
    fx, param = math.floor(child), math.floor(inner)
  end
  return fx, param
end

-- ----------------------------------------------------------------- rows ---

-- In the order to write them: REAPER converts the speed between Hz and beats when temposync changes.
local FIELDS = {
  lfo = { "active", "temposync", "shape", "speed", "strength", "dir", "free", "phase" },
  acs = { "active", "strength", "attack", "release", "dblo", "dbhi", "dir", "chan", "stereo", "x2", "y2" },
  plink = { "active", "scale", "offset", "effect", "param", "midi_bus", "midi_chan", "midi_msg", "midi_msg2" },
}

-- Once a modulation is off, REAPER forgets its settings as soon as the parameter is moved, by hand
-- or by a script. So the Inspector keeps those it turned off in the track's or take's own saved
-- data, which is part of the project and of undo: guid -> param -> { baseline, lfo, acs, plink }
local function ext(o, value)
  local key = "P_EXT:GraymanModulation"
  if o.kind == "Take" then return (select(2, r.GetSetMediaItemTakeInfo_String(o.ptr, key, value or "", value ~= nil))) end
  return (select(2, r.GetSetMediaTrackInfo_String(o.ptr, key, value or "", value ~= nil)))
end
local function read_kept(o)
  local kept = {}
  for entry in ext(o):gmatch("[^,]+") do
    local guid, param, source, rest = entry:match("^(%S+) (%d+) (%S+) (.*)$")
    if guid then
      local record = { source = source ~= "-" and source or nil }
      for key, value in rest:gmatch("(%S+)=(%S+)") do
        local part, field = key:match("^(%w+)%.(%w+)$")
        if part then record[part] = record[part] or {} record[part][field] = tonumber(value) else record[key] = tonumber(value) end
      end
      kept[guid] = kept[guid] or {}
      kept[guid][math.floor(tonumber(param))] = record
    end
  end
  return kept
end
local function write_kept(o, kept)
  local entries = {}
  for guid, params in pairs(kept) do
    for param, record in pairs(params) do
      local words = { guid, tostring(param), record.source or "-", ("baseline=%.17g"):format(record.baseline) }
      for _, part in ipairs(M.PARTS) do
        for _, field in ipairs(record[part] and FIELDS[part] or {}) do words[#words + 1] = ("%s.%s=%.17g"):format(part, field, record[part][field] or 0) end
      end
      entries[#entries + 1] = table.concat(words, " ")
    end
  end
  table.sort(entries)
  ext(o, table.concat(entries, ","))
end
local function keep(row, record)
  local kept = read_kept(row.o)
  if not record and not (kept[row.guid] and kept[row.guid][row.param]) then return end
  kept[row.guid] = kept[row.guid] or {}
  kept[row.guid][row.param] = record
  write_kept(row.o, kept)
end
local function record_of(row)
  local link = row.plink
  return { baseline = row.baseline, lfo = row.lfo, acs = row.acs, plink = link, source = link and (link.source and link.source.guid or link.lost) or nil }
end

local OWNERS = { "Rack Manager", "ModHub", "Envelope Follower", "CurveShaper" } -- these make their own links, and keep a record of them

local function describe_link(row, siblings)
  local link = row.plink
  if link.effect == -100 then link.midi = true return end
  if row.kept and row.kept.source then -- effects may have been moved since it was turned off
    link.effect, link.lost = -1, row.kept.source
    local i = 0
    while siblings(i) do
      if call(row.o, "GetFXGUID", siblings(i)) == row.kept.source then link.effect = i break end
      i = i + 1
    end
  end
  local fx = siblings(math.floor(link.effect))
  local param = math.floor(link.param)
  if not fx or param < 0 or param >= call(row.o, "GetNumParams", fx) then link.missing = true return end
  link.source = { fx = fx, param = param, guid = call(row.o, "GetFXGUID", fx), name = fx_name(row.o, fx), param_name = param_name(row.o, fx, param) }
  link.offline = call(row.o, "GetOffline", fx)
  link.itself = fx == row.fx and param == row.param
  local full = select(2, call(row.o, "GetFXName", fx)) .. " " .. (config(row.o, fx, "original_name") or "") .. " " .. (config(row.o, fx, "fx_ident") or "")
  for _, owner in ipairs(OWNERS) do if full:find(owner, 1, true) then row.owner = owner end end
  if row.owner == "CurveShaper" and link.source.param_name == "Modulation Output" then row.owner = nil end -- that one is for links made by hand
end

local function read_row(o, fx, param, siblings, place, kept)
  local row = { kept = kept, o = o, fx = fx, param = param, place = place, problems = {} }
  local any = false
  for _, part in ipairs(M.PARTS) do
    if kept then row[part] = kept[part] any = any or kept[part] ~= nil
    elseif (number(o, fx, param_key(param, part .. ".active")) or 0) ~= 0 then
      any = true
      local values = {}
      for _, field in ipairs(FIELDS[part]) do values[field] = number(o, fx, param_key(param, part .. "." .. field)) or 0 end
      row[part] = values
    end
  end
  if not any then return nil end -- REAPER keeps settings for a while after everything is off
  row.enabled = not kept and (number(o, fx, param_key(param, "mod.active")) or 0) ~= 0
  row.baseline = kept and kept.baseline or number(o, fx, param_key(param, "mod.baseline")) or 0
  row.guid = call(o, "GetFXGUID", fx) or tostring(fx)
  row.id = row.guid .. ":" .. param
  local shown_fx, shown_param = real_parameter(o, fx, param)
  row.shown_fx, row.fx_name, row.param_name = shown_fx, fx_name(o, shown_fx), param_name(o, shown_fx, shown_param)
  if row.plink then describe_link(row, siblings) end
  local link = row.plink
  if link and link.missing then row.problems[#row.problems + 1] = "The plugin or parameter it follows no longer exists"
  elseif link and link.offline then row.problems[#row.problems + 1] = link.source.name .. ", which it follows, is offline"
  elseif link and link.itself then row.problems[#row.problems + 1] = "It follows itself" end
  return row
end

-- ----------------------------------------------------------- CurveShaper ---

local DECODE = {}
for i = 1, 64 do DECODE[("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"):byte(i)] = i - 1 end
function M.base64(text)
  local out, bits, held = {}, 0, 0
  for i = 1, #text do
    local v = DECODE[text:byte(i)]
    if v then
      bits, held = (bits << 6 | v) & 0xffffff, held + 6
      if held >= 8 then held = held - 8 out[#out + 1] = string.char(bits >> held & 255) end
    end
  end
  return table.concat(out)
end

-- The targets on other tracks in CurveShaper's saved state. Those beside it are ordinary links.
function M.curve_targets(state)
  local all = {}
  for tag in state:gmatch("<ReaperMapping%s([^>]*)>") do all[#all + 1] = M.curve_target(tag) end
  return all
end
function M.curve_target(tag)
  local function value(key)
    local text = (" " .. tag):match("%s" .. key .. '="([^"]*)"')
    return text and text:gsub("&#(%d+);", function(n) return utf8.char(tonumber(n)) end):gsub("&quot;", '"'):gsub("&apos;", "'"):gsub("&lt;", "<"):gsub("&gt;", ">"):gsub("&amp;", "&") or nil
  end
  local t = { track = value("track"), fx = value("fx"), parameter = value("parameter"), name = value("name"), from = tonumber(value("rangeStart") or "") or 0, to = tonumber(value("rangeEnd") or "") or 1 }
  t.number = tonumber(value("curve") or "")
  return t.track and t.track ~= "" and t.fx and t.parameter and t or nil
end

local function curve_row(o, fx, place, target, n)
  local row = { curve = { fx = fx, o = o, place = place, from = target.from, to = target.to, number = target.number and target.number + 1 }, place = "?", fx_name = "Missing plugin", param_name = target.name or "?", problems = {}, enabled = true }
  row.id = "curve" .. n .. (call(o, "GetFXGUID", fx) or fx)
  row.curve.bypassed = not call(o, "GetEnabled", fx)
  for i = -1, r.CountTracks(0) - 1 do
    local track = i < 0 and r.GetMasterTrack(0) or r.GetTrack(0, i)
    if r.GetTrackGUID(track) == target.track then
      row.place = track_place(track)
      for x = 0, r.TrackFX_GetCount(track) - 1 do
        if r.TrackFX_GetFXGUID(track, x) == target.fx then
          local index = target.parameter:match("^index:(%d+)$")
          local param = index and tonumber(index) or r.TrackFX_GetParamFromIdent(track, x, target.parameter)
          if param >= 0 and param < r.TrackFX_GetNumParams(track, x) then
            row.o, row.fx, row.shown_fx, row.param = { kind = "Track", ptr = track, track = track }, x, x, param
            row.fx_name, row.param_name = fx_name(row.o, x), param_name(row.o, x, param)
            row.guid = target.fx
          end
        end
      end
    end
  end
  if not row.o then row.problems[1] = "The plugin or parameter it drives no longer exists"
  elseif (number(row.o, row.fx, param_key(row.param, "mod.active")) or 0) ~= 0 then row.problems[1] = "Held back, because REAPER's own modulation drives this parameter too"
  elseif r.GetFXEnvelope(row.o.ptr, row.fx, row.param, false) then row.problems[1] = "Held back, because this parameter has an envelope" end
  return row
end

-- ------------------------------------------------------------------ scan ---

function M.scan()
  local rows = {}
  for _, chain in ipairs(chains()) do
    local o = chain.o
    local kept = chain.count > 0 and read_kept(o) or {}
    walk(o, chain.first, chain.count, function(fx, siblings)
      local off, seen = kept[call(o, "GetFXGUID", fx) or ""] or {}, {}
      for param = 0, call(o, "GetNumParams", fx) - 1 do
        -- REAPER answers only for parameters that have been modulated, so nearly all stop here.
        if call(o, "GetNamedConfigParm", fx, "param." .. param .. ".mod.active") then
          local row = read_row(o, fx, param, siblings, chain.place)
          if row then rows[#rows + 1] = row seen[param] = true end
        end
        if off[param] and not seen[param] then
          local row = read_row(o, fx, param, siblings, chain.place, off[param])
          if row then rows[#rows + 1] = row end
        end
      end
      if (select(2, call(o, "GetFXName", fx)) .. (config(o, fx, "original_name") or "")):find("CurveShaper", 1, true) then
        local chunk = config(o, fx, "vst_chunk")
        for n, target in ipairs(chunk and M.curve_targets(M.base64(chunk)) or {}) do rows[#rows + 1] = curve_row(o, fx, chain.place, target, n) end
      end
    end)
  end
  return rows
end

-- ----------------------------------------------------------------- words ---

local function trim(value, places) return (("%." .. places .. "f"):format(value):gsub("(%..-)0+$", "%1"):gsub("%.$", "")) end
M.trim = trim

function M.midi_name(link)
  local kind, data = math.floor(link.midi_msg) & 0xF0, math.floor(link.midi_msg2)
  local text = kind == 0xB0 and (data >= 128 and "14-bit CC " .. data - 128 or "CC " .. data) or kind == 0x90 and "Note " .. data
    or kind == 0xE0 and "Pitch bend" or kind == 0xD0 and "Channel pressure" or kind == 0xA0 and "Key pressure " .. data or "MIDI message"
  return text .. (link.midi_chan > 0 and (", channel %d"):format(link.midi_chan) or "")
end

-- What drives a row, as a title and a line of detail.
function M.describe(row)
  if row.curve then
    return "CurveShaper", ("%son %s, %d to %d%%"):format(row.curve.number and "Curve " .. row.curve.number .. " " or "", row.curve.place, math.floor(row.curve.from * 100 + .5), math.floor(row.curve.to * 100 + .5))
  end
  local titles, details = {}, {}
  if row.lfo then
    titles[#titles + 1] = "LFO"
    details[#details + 1] = ("%s, %s, %s%%"):format(M.SHAPES[math.floor(row.lfo.shape)] or "?", M.speed_text(row.lfo), trim(row.lfo.strength * 100, 0))
  end
  if row.acs then
    titles[#titles + 1] = "Audio"
    details[#details + 1] = ("%s to %s dB, %s%%"):format(trim(row.acs.dblo, 1), trim(row.acs.dbhi, 1), trim(row.acs.strength * 100, 0))
  end
  if row.plink then
    local link = row.plink
    titles[#titles + 1] = link.midi and "MIDI" or link.source and link.source.name or "Missing link"
    details[#details + 1] = (link.midi and M.midi_name(link) or link.source and link.source.param_name or "Nothing to follow") .. ", " .. trim(link.scale * 100, 0) .. "%"
  end
  return table.concat(titles, " + "), table.concat(details, "  |  ")
end
function M.speed_text(lfo)
  if lfo.temposync ~= 0 then return trim(lfo.speed, 3) .. (lfo.speed == 1 and " beat" or " beats") end
  return trim(lfo.speed, 2) .. " Hz"
end

-- "all", "lfo", "acs", "link", "midi" or "problem"
function M.is(row, kind)
  if kind == "all" then return true end
  if kind == "problem" then return #row.problems > 0 end
  if kind == "link" then return row.curve ~= nil or row.plink ~= nil and not row.plink.midi end
  if kind == "midi" then return row.plink ~= nil and row.plink.midi == true end
  return row[kind] ~= nil
end

function M.value(row)
  if not row.o then return nil end
  local _, text = call(row.o, "GetFormattedParamValue", row.fx, row.param)
  return call(row.o, "GetParamNormalized", row.fx, row.param), text
end
-- A baseline is in the plugin's own units, which aren't always 0 to 1.
function M.limits(row)
  local _, low, high = call(row.o, "GetParam", row.fx, row.param)
  if high <= low then low, high = 0, 1 end
  return low, high
end
function M.baseline_text(row)
  local ok, text = call(row.o, "FormatParamValue", row.fx, row.param, row.baseline, "")
  if ok and text ~= "" then return text end
  local low, high = M.limits(row)
  return trim((row.baseline - low) / (high - low) * 100, 1) .. "%"
end

-- --------------------------------------------------------------- changes ---

local function write(row, key, value) return call(row.o, "SetNamedConfigParm", row.fx, param_key(row.param, key), tostring(value)) end

local function undoable(name, action)
  r.Undo_BeginBlock2(0)
  local ok, why = pcall(action)
  r.Undo_EndBlock2(0, "Modulation: " .. name, -1)
  return ok, not ok and tostring(why) or nil
end
function M.undo_point(name) r.Undo_OnStateChangeEx2(0, "Modulation: " .. name, -1, -1) end

-- REAPER leaves a parameter wherever the modulation last put it. This puts it back.
local function rest(row)
  local take = row.o.kind == "Take"
  local envelope = take and r.TakeFX_GetEnvelope(row.o.ptr, row.fx, row.param, false) or not take and r.GetFXEnvelope(row.o.ptr, row.fx, row.param, false)
  if envelope then return end -- the envelope decides where it rests
  if not take and r.GetTrackAutomationMode(row.o.track) >= 2 then return end -- this would be recorded as automation
  call(row.o, "SetParam", row.fx, row.param, row.baseline)
end

function M.set_enabled(row, on)
  if row.curve then
    return undoable(on and "turn on CurveShaper" or "bypass CurveShaper", function() call(row.curve.o, "SetEnabled", row.curve.fx, on) end)
  end
  return undoable((on and "turn on " or "turn off ") .. row.param_name, function()
    if not on then
      keep(row, record_of(row))
      write(row, "mod.active", 0)
      rest(row)
      return
    end
    if row.kept then
      for _, part in ipairs(M.PARTS) do
        for _, field in ipairs(row[part] and FIELDS[part] or {}) do write(row, part .. "." .. field, row[part][field]) end
      end
      write(row, "mod.baseline", row.baseline)
    end
    write(row, "mod.active", 1)
    keep(row, nil)
  end)
end

function M.can_remove(row)
  if row.curve then return false, "Remove its target in CurveShaper." end
  if row.owner and not (row.plink.missing) then return false, ("Remove it in %s, which also puts the parameter back."):format(row.owner) end
  return true
end

-- Takes away one source ("lfo", "acs" or "plink"), or all of them.
function M.remove(row, part)
  local ok, why = M.can_remove(row)
  if not ok and (not part or part == "plink") then return false, why end
  return undoable("remove from " .. row.param_name, function()
    local left = false
    for _, name in ipairs(M.PARTS) do
      if row[name] then
        if part and part ~= name then left = true
        elseif row.kept then row[name] = nil
        else write(row, name .. ".active", 0) end
      end
    end
    if row.kept then keep(row, left and record_of(row) or nil)
    elseif not left then write(row, "mod.active", 0) rest(row) keep(row, nil) end
  end)
end

-- Changes one setting. Call undo_point when the user has finished.
function M.set(row, part, field, value)
  if part == "mod" then row[field] = value else row[part][field] = value end
  if row.kept then
    keep(row, record_of(row))
    if part == "mod" then rest(row) end
  else write(row, part .. "." .. field, value) end
end

-- REAPER's own window for a parameter's modulation.
function M.open_native(row) write(row, "mod.visible", 1) end
function M.open_target(row) if row.o then call(row.o, "Show", row.shown_fx, 3) end end
function M.open_source(row)
  if row.curve then call(row.curve.o, "Show", row.curve.fx, 3)
  elseif row.plink and row.plink.source then call(row.o, "Show", row.plink.source.fx, 3) end
end

-- The parameter the user moved last, as { o, fx, param, name }, or nil.
function M.last_touched()
  local ok, track_number, item_number, take_number, fx, param = r.GetTouchedOrFocusedFX(0)
  if not ok then return nil end
  local track = track_number < 0 and r.GetMasterTrack(0) or r.GetTrack(0, track_number)
  if not track then return nil end
  local o = { kind = "Track", ptr = track, track = track }
  if item_number >= 0 then
    local item = r.GetTrackMediaItem(track, item_number)
    local take = item and r.GetTake(item, take_number)
    if not take then return nil end
    o = { kind = "Take", ptr = take, track = track }
  end
  if param < 0 or param >= call(o, "GetNumParams", fx) then return nil end
  return { o = o, fx = fx, param = param, name = fx_name(o, fx) .. ": " .. param_name(o, fx, param) }
end

return M
