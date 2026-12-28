-- @noindex
-- Sidechain Manager: finds sidechain inputs on any plugin and does the routing they need.
-- Load with: local L = dofile(script_dir .. "Sidechain_lib.lua")
--
-- A sidechain takes up to five settings in REAPER: a send to spare channels, enough channels on
-- the track (and on any container around the plugin), a parent send that leaves those channels
-- out, the plugin's input pins, and often a switch in the plugin itself.

local r = reaper
local M = {}
M.VERSION = "0.1"

local NESTED = 0x2000000 -- where REAPER's ids for effects in containers begin
local MAX_PAIRS = 32     -- 64 channels, which is what one pin mapping call covers
-- REAPER shows this ReaComp and ReaGate setting as a bare number. It is a channel offset:
-- 0 is the main input and 2 is Auxiliary L+R.
local SIGNIN_AUX = 2 / 1084.4

-- ---------------------------------------------------------------- basics ---

function M.valid(track) return track ~= nil and r.ValidatePtr2(0, track, "MediaTrack*") end
function M.track_name(track)
  if not M.valid(track) then return "?" end
  return (select(2, r.GetTrackName(track)))
end
function M.track_number(track) return math.floor(r.GetMediaTrackInfo_Value(track, "IP_TRACKNUMBER")) end
function M.pair_label(pair) return ("%d/%d"):format(pair * 2 - 1, pair * 2) end

local function config(track, fx, key)
  local ok, value = r.TrackFX_GetNamedConfigParm(track, fx, key)
  return ok and value or ""
end

local function pins(track, fx, output, pin)
  local low, high = r.TrackFX_GetPinMappings(track, fx, output, pin)
  return (low & 0xffffffff) | ((high & 0xffffffff) << 32)
end
local function set_pins(track, fx, pin, mask)
  if pins(track, fx, 0, pin) ~= mask then r.TrackFX_SetPinMappings(track, fx, 0, pin, mask & 0xffffffff, (mask >> 32) & 0xffffffff) end
end
local function pair_mask(pair) return 3 << (pair * 2 - 2) end

-- "VST3: MCompressor (MeldaProduction)" -> "MCompressor"
function M.short_name(name)
  return (name:gsub("^%u[%w]*: ", ""):gsub("%s+%([^()]*%)$", ""))
end

-- ---------------------------------------------------------------- inputs ---

-- What plugin makers call these pins. A plain "In 3" is more likely surround than a sidechain.
function M.is_sidechain_pin(name)
  local s = " " .. name:lower():gsub("[^%w]+", " ") .. " "
  return s:find(" side ?chain") ~= nil or s:find(" aux%a* ") ~= nil or s:find(" aux%d* ") ~= nil or s:find(" sc%d* ") ~= nil
    or s:find(" key ") ~= nil or s:find(" ext%a* ") ~= nil or s:find(" trigger ") ~= nil or s:find(" carrier ") ~= nil
end

-- Groups pin names (from 1) into inputs of one or two pins. Pin numbers count from 0, as REAPER's do.
function M.group_pins(names)
  local groups, i = {}, 1
  while i <= #names do
    if M.is_sidechain_pin(names[i]) then
      local group = { first = i - 1, count = 1, name = names[i] }
      if names[i + 1] and M.is_sidechain_pin(names[i + 1]) then group.count = 2 end
      groups[#groups + 1] = group
      i = i + group.count
    else i = i + 1 end
  end
  for n, group in ipairs(groups) do
    local name = group.name:gsub("%s*%(%d+%)$", "")
    if group.count == 2 then name = name:gsub("%s+[Ll]eft$", ""):gsub("%s+[Ll]$", ""):gsub("%s+1$", "") end
    -- "Sidechain 1, 2, 3, 4" are two pairs of one name
    if #groups > 1 and group.count == 2 and group.name:match("%s%d+$") then name = name:gsub("%s+%d+$", "") .. " " .. (n * 2 - 1) .. "/" .. (n * 2) end
    group.name = name
  end
  return groups
end

function M.inputs(track, fx)
  local _, count = r.TrackFX_GetIOSize(track, fx)
  local names = {}
  for pin = 0, (count or 0) - 1 do names[pin + 1] = config(track, fx, "in_pin_" .. pin) end
  return M.group_pins(names)
end

-- -------------------------------------------------------------- detector ---

-- Finds the value that turns an external sidechain on, from a parameter's name and the texts of
-- its values. Nil unless it is clear. texts: list of { value, text }
function M.detector_values(name, texts)
  if #texts < 2 or #texts > 8 then return nil end
  local param = name:lower()
  if param:find("listen") or param:find("solo") or param:find("monitor") or param:find("filter") then return nil end
  local on, off
  local function plain(text) -- some plugins repeat the parameter's name in every value
    local t = text:lower()
    local a, b = t:find(param, 1, true)
    if a then t = t:sub(1, a - 1) .. t:sub(b + 1) end
    return " " .. t:gsub("[^%w]+", " ") .. " "
  end
  for _, entry in ipairs(texts) do
    local t = plain(entry[2])
    if t:find(" ext%a* ") or t:find(" aux%a* ") or t:find(" side ?chain ") then on = on or entry[1]
    elseif t:find(" int%a* ") or t:find(" main ") or t:find(" off ") or t:find(" self ") or t:find(" input ") then off = off or entry[1] end
  end
  if on and off then return on, off end
  local words = " " .. param:gsub("[^%w]+", " ") .. " "
  if #texts == 2 and (words:find(" ext%a* ") or words:match("^ side ?chain $") or words:match("^ side ?chain on $") or words:match("^ side ?chain enabled? $")
      or words:match("^ side ?chain active $") or words:match("^ enable side ?chain $")) then
    for _, entry in ipairs(texts) do
      local t = plain(entry[2])
      if t:find(" on ") or t:find(" enabled ") then on = entry[1] elseif t:find(" off ") or t:find(" disabled ") then off = entry[1] end
    end
    if on and off then return on, off end
  end
  return nil
end

local detectors = {} -- by plugin: false, or { param, on, off, name }

local function find_detector(track, fx, original)
  if original:find("ReaComp", 1, true) or original:find("ReaGate", 1, true) then
    for p = 0, math.min(40, r.TrackFX_GetNumParams(track, fx) - 1) do
      if select(2, r.TrackFX_GetParamName(track, fx, p)) == "SignIn" then return { param = p, on = SIGNIN_AUX, off = 0, name = "Detector input" } end
    end
  end
  local found
  -- Some plugins list thousands of parameters, nearly all of them placeholders for MIDI.
  for p = 0, math.min(500, r.TrackFX_GetNumParams(track, fx) - 1) do
    local _, name = r.TrackFX_GetParamName(track, fx, p)
    local l = name:lower()
    if l:find("side") or l:find("ext") or l:find("sc") or l:find("detect") or l:find("key") then
      local texts, last = {}, nil
      for step = 0, 40 do
        local ok, text = r.TrackFX_FormatParamValueNormalized(track, fx, p, step / 40, "")
        if ok and text ~= last then texts[#texts + 1] = { step / 40, text } last = text end
        if #texts > 8 then break end
      end
      local on, off = M.detector_values(name, texts)
      if on then
        if found then return false end -- several, such as one for each band, so the choice is the user's
        found = { param = p, on = on, off = off, name = name }
        for _, entry in ipairs(texts) do if entry[1] == on then found.text = entry[2] end end
        -- The stock JSFX warns that its own setting can get very loud.
        found.careful = found.text:lower():find("caution") ~= nil
      end
    end
  end
  return found or false
end

-- Nil if the plugin has no switch we can recognise. Otherwise what turns it on, and whether it is.
function M.detector(track, fx)
  local original = config(track, fx, "original_name")
  local key = config(track, fx, "fx_ident") .. original
  if detectors[key] == nil then detectors[key] = find_detector(track, fx, original) end
  local d = detectors[key]
  if not d then return nil end
  local now = r.TrackFX_GetParamNormalized(track, fx, d.param)
  local text = select(2, r.TrackFX_FormatParamValueNormalized(track, fx, d.param, now, ""))
  local off = select(2, r.TrackFX_FormatParamValueNormalized(track, fx, d.param, d.off, ""))
  return { param = d.param, on = d.on, off = d.off, name = d.name, careful = d.careful, active = text ~= off }
end

-- --------------------------------------------------------------- plugins ---

-- Every effect on a track, containers included. around: the containers it is in, outermost first.
function M.effects(track)
  local list = {}
  local function add(fx, around)
    if r.TrackFX_GetOffline(track, fx) then return end
    local count = tonumber(config(track, fx, "container_count"))
    if count then
      local inner = { table.unpack(around) }
      inner[#inner + 1] = fx
      for i = 0, count - 1 do
        local item = tonumber(config(track, fx, "container_item." .. i))
        if item then add(item, inner) end
      end
    else
      local _, name = r.TrackFX_GetFXName(track, fx)
      list[#list + 1] = { track = track, fx = fx, guid = r.TrackFX_GetFXGUID(track, fx), name = M.short_name(name), full = name, around = around }
    end
  end
  for fx = 0, r.TrackFX_GetCount(track) - 1 do add(fx, {}) end
  return list
end

-- Effects that have a sidechain input, each with .inputs
function M.listeners(track)
  local list = {}
  for _, e in ipairs(M.effects(track)) do
    e.inputs = M.inputs(track, e.fx)
    if #e.inputs > 0 then list[#list + 1] = e end
  end
  return list
end

-- Follows channels where a plugin sits out through any containers, to the track's own channels.
local function outward(e, mask)
  for i = #e.around, 1, -1 do
    local outer = 0
    local _, count = r.TrackFX_GetIOSize(e.track, e.around[i])
    for channel = 0, math.min(63, count - 1) do
      if mask & (1 << channel) ~= 0 then outer = outer | pins(e.track, e.around[i], 0, channel) end
    end
    mask = outer
  end
  return mask
end
-- The track channels that reach an input, as a mask.
function M.heard(e, input)
  local mask = 0
  for pin = input.first, input.first + input.count - 1 do mask = mask | pins(e.track, e.fx, 0, pin) end
  return outward(e, mask)
end

-- ----------------------------------------------------------------- sends ---

-- The receives on a track that arrive on channel 3 or higher.
function M.receives(track)
  local list = {}
  for i = 0, r.GetTrackNumSends(track, -1) - 1 do
    local source = math.floor(r.GetTrackSendInfo_Value(track, -1, i, "I_SRCCHAN"))
    local to = math.floor(r.GetTrackSendInfo_Value(track, -1, i, "I_DSTCHAN"))
    local from = r.GetTrackSendInfo_Value(track, -1, i, "P_SRCTRACK")
    if source >= 0 and from and M.valid(from) then
      local mono = to & 1024 ~= 0
      to = to & 1023
      local size = source >> 10 -- 0 is stereo, 1 mono, then pairs of channels
      local width = (mono or size == 1) and 1 or size == 0 and 2 or size * 2
      if to < 64 then
        local mask = ((1 << math.min(63, width)) - 1) << to
        list[#list + 1] = { index = i, src = from, channel = to, mask = mask, pair = to // 2 + 1, main = to < 2 }
      end
    end
  end
  return list
end

-- The lowest pair above 1/2 that nothing sends to and no effect writes to.
local function free_pair(track, wanted)
  local used = 0
  for _, receive in ipairs(M.receives(track)) do used = used | receive.mask end
  for fx = 0, r.TrackFX_GetCount(track) - 1 do
    local _, _, count = r.TrackFX_GetIOSize(track, fx)
    for pin = 0, math.min(63, (count or 0) - 1) do used = used | pins(track, fx, 1, pin) end
  end
  if wanted and wanted > 1 and used & pair_mask(wanted) == 0 then return wanted end
  for pair = 2, MAX_PAIRS do if used & pair_mask(pair) == 0 then return pair end end
end

-- Does the parent (or master) get this pair?
function M.leaks(track, pair)
  if r.GetMediaTrackInfo_Value(track, "B_MAINSEND") == 0 then return false end
  local count = math.floor(r.GetMediaTrackInfo_Value(track, "C_MAINSEND_NCH"))
  if count == 0 then count = math.floor(r.GetMediaTrackInfo_Value(track, "I_NCHAN")) end
  return count > pair * 2 - 2
end

-- ---------------------------------------------------------------- wiring ---

local function wire_channels(track, pair)
  local need = pair * 2
  -- Before adding channels: a parent that took every channel would now take the trigger as well.
  if M.leaks(track, pair) or r.GetMediaTrackInfo_Value(track, "I_NCHAN") < need then
    local count = math.floor(r.GetMediaTrackInfo_Value(track, "C_MAINSEND_NCH"))
    if count == 0 or count > need - 2 then r.SetMediaTrackInfo_Value(track, "C_MAINSEND_NCH", need - 2 >= r.GetMediaTrackInfo_Value(track, "I_NCHAN") and r.GetMediaTrackInfo_Value(track, "I_NCHAN") or need - 2) end
  end
  if r.GetMediaTrackInfo_Value(track, "I_NCHAN") < need then r.SetMediaTrackInfo_Value(track, "I_NCHAN", need) end
end

-- Brings a pair of the outer channels into a container, and returns which pair it is inside.
local function wire_container(track, box, pair)
  local mask = pair_mask(pair)
  local _, count = r.TrackFX_GetIOSize(track, box)
  for inside = 2, count // 2 do
    if pins(track, box, 0, inside * 2 - 2) | pins(track, box, 0, inside * 2 - 1) == mask then return inside end
  end
  local inside
  for candidate = 2, MAX_PAIRS do -- one the container doesn't use yet
    if candidate * 2 > count or pins(track, box, 0, candidate * 2 - 2) | pins(track, box, 0, candidate * 2 - 1) == 0 then inside = candidate break end
  end
  if not inside then return nil end
  for _, key in ipairs({ "container_nch", "container_nch_in" }) do
    if (tonumber(config(track, box, key)) or 0) < inside * 2 then r.TrackFX_SetNamedConfigParm(track, box, key, tostring(inside * 2)) end
  end
  set_pins(track, box, inside * 2 - 2, 1 << (pair * 2 - 2))
  set_pins(track, box, inside * 2 - 1, 1 << (pair * 2 - 1))
  return inside
end

-- Makes one input hear one pair of its track's channels, and the plugin use it.
-- keep: add the pair to what the input hears already. REAPER mixes channels that share a pin.
-- Returns true and what it switched on in the plugin, if anything.
function M.wire(e, input, pair, keep)
  wire_channels(e.track, pair)
  local inner = pair
  for _, box in ipairs(e.around) do
    inner = wire_container(e.track, box, inner)
    if not inner then return false, "The container has no spare channels." end
  end
  local function set(pin, mask) set_pins(e.track, e.fx, pin, keep and mask | pins(e.track, e.fx, 0, pin) or mask) end
  if input.count == 1 then set(input.first, pair_mask(inner)) -- both sides into a mono input
  else
    set(input.first, 1 << (inner * 2 - 2))
    set(input.first + 1, 1 << (inner * 2 - 1))
  end
  local d = M.detector(e.track, e.fx)
  if d and not d.active and not d.careful then
    r.TrackFX_SetParamNormalized(e.track, e.fx, d.param, d.on)
    return true, d.name
  end
  return true, nil
end

-- The routes from trigger to trigger would go round in a circle, which REAPER doesn't allow by default.
local function reaches(from, to, seen)
  if from == to then return true end
  seen = seen or {}
  if seen[from] then return false end
  seen[from] = true
  local parent = r.GetMediaTrackInfo_Value(from, "B_MAINSEND") ~= 0 and r.GetParentTrack(from)
  if parent and reaches(parent, to, seen) then return true end
  for i = 0, r.GetTrackNumSends(from, 0) - 1 do
    local next_track = r.GetTrackSendInfo_Value(from, 0, i, "P_DESTTRACK")
    if next_track and M.valid(next_track) and reaches(next_track, to, seen) then return true end
  end
  return false
end

local function undoable(name, action)
  r.Undo_BeginBlock2(0)
  r.PreventUIRefresh(1)
  local ok, a, b = pcall(action)
  r.PreventUIRefresh(-1)
  r.TrackList_AdjustWindows(false)
  r.Undo_EndBlock2(0, name, -1)
  if not ok then return false, tostring(a) end
  return a, b
end

function M.can_connect(src, dst)
  if not (M.valid(src) and M.valid(dst)) then return false, "Choose a trigger and a target." end
  if src == dst then return false, "A track can't trigger itself." end
  if reaches(dst, src) then return false, ("%s already feeds %s, so this would be feedback."):format(M.track_name(dst), M.track_name(src)) end
  return true
end

-- e: an effect from M.listeners. input: one of its inputs.
-- Returns true and what was switched on in the plugin, or false and the reason.
function M.connect(src, e, input)
  local ok, why = M.can_connect(src, e.track)
  if not ok then return false, why end
  return undoable(("Sidechain: %s to %s on %s"):format(M.track_name(src), e.name, M.track_name(e.track)), function()
    local heard, pair = M.heard(e, input), nil
    local shared
    for _, receive in ipairs(M.receives(e.track)) do
      if not receive.main then
        if receive.src == src and receive.channel % 2 == 0 then pair = pair or receive.pair end
        if receive.src ~= src and heard & receive.mask ~= 0 and M.detector_on(e) then shared = shared or receive.pair end
      end
    end
    local fresh = not pair
    -- A second trigger on one input joins the first on its channels, where REAPER mixes them.
    if fresh then
      local wanted
      for candidate = 2, MAX_PAIRS do if heard == pair_mask(candidate) then wanted = candidate break end end
      pair = shared or free_pair(e.track, wanted)
    end
    if not pair then return false, "The target track has no spare channels." end
    local wired, switched = M.wire(e, input, pair, shared)
    if not wired then return false, switched end
    if fresh then
      local send = r.CreateTrackSend(src, e.track)
      if send < 0 then return false, "REAPER couldn't make the send." end
      r.SetTrackSendInfo_Value(src, 0, send, "I_SRCCHAN", 0)
      r.SetTrackSendInfo_Value(src, 0, send, "I_DSTCHAN", pair * 2 - 2)
      r.SetTrackSendInfo_Value(src, 0, send, "I_SENDMODE", 3) -- after the trigger's effects, before its fader
      r.SetTrackSendInfo_Value(src, 0, send, "I_MIDIFLAGS", 31) -- no MIDI
      r.SetTrackSendInfo_Value(src, 0, send, "D_VOL", 1)
    end
    return true, switched
  end)
end

-- Is the plugin using its sidechain, as far as we can tell?
function M.detector_on(e)
  local d = M.detector(e.track, e.fx)
  return not d or d.active
end

function M.add_effect(track, name)
  local fx = r.TrackFX_AddByName(track, name, false, -1)
  if fx < 0 then return nil end
  local guid = r.TrackFX_GetFXGUID(track, fx)
  for _, e in ipairs(M.listeners(track)) do if e.guid == guid then return e end end
end

-- Adds an effect and connects to its first sidechain input, as one undo step.
function M.connect_new(src, dst, name)
  local ok, why = M.can_connect(src, dst)
  if not ok then return false, why end
  return undoable(("Sidechain: %s to a new %s on %s"):format(M.track_name(src), name, M.track_name(dst)), function()
    local e = M.add_effect(dst, name)
    if not e then return false, name .. " couldn't be added, or has no sidechain input." end
    return M.connect(src, e, e.inputs[1])
  end)
end

-- ------------------------------------------------------------------ list ---

local function overlaps(a, b) return a & b ~= 0 end

-- Every sidechain in the project: { src, dst, receive, e, input, problems }. e is nil when nothing listens.
function M.scan()
  local rows = {}
  for t = -1, r.CountTracks(0) - 1 do
    local track = t < 0 and r.GetMasterTrack(0) or r.GetTrack(0, t)
    local receives = {}
    for _, receive in ipairs(M.receives(track)) do if not receive.main then receives[#receives + 1] = receive end end
    if #receives > 0 then
      local listeners = M.listeners(track)
      for _, receive in ipairs(receives) do
        local using, idle = {}, {}
        for _, e in ipairs(listeners) do
          for _, input in ipairs(e.inputs) do
            if overlaps(M.heard(e, input), receive.mask) then
              local list = M.detector_on(e) and using or idle
              list[#list + 1] = { e = e, input = input }
            end
          end
        end
        -- Every ReaComp listens to 3/4 unless told otherwise, so idle ones only matter if nothing else does.
        local found = #using > 0 and using or idle
        for _, hit in ipairs(found) do
          rows[#rows + 1] = { src = receive.src, dst = track, receive = receive, e = hit.e, input = hit.input, problems = M.problems(track, receive, hit.e, #using == 0) }
        end
        if #found == 0 and #listeners > 0 then
          rows[#rows + 1] = { src = receive.src, dst = track, receive = receive, problems = { { text = ("Nothing on this track listens to %s"):format(M.pair_label(receive.pair)) } } }
        end
      end
    end
  end
  return rows
end

function M.problems(track, receive, e, idle)
  local list = {}
  if idle then
    local d = M.detector(track, e.fx)
    list[#list + 1] = { text = ("%s is still listening to its own track"):format(e.name), fix = not d.careful, help = d.careful and "Its sidechain can get very loud, so switch it on in the plugin." or nil }
  end
  local channels = math.floor(r.GetMediaTrackInfo_Value(track, "I_NCHAN"))
  if channels < receive.pair * 2 then list[#list + 1] = { text = ("The track has only %d channels, so the trigger never arrives"):format(channels), fix = true } end
  if M.leaks(track, receive.pair) then list[#list + 1] = { text = "The trigger can be heard on the parent or master too", fix = true } end
  return list
end

function M.fix(row)
  return undoable("Sidechain: repair " .. M.track_name(row.dst), function() return M.wire(row.e, row.input, row.receive.pair, true) end)
end

-- Takes one trigger away from one plugin. The send goes too, unless something else uses it.
function M.disconnect(row, rows)
  return undoable(("Sidechain: disconnect %s from %s"):format(M.track_name(row.src), M.track_name(row.dst)), function()
    local shared, others = false, false
    for _, other in ipairs(rows) do
      if other ~= row and other.dst == row.dst and other.e then
        local same = other.e.guid == (row.e and row.e.guid)
        if other.receive.index == row.receive.index and not (same and other.input.first == row.input.first) then shared = true end
        if same and other.receive.index ~= row.receive.index then others = true end
      end
    end
    if shared then
      for pin = row.input.first, row.input.first + row.input.count - 1 do
        local mask = pins(row.dst, row.e.fx, 0, pin)
        for bit = 0, 63 do
          if mask & (1 << bit) ~= 0 and overlaps(outward(row.e, 1 << bit), row.receive.mask) then mask = mask & ~(1 << bit) end
        end
        set_pins(row.dst, row.e.fx, pin, mask)
      end
    else r.RemoveTrackSend(row.dst, -1, row.receive.index) end
    -- With no trigger left, go back to the plugin's own input, or it would hear only silence.
    if row.e and not others then
      local d = M.detector(row.dst, row.e.fx)
      if d and d.active then r.TrackFX_SetParamNormalized(row.dst, row.e.fx, d.param, d.off) end
    end
    return true
  end)
end

-- ---------------------------------------------------------------- levels ---

function M.send_value(row, key) return r.GetTrackSendInfo_Value(row.dst, -1, row.receive.index, key) end
function M.set_send(row, key, value) r.SetTrackSendInfo_Value(row.dst, -1, row.receive.index, key, value) end
function M.undo_point(name) r.Undo_OnStateChangeEx2(0, "Sidechain: " .. name, 1, -1) end

-- Peak level of the trigger as it arrives, in dB, or nil if it can't be known.
-- REAPER only meters channels above 2 on tracks set to multichannel metering, so this works
-- from the trigger's own meter, which comes after its fader.
function M.arriving(row)
  if M.send_value(row, "B_MUTE") ~= 0 then return -150 end
  local peak = math.max(r.Track_GetPeakInfo(row.src, 0), r.Track_GetPeakInfo(row.src, 1))
  if M.send_value(row, "I_SENDMODE") ~= 0 then
    local fader = r.GetMediaTrackInfo_Value(row.src, "D_VOL")
    if fader < 1e-4 then return nil end
    peak = peak / fader
  end
  peak = peak * M.send_value(row, "D_VOL")
  return peak > 0 and 20 * math.log(peak, 10) or -150
end
-- How far the plugin is turning the track down, in dB, or nil if it doesn't say.
function M.reduction(row)
  local value = row.e and tonumber(config(row.dst, row.e.fx, "GainReduction_dB"))
  return value and math.abs(value)
end

return M
