-- @noindex
-- What the Envelope Editor asks of REAPER. Load with: local L = dofile(script_dir .. "Envelope_lib.lua")(V), where V is
-- Envelope_curve.lua. An envelope is { env, name, fx, low, high, rest, ... } from L.list(). Heights are from 0 to 1.

local r = reaper

return function(V)
  local L = {}
  local LOOP = 0x10000000 -- asks for the points of one round of an automation item, however it is trimmed or looped

  -- ------------------------------------------------------------- envelopes ---

  local ranges = {} -- by the envelope's id, because the text it comes from can be long
  local function describe(track, env)
    local _, guid = r.GetSetEnvelopeInfo_String(env, "GUID", "", false)
    local known = ranges[guid]
    local mode = r.GetEnvelopeScalingMode(env)
    if known and known.mode == mode and guid ~= "" then return known end
    local _, chunk = r.GetEnvelopeStateChunk(env, "", false)
    local tag, rest = chunk:match("^<(%S+)([^\n]*)")
    known = { guid = guid, mode = mode, tag = tag or "", low = 0, high = 1, rest = .5, steps = false }
    if tag == "PARMENV" then
      local low, high, mid = rest:match("(%-?[%d%.]+) (%-?[%d%.]+) (%-?[%d%.]+)%s*$")
      known.low, known.high = tonumber(low) or 0, tonumber(high) or 1
      known.rest = ((tonumber(mid) or .5) - known.low) / math.max(1e-9, known.high - known.low)
      known.steps = rest:find(":bypass", 1, true) ~= nil
    elseif known.tag:find("VOLENV") then
      known.volume, known.high = true, r.ScaleToEnvelopeMode(mode, 2)
      for i = 0, r.CountEnvelopePoints(env) - 1 do -- REAPER can be set to let volume go higher
        local _, _, v = r.GetEnvelopePoint(env, i)
        for _, gain in ipairs { 4, 16 } do if v > known.high * 1.0001 then known.high = r.ScaleToEnvelopeMode(mode, gain) end end
      end
      known.rest = r.ScaleToEnvelopeMode(mode, 1) / known.high
    elseif known.tag:find("PANENV") or known.tag:find("WIDTHENV") then known.low, known.rest = -1, known.tag:find("WIDTH") and 1 or .5
    elseif known.tag:find("MUTEENV") then known.rest, known.steps = 1, true end
    ranges[guid] = known
    return known
  end
  function L.list(track)
    local list = {}
    for i = 0, track and r.CountTrackEnvelopes(track) - 1 or -1 do
      local env = r.GetTrackEnvelope(track, i)
      local d = describe(track, env)
      if not d.tag:find("TEMPO") then
        local _, name = r.GetEnvelopeName(env)
        local _, fx, param = r.Envelope_GetParentTrack(env)
        local e = { env = env, track = track, fx = fx, param = param, full = name, name = name, place = "Track" }
        for k, v in pairs(d) do e[k] = v end
        if fx >= 0 then -- "Freq-Low Shelf / ReaEQ"
          local own = name:match("^(.*) / .-$")
          local _, plugin = r.TrackFX_GetFXName(track, fx, "")
          e.name, e.place = own or name, (plugin:gsub("^%a+%d*i?: ", ""):gsub(" %(.-%)$", ""))
        elseif d.tag:find("^AUX") then e.place = "Send" elseif d.tag:find("^HWVOL") or d.tag:find("^HWPAN") then e.place = "Hardware send" end
        e.active = select(2, r.GetSetEnvelopeInfo_String(env, "ACTIVE", "", false)) ~= "0"
        list[#list + 1] = e
      end
    end
    return list
  end
  function L.valid(e) return e and r.ValidatePtr2(0, e.track, "MediaTrack*") and r.ValidatePtr2(0, e.env, "TrackEnvelope*") end
  function L.set_active(e, on) r.GetSetEnvelopeInfo_String(e.env, "ACTIVE", on and "1" or "0", true) end

  function L.raw(e, u) return e.low + (e.high - e.low) * u end
  function L.height(e, raw) return (raw - e.low) / (e.high - e.low) end
  function L.now(e, t) local _, v = r.Envelope_Evaluate(e.env, t, 0, 0) return L.height(e, v) end -- with its automation items
  function L.text(e, u)
    local words = r.Envelope_FormatValue(e.env, L.raw(e, u))
    if words == "" then return ("%.0f%%"):format(u * 100) end
    return words:find("%a") and words:sub(1, 1):upper() .. words:sub(2) or words
  end

  -- What someone typed, as a height. The value is found by asking what each height is called.
  local WORDS = { center = .5, centre = .5, c = .5, unmute = 1, mute = 0, on = 1, off = 0, max = 1, min = 0, ["-inf"] = 0 }
  local function number_in(text)
    local n, unit = text:lower():match("(%-?%+?%d*%.?%d+)%s*(%a*)")
    n = tonumber((n or ""):gsub("%+", ""), 10) or tonumber(((n or ""):gsub("%+", "")))
    if not n then return text:lower():find("%-inf") and -math.huge or nil end
    if unit:sub(1, 1) == "k" then n = n * 1000 end
    return n
  end
  function L.parse(e, text)
    text = text:lower():gsub("^%s+", ""):gsub("%s+$", "")
    if e.steps and tonumber(text) then return tonumber(text) > 0 and 1 or 0 end
    if WORDS[text] then return WORDS[text] end
    if e.tag:find("PANENV") then
      local n, side = text:match("^(%d*%.?%d+)%s*%%?%s*([lr])")
      if not n then return nil end
      return .5 + (side == "l" and 1 or -1) * V.clamp(tonumber(n) / 200, 0, .5)
    end
    local wanted = number_in(text)
    if not wanted then return nil end
    local function named(u) return number_in(r.Envelope_FormatValue(e.env, L.raw(e, u))) end
    local first, last = named(0), named(1)
    if not first or not last or first == last then return text:find("%%") and V.clamp(wanted / 100, 0, 1) or nil end
    local up = last > first
    if up and wanted <= first or not up and wanted >= first then return 0 elseif up and wanted >= last or not up and wanted <= last then return 1 end
    local best, off
    local low, high = 0, 1
    for _ = 1, 40 do
      local mid = (low + high) / 2
      local v = named(mid)
      if not v then return nil end
      if not off or math.abs(v - wanted) < off then best, off = mid, math.abs(v - wanted) end
      if (v < wanted) == up then low = mid else high = mid end
    end
    -- The words are rounded, so take the middle of the heights that say the same
    local function edge(from, to) local same = named(best) for _ = 1, 30 do local mid = (from + to) / 2 if named(mid) == same then from = mid else to = mid end end return from end
    return (edge(best, 0) + edge(best, 1)) / 2
  end

  -- ---------------------------------------------------------------- points ---
  -- item is the number of an automation item, or -1 for the envelope itself.

  local function which(item) return item >= 0 and item | LOOP or -1 end
  function L.read(e, item)
    local list, at = {}, which(item)
    for i = 0, r.CountEnvelopePointsEx(e.env, at) - 1 do
      local ok, t, v, shape, tension = r.GetEnvelopePointEx(e.env, at, i)
      if ok then list[#list + 1] = V.point(t, L.height(e, v), shape, tension) end
    end
    return list
  end
  function L.write(e, item, points)
    local at = which(item)
    local last = math.huge
    if item >= 0 then last = L.item(e, item).pool_to - 1e-5 end -- REAPER drops a point at the very end
    r.PreventUIRefresh(1)
    r.DeleteEnvelopePointRangeEx(e.env, at, -1e6, 1e9)
    -- REAPER keeps a point at the start of the song, at a height of its own choosing unless there is one
    if item < 0 and #points > 0 and points[1].t > 1e-9 then r.InsertEnvelopePointEx(e.env, at, 0, L.raw(e, points[1].u), 0, 0, false, true) end
    for _, p in ipairs(points) do r.InsertEnvelopePointEx(e.env, at, math.min(p.t, last), L.raw(e, p.u), p.shape, p.tension or 0, false, true) end
    r.Envelope_SortPointsEx(e.env, at)
    r.PreventUIRefresh(-1)
    r.UpdateArrange()
  end
  function L.same(a, b)
    if #a ~= #b then return false end
    for i, p in ipairs(a) do
      local q = b[i]
      if math.abs(p.t - q.t) > 2e-5 or math.abs(p.u - q.u) > 1e-6 or p.shape ~= q.shape or p.shape == 5 and math.abs(p.tension - q.tension) > 1e-4 then return false end
    end
    return true
  end
  function L.undo(name) r.Undo_OnStateChangeEx2(0, "Envelope Editor: " .. name, 1, -1) end

  -- ------------------------------------------------------ automation items ---

  function L.item(e, n)
    local function get(key) return r.GetSetAutomationItemInfo(e.env, n, key, 0, false) end
    local at, length, offset, quarters = get("D_POSITION"), get("D_LENGTH"), get("D_STARTOFFS"), get("D_POOL_QNLEN")
    local rate = math.max(1e-6, get("D_PLAYRATE"))
    local start = at - offset / rate
    local first = r.TimeMap2_timeToQN(0, at)
    local round = (r.TimeMap2_QNToTime(0, first + quarters) - at) / rate
    return { n = n, from = at, to = at + length, pool_from = start, pool_to = start + round, looped = length > round * 1.001, pool = get("D_POOL_ID") }
  end
  function L.items(e)
    local list = {}
    for n = 0, r.CountAutomationItems(e.env) - 1 do list[#list + 1] = L.item(e, n) end
    return list
  end
  -- Puts what is in a section into a new automation item, which can then be looped, moved and reused.
  function L.make_item(e, from, to, inner)
    r.Undo_BeginBlock2(0) -- REAPER would make a step of its own
    local under = L.read(e, -1)
    local n = r.InsertAutomationItem(e.env, -1, from, to - from)
    if n < 0 then r.Undo_EndBlock2(0, "", 0) return nil end
    L.write(e, -1, under) -- it can take the envelope's own points away
    r.GetSetAutomationItemInfo(e.env, n, "D_LOOPSRC", 1, true)
    L.write(e, n, inner)
    r.Undo_EndBlock2(0, "Envelope Editor: Make automation item", 1)
    return n
  end

  -- ----------------------------------------------------- adding envelopes ---

  local ADD = { { "Volume", 40406, "VOLENV2" }, { "Pan", 40407, "PANENV2" }, { "Volume (Pre-FX)", 40408, "VOLENV" }, { "Pan (Pre-FX)", 40409, "PANENV" }, { "Mute", 40867, "MUTEENV" } }
  function L.missing(list)
    local out = {}
    for _, a in ipairs(ADD) do
      local there = false
      for _, e in ipairs(list) do if e.tag == a[3] then there = true end end
      if not there then out[#out + 1] = a end
    end
    return out
  end
  function L.add(track, kind) -- one of L.missing()
    local selected = {}
    for i = 0, r.CountSelectedTracks2(0, true) - 1 do selected[#selected + 1] = r.GetSelectedTrack2(0, i, true) end
    r.PreventUIRefresh(1)
    r.Undo_BeginBlock2(0)
    r.SetOnlyTrackSelected(track)
    r.Main_OnCommand(kind[2], 0)
    r.SetTrackSelected(track, false)
    for _, t in ipairs(selected) do r.SetTrackSelected(t, true) end
    r.Undo_EndBlock2(0, "Envelope Editor: Add " .. kind[1]:lower() .. " envelope", 1)
    r.PreventUIRefresh(-1)
    for _, e in ipairs(L.list(track)) do if e.tag == kind[3] then return e.guid end end
  end
  function L.add_parameter(track, fx, param)
    local env = r.GetFXEnvelope(track, fx, param, true)
    if not env then return nil end
    r.TrackList_AdjustWindows(false) r.UpdateArrange()
    L.undo("Add envelope")
    return select(2, r.GetSetEnvelopeInfo_String(env, "GUID", "", false))
  end
  function L.touched(track) -- the control moved last, if it is on this track
    local ok, t, item, _, fx, param = r.GetTouchedOrFocusedFX(0)
    if not ok or item >= 0 then return nil end
    local owner = t < 0 and r.GetMasterTrack(0) or r.GetTrack(0, t)
    if owner ~= track then return nil end
    return fx, param, select(2, r.TrackFX_GetParamName(track, fx, param, ""))
  end
  function L.effects(track)
    local list = {}
    local function look(fx)
      local _, name = r.TrackFX_GetFXName(track, fx, "")
      list[#list + 1] = { fx = fx, name = (name:gsub("^%a+%d*i?: ", ""):gsub(" %(.-%)$", "")) }
      local ok, count = r.TrackFX_GetNamedConfigParm(track, fx, "container_count")
      for i = 0, ok and tonumber(count) - 1 or -1 do
        local _, inside = r.TrackFX_GetNamedConfigParm(track, fx, "container_item." .. i)
        if tonumber(inside) then look(tonumber(inside)) end
      end
    end
    for fx = 0, track and r.TrackFX_GetCount(track) - 1 or -1 do look(fx) end
    return list
  end

  -- ------------------------------------------------------------- the song ---

  function L.time_text(t) return r.format_timestr_pos(t, "", 2) end
  function L.time_from(text) if not text:find("%d") then return nil end return r.parse_timestr_pos(text, 2) end
  function L.project_grid() local _, division = r.GetSetProjectGrid(0, false) return division * 4 end -- in quarter notes
  -- The bar that a time is in: its number from 0, where it starts and ends in quarter notes, and its length
  local function bar_at(t)
    local _, bar = r.TimeMap2_timeToBeats(0, math.max(0, t))
    local _, from, to = r.TimeMap_GetMeasureInfo(0, bar)
    return bar, from, to
  end
  function L.bar_length(t) local _, from, to = bar_at(t) return to - from end
  function L.snap(t, step) -- step in quarter notes, counted from the start of the bar
    local _, from, to = bar_at(t)
    local q = r.TimeMap2_timeToQN(0, math.max(0, t))
    local s = math.min(to, from + math.floor((q - from) / step + .5) * step)
    if to - q < q - s and q > s then s = to end
    return r.TimeMap2_QNToTime(0, s)
  end
  -- Grid lines between two times: { time, 0 for a bar, 1 for a beat or 2 for less, bar number }. least is in seconds.
  function L.lines(from, to, step, least)
    local list = {}
    local bar = bar_at(from)
    local every = 1
    local function time(q) return r.TimeMap2_QNToTime(0, q) end
    local _, a, b = r.TimeMap_GetMeasureInfo(0, bar)
    while (time(b) - time(a)) * every < least * 3 and every < 4096 do every = every * 2 end
    bar = bar - bar % every
    for _ = 1, 2000 do
      local _, q0, q1, beats, unit = r.TimeMap_GetMeasureInfo(0, bar)
      local start = time(q0)
      if start > to then break end
      if bar % every == 0 then list[#list + 1] = { start, 0, bar + 1 } end
      if every == 1 then
        local per_beat, length = 4 / math.max(1, unit), time(q1) - start
        local fine = step
        while fine < q1 - q0 and length * fine / (q1 - q0) < least do fine = fine * 2 end
        if length * per_beat / (q1 - q0) >= least then for k = 1, beats - 1 do list[#list + 1] = { time(q0 + k * per_beat), 1 } end end
        local n = 1
        while fine > 0 and n * fine < q1 - q0 - 1e-6 do
          local q = n * fine
          if math.abs(q / per_beat - math.floor(q / per_beat + .5)) > 1e-6 then list[#list + 1] = { time(q0 + q), 2 } end
          n = n + 1
        end
      end
      bar = bar + 1
    end
    return list
  end
  -- The time of a number of rounds after another time, following the tempo. length is in quarter notes.
  function L.rounds(from, length)
    local first = r.TimeMap2_timeToQN(0, from)
    return function(n) return r.TimeMap2_QNToTime(0, first + n * length) end
  end
  -- Moves times by as many quarter notes as there are between two others, so that it keeps its rhythm where the tempo differs
  function L.shifted(quarters) return function(t) return quarters == 0 and t or r.TimeMap2_QNToTime(0, r.TimeMap2_timeToQN(0, t) + quarters) end end
  -- The master and every track: { { track, guid, name, list } }, with those that have an envelope, and the one given
  function L.tracks(also)
    local out = {}
    for i = -1, r.CountTracks(0) - 1 do
      local track = i < 0 and r.GetMasterTrack(0) or r.GetTrack(0, i)
      local list = L.list(track)
      if #list > 0 or track == also then out[#out + 1] = { track = track, guid = r.GetTrackGUID(track), name = i < 0 and "Master" or select(2, r.GetTrackName(track)), list = list } end
    end
    return out
  end
  function L.quarters(from, to) return r.TimeMap2_timeToQN(0, to) - r.TimeMap2_timeToQN(0, from) end
  function L.regions()
    local list, i = {}, 0
    while true do
      local next_one, region, from, to, name, number, native = r.EnumProjectMarkers3(0, i)
      if next_one == 0 then return list end
      local colour
      if native ~= 0 then local red, green, blue = r.ColorFromNative(native & 0xffffff) colour = red << 24 | green << 16 | blue << 8 | 0xff end
      if region then list[#list + 1] = { from = from, to = to, name = name ~= "" and name or "Region " .. number, colour = colour } end
      i = next_one
    end
  end

  -- What a track plays between two times: notes as { from, to, pitch, velocity }, and sound as { from, to, low, high }.
  function L.behind(track, from, to, columns)
    local notes, sound, wide = {}, {}, (to - from) / columns
    for i = 0, track and r.CountTrackMediaItems(track) - 1 or -1 do
      local item = r.GetTrackMediaItem(track, i)
      local at = r.GetMediaItemInfo_Value(item, "D_POSITION")
      local finish = at + r.GetMediaItemInfo_Value(item, "D_LENGTH")
      local take = r.GetActiveTake(item)
      if at < to and finish > from and take and r.GetMediaItemInfo_Value(item, "B_MUTE_ACTUAL") == 0 then
        if r.TakeIsMIDI(take) then
          local source = r.GetMediaItemTake_Source(take)
          local length, quarters = r.GetMediaSourceLength(source)
          local first = r.TimeMap2_timeToQN(0, at)
          local round = quarters and length or r.TimeMap2_timeToQN(0, at + length) - first
          local loops = r.GetMediaItemInfo_Value(item, "B_LOOPSRC") == 1 and round > 0
          local _, count = r.MIDI_CountEvts(take)
          for n = 0, math.min(count, 5000) - 1 do
            local _, _, muted, a, b, _, pitch, velocity = r.MIDI_GetNote(take, n)
            local q0, q1 = r.MIDI_GetProjQNFromPPQPos(take, a), r.MIDI_GetProjQNFromPPQPos(take, b)
            local k = loops and math.floor((first - q1) / round) + 1 or 0
            while not muted do
              local t0, t1 = r.TimeMap2_QNToTime(0, q0 + k * round), r.TimeMap2_QNToTime(0, q1 + k * round)
              if t0 >= math.min(finish, to) or #notes > 6000 then break end
              if t1 > math.max(at, from) then notes[#notes + 1] = { math.max(t0, at), math.min(t1, finish), pitch, velocity } end
              if not loops then break end
              k = k + 1
            end
          end
        else
          local a, b = math.max(at, from), math.min(finish, to)
          local count = math.floor((b - a) / wide)
          if count > 0 then
            local buffer = r.new_array(count * 2) buffer.clear()
            local got = r.GetMediaItemTake_Peaks(take, 1 / wide, a, 1, count, 0, buffer) & 0xfffff
            local loud = r.GetMediaItemInfo_Value(item, "D_VOL") * math.abs(r.GetMediaItemTakeInfo_Value(take, "D_VOL"))
            for n = 1, math.min(got, count) do sound[#sound + 1] = { a + (n - 1) * wide, a + n * wide, buffer[n + count] * loud, buffer[n] * loud } end
          end
        end
      end
    end
    return notes, sound
  end

  -- ------------------------------------------------------------ saved shapes ---

  local PLACE, KEY = "GraymanEnvelope", "shapes"
  function L.shapes()
    local list = {}
    for text in r.GetExtState(PLACE, KEY):gmatch("[^;]+") do
      local name, pattern = V.pattern_from(text)
      if name then list[#list + 1] = { name = name, pattern = pattern } end
    end
    return list
  end
  function L.save_shapes(list)
    local out = {}
    for i, s in ipairs(list) do out[i] = V.pattern_text(s.name, s.pattern) end
    r.SetExtState(PLACE, KEY, table.concat(out, ";"), true)
  end
  function L.setting(key, value)
    if value == nil then return r.GetExtState(PLACE, key) end
    r.SetExtState(PLACE, key, tostring(value), true)
  end
  return L
end
