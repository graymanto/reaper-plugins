-- @noindex
-- DynEQ shared library (used by Connect, Disconnect and Manager)
-- Load with: local L = dofile(script_dir .. "DynEQ_lib.lua")

local r = reaper
local M = {}

M.VERSION = "0.3"
M.GMEM = "DynEQLink"
M.METER_BASE = 10000
M.METER_STRIDE = 8
M.NUM_BANDS = 4
M.NUM_PAIRS = 4           -- sidechain pairs 3/4, 5/6, 7/8, 9/10
M.DET_NAMES = { [0] = "Self", [1] = "SC band", [2] = "SC wide" }

-- Names tried, in order, when adding the JSFX. Adjust if you store it elsewhere.
M.FX_NAMES = {
  "JS:Grayman/DynEQ.jsfx",
  "JS:DynEQ/DynEQ.jsfx",
  "JS:DynEQ.jsfx",
  "JS:DynEQ - 4-band dynamic EQ with sidechain and cross-track linking",
}

-- ---------------------------------------------------------------- tracks ---

function M.valid_track(tr)
  return tr ~= nil and r.ValidatePtr2(0, tr, "MediaTrack*")
end

function M.track_name(tr)
  if not M.valid_track(tr) then return "?" end
  local _, nm = r.GetTrackName(tr)
  return nm
end

function M.track_num(tr)
  if not M.valid_track(tr) then return 0 end
  return math.floor(r.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER"))
end

function M.track_label(tr)
  return ("%d: %s"):format(M.track_num(tr), M.track_name(tr))
end

-- ------------------------------------------------------------------- FX ----

function M.is_dyneq(track, fx)
  local _, nm = r.TrackFX_GetFXName(track, fx, "")
  return nm:find("DynEQ", 1, true) ~= nil
end

function M.find_dyneq(track)
  for i = 0, r.TrackFX_GetCount(track) - 1 do
    if M.is_dyneq(track, i) then return i end
  end
  return -1
end

-- returns fx index, freshly_added
function M.add_dyneq(track)
  local idx = M.find_dyneq(track)
  if idx >= 0 then return idx, false end
  for _, nm in ipairs(M.FX_NAMES) do
    idx = r.TrackFX_AddByName(track, nm, false, -1)
    if idx >= 0 then return idx, true end
  end
  return -1, false
end

local map_cache = {}

-- name -> param index. Each slider is stored under its full name ("B1 Freq (Hz)")
-- and a short name without the unit suffix ("B1 Freq").
function M.param_map(track, fx)
  local guid = r.TrackFX_GetFXGUID(track, fx)
  if guid and map_cache[guid] then return map_cache[guid] end
  local map = {}
  for p = 0, r.TrackFX_GetNumParams(track, fx) - 1 do
    local _, nm = r.TrackFX_GetParamName(track, fx, p, "")
    map[nm] = p
    map[(nm:gsub("%s*%b()$", ""))] = p
  end
  if guid then map_cache[guid] = map end
  return map
end

function M.get(track, fx, map, name)
  local p = map[name]
  if not p then return nil end
  return (r.TrackFX_GetParam(track, fx, p))
end

function M.set(track, fx, map, name, value)
  local p = map[name]
  if not p then return false end
  r.TrackFX_SetParam(track, fx, p, value)
  return true
end

function M.bget(track, fx, map, band, name) return M.get(track, fx, map, "B" .. band .. " " .. name) end
function M.bset(track, fx, map, band, name, v) return M.set(track, fx, map, "B" .. band .. " " .. name, v) end


-- pair p (1..4) -> label "3/4", "5/6", ...
function M.pair_label(p) return ("%d/%d"):format(p * 2 + 1, p * 2 + 2) end

-- band's sidechain pair (1..4); instances older than v0.3 only have pair 1
function M.band_pair(track, fx, map, band)
  local v = M.bget(track, fx, map, band, "SC pair")
  return v and (math.floor(v + 0.5) + 1) or 1
end

function M.supports_pairs(map) return map["B1 SC pair"] ~= nil end

-- ---------------------------------------------------------------- sends ----

-- I_DSTCHAN -> sidechain pair (1..4) or nil
local function chan_pair(v)
  local c = math.floor(v) % 1024          -- strip the mono flag
  if c >= 2 and c <= M.NUM_PAIRS * 2 and c % 2 == 0 then return c // 2 end
  return nil
end

-- every sidechain receive on dst: list of { src = track, pair = 1..4 }, sorted by pair
function M.sc_sources(dst)
  local list = {}
  for i = 0, r.GetTrackNumSends(dst, -1) - 1 do
    local pair = chan_pair(r.GetTrackSendInfo_Value(dst, -1, i, "I_DSTCHAN"))
    if pair then
      local src = r.GetTrackSendInfo_Value(dst, -1, i, "P_SRCTRACK")
      if src then list[#list + 1] = { src = src, pair = pair } end
    end
  end
  table.sort(list, function(a, b)
    if a.pair ~= b.pair then return a.pair < b.pair end
    return M.track_num(a.src) < M.track_num(b.src)
  end)
  return list
end

-- pair -> list of source tracks
function M.sources_by_pair(dst)
  local by = {}
  for p = 1, M.NUM_PAIRS do by[p] = {} end
  for _, s in ipairs(M.sc_sources(dst)) do table.insert(by[s.pair], s.src) end
  return by
end

-- send index (on src) and pair of the src -> dst sidechain send, or -1
function M.find_sc_send(src, dst)
  for i = 0, r.GetTrackNumSends(src, 0) - 1 do
    if r.GetTrackSendInfo_Value(src, 0, i, "P_DESTTRACK") == dst then
      local pair = chan_pair(r.GetTrackSendInfo_Value(src, 0, i, "I_DSTCHAN"))
      if pair then return i, pair end
    end
  end
  return -1, nil
end

function M.has_sc_send(src, dst) return (M.find_sc_send(src, dst)) >= 0 end

-- returns a set of the pairs whose sends were removed
local function remove_sc_sends(src, dst)
  local pairs_removed, n = {}, 0
  for i = r.GetTrackNumSends(src, 0) - 1, 0, -1 do
    if r.GetTrackSendInfo_Value(src, 0, i, "P_DESTTRACK") == dst then
      local pair = chan_pair(r.GetTrackSendInfo_Value(src, 0, i, "I_DSTCHAN"))
      if pair then
        r.RemoveTrackSend(src, 0, i)
        pairs_removed[pair] = true
        n = n + 1
      end
    end
  end
  return pairs_removed, n
end

local function remove_receives_on_pair(dst, pair)
  for i = r.GetTrackNumSends(dst, -1) - 1, 0, -1 do
    if chan_pair(r.GetTrackSendInfo_Value(dst, -1, i, "I_DSTCHAN")) == pair then
      r.RemoveTrackSend(dst, -1, i)
    end
  end
end

local function ensure_channels(track, pair)
  local need = 2 + pair * 2
  if r.GetMediaTrackInfo_Value(track, "I_NCHAN") < need then
    r.SetMediaTrackInfo_Value(track, "I_NCHAN", need)
  end
  r.SetMediaTrackInfo_Value(track, "C_MAINSEND_NCH", 2)   -- only 1/2 go on to the parent
end

-- lowest pair on dst with no sources, or nil
local function free_pair(dst)
  local by = M.sources_by_pair(dst)
  for p = 1, M.NUM_PAIRS do
    if #by[p] == 0 then return p end
  end
  return nil
end

-- ---------------------------------------------------------- instance IDs ---


local function all_dyneqs()
  local list = {}
  for t = 0, r.CountTracks(0) - 1 do
    local tr = r.GetTrack(0, t)
    for fx = 0, r.TrackFX_GetCount(tr) - 1 do
      if M.is_dyneq(tr, fx) then list[#list + 1] = { track = tr, fx = fx } end
    end
  end
  return list
end

-- gives every DynEQ in the project a unique Instance ID (fixes duplicates from copied tracks)
function M.assign_instance_ids()
  local list, used, maxid, todo = all_dyneqs(), {}, 0, {}
  for _, e in ipairs(list) do
    local map = M.param_map(e.track, e.fx)
    if map["Instance ID"] then
      local id = math.floor((M.get(e.track, e.fx, map, "Instance ID") or 0) + 0.5)
      if id < 1 or used[id] then
        todo[#todo + 1] = { e = e, map = map }
      else
        used[id] = true
        if id > maxid then maxid = id end
      end
    end
  end
  for _, t in ipairs(todo) do
    maxid = maxid + 1
    M.set(t.e.track, t.e.fx, t.map, "Instance ID", maxid)
  end
  return #todo
end

-- returns dyn gain (dB) for a band and the heartbeat counter
function M.meter(id, band)
  if not id or id < 1 then return 0, nil end
  local o = M.METER_BASE + id * M.METER_STRIDE
  return r.gmem_read(o + band - 1), r.gmem_read(o + 4)
end

-- ------------------------------------------------------------------ scan ---

-- returns a list of DynEQ instances with their bands and sidechain sources
function M.scan()
  local targets = {}
  for _, e in ipairs(all_dyneqs()) do
    local map = M.param_map(e.track, e.fx)
    local t = {
      track = e.track, fx = e.fx, map = map,
      guid = r.TrackFX_GetFXGUID(e.track, e.fx) or tostring(e.track) .. e.fx,
      id = math.floor((M.get(e.track, e.fx, map, "Instance ID") or 0) + 0.5),
      pairs_ok = M.supports_pairs(map),
      sources = M.sources_by_pair(e.track),   -- pair -> { src tracks }
      bands = {},
    }
    t.shared = false
    for p = 1, M.NUM_PAIRS do
      if #t.sources[p] > 1 then t.shared = true end
    end
    for b = 1, M.NUM_BANDS do
      t.bands[b] = {
        enabled = (M.bget(e.track, e.fx, map, b, "Enable") or 0) >= 0.5,
        det = math.floor((M.bget(e.track, e.fx, map, b, "Detector") or 0) + 0.5),
        pair = M.band_pair(e.track, e.fx, map, b),
      }
    end
    targets[#targets + 1] = t
  end
  return targets
end

-- --------------------------------------------------------------- connect ---

-- o = { band = 0 (auto) | 1..4, freq, q, range, thresh, det = 1 (band) | 2 (wide) }
local function do_connect(src, dst, o)
  local fx, fresh = M.add_dyneq(dst)
  if fx < 0 then
    return nil, "Couldn't find the DynEQ JSFX. Put DynEQ.jsfx in <resource path>/Effects/Grayman/, "
      .. "rescan the FX browser (F5), or edit FX_NAMES in DynEQ_lib.lua."
  end
  local map = M.param_map(dst, fx)

  local band = o.band or 0
  if band < 1 then
    if fresh then
      band = 1
    else
      for b = 1, M.NUM_BANDS do
        if (M.bget(dst, fx, map, b, "Enable") or 1) < 0.5 then band = b break end
      end
    end
    if band < 1 then return nil, "All 4 bands on the target are in use. Pick a band to overwrite." end
  end

  -- one pair per trigger: reuse this trigger's pair, or take the next free one
  local idx, pair = M.find_sc_send(src, dst)
  if idx < 0 then
    pair = free_pair(dst)
    if not pair then
      return nil, "All 4 sidechain pairs on the target already have a trigger. Disconnect one first."
    end
  end
  if pair > 1 and not M.supports_pairs(map) then
    return nil, "The DynEQ on the target is older than v0.3 and only has the 3/4 sidechain. "
      .. "Replace it with a fresh DynEQ instance."
  end

  ensure_channels(dst, pair)
  if idx < 0 then
    local s = r.CreateTrackSend(src, dst)
    r.SetTrackSendInfo_Value(src, 0, s, "I_SRCCHAN", 0)
    r.SetTrackSendInfo_Value(src, 0, s, "I_DSTCHAN", pair * 2)
    r.SetTrackSendInfo_Value(src, 0, s, "I_SENDMODE", 3)   -- pre-fader, post-FX
    r.SetTrackSendInfo_Value(src, 0, s, "D_VOL", 1.0)
  end

  M.bset(dst, fx, map, band, "Enable", 1)
  M.bset(dst, fx, map, band, "Freq", o.freq or 100)
  M.bset(dst, fx, map, band, "Q", o.q or 1.5)
  M.bset(dst, fx, map, band, "Threshold", o.thresh or -30)
  M.bset(dst, fx, map, band, "Range", o.range or -6)
  M.bset(dst, fx, map, band, "Mode", 0)
  M.bset(dst, fx, map, band, "Detector", (o.det == 2) and 2 or 1)
  M.bset(dst, fx, map, band, "SC pair", pair - 1)
  M.set(dst, fx, map, "Edit band", band - 1)
  M.assign_instance_ids()
  return band, pair
end

-- returns ok, band, pair   or   false, error message
function M.connect(src, dst, o)
  if not (M.valid_track(src) and M.valid_track(dst)) then
    return false, "Pick a trigger and a target track."
  end
  if src == dst then return false, "Trigger and target must be different tracks." end
  r.Undo_BeginBlock()
  r.PreventUIRefresh(1)
  local ok, band, pair_or_err = pcall(do_connect, src, dst, o or {})
  r.PreventUIRefresh(-1)
  r.TrackList_AdjustWindows(false)
  if ok and band then
    r.Undo_EndBlock(("DynEQ: %s ducks %s (band %d, %s)"):format(
      M.track_name(src), M.track_name(dst), band, M.pair_label(pair_or_err)), -1)
    return true, band, pair_or_err
  end
  r.Undo_EndBlock("DynEQ: connect (failed)", -1)
  return false, ok and pair_or_err or tostring(band)
end

-- points a band at another sidechain pair (i.e. another trigger)
function M.set_band_pair(track, fx, band, pair)
  local map = M.param_map(track, fx)
  if not M.supports_pairs(map) then return false end
  r.Undo_BeginBlock()
  ensure_channels(track, pair)
  M.bset(track, fx, map, band, "SC pair", pair - 1)
  if (M.bget(track, fx, map, band, "Detector") or 0) < 0.5 then
    M.bset(track, fx, map, band, "Detector", 1)
  end
  r.Undo_EndBlock(("DynEQ: band %d listens to %s"):format(band, M.pair_label(pair)), -1)
  return true
end

-- v0.2 put every trigger on 3/4. Moves all but the first source of a shared
-- pair onto free pairs. Bands stay where they are; re-point them afterwards.
-- returns moved, not_moved
function M.split_shared(dst)
  local fx = M.find_dyneq(dst)
  if fx >= 0 and not M.supports_pairs(M.param_map(dst, fx)) then return 0, -1 end
  r.Undo_BeginBlock()
  local moved, stuck = 0, 0
  local by = M.sources_by_pair(dst)
  for p = 1, M.NUM_PAIRS do
    for k = 2, #by[p] do
      local src = by[p][k]
      local np = free_pair(dst)
      if np then
        local idx = M.find_sc_send(src, dst)
        ensure_channels(dst, np)
        r.SetTrackSendInfo_Value(src, 0, idx, "I_DSTCHAN", np * 2)
        moved = moved + 1
      else
        stuck = stuck + 1
      end
    end
  end
  r.Undo_EndBlock("DynEQ: split shared sidechain pairs", -1)
  return moved, stuck
end

-- ------------------------------------------------------------ disconnect ---

-- turns sidechained bands on track back to Self/off; only_pairs = set of pairs, or nil for all
local function reset_sc_bands(track, only_pairs)
  for fx = 0, r.TrackFX_GetCount(track) - 1 do
    if M.is_dyneq(track, fx) then
      local map = M.param_map(track, fx)
      for b = 1, M.NUM_BANDS do
        if (M.bget(track, fx, map, b, "Detector") or 0) >= 0.5
           and (not only_pairs or only_pairs[M.band_pair(track, fx, map, b)]) then
          M.bset(track, fx, map, b, "Detector", 0)
          M.bset(track, fx, map, b, "Enable", 0)
        end
      end
    end
  end
end

local function pair_in_use(track, pair, except_fx, except_band)
  for fx = 0, r.TrackFX_GetCount(track) - 1 do
    if M.is_dyneq(track, fx) then
      local map = M.param_map(track, fx)
      for b = 1, M.NUM_BANDS do
        if not (fx == except_fx and b == except_band)
           and (M.bget(track, fx, map, b, "Detector") or 0) >= 0.5
           and M.band_pair(track, fx, map, b) == pair then
          return true
        end
      end
    end
  end
  return false
end

-- removes src -> dst; bands on the freed pair(s) go back to Self/off
-- (if another trigger still shares that pair, the bands are left alone)
local function disconnect_dir(src, dst)
  local removed, n = remove_sc_sends(src, dst)
  if n > 0 then
    local by, orphaned = M.sources_by_pair(dst), {}
    for p in pairs(removed) do
      if #by[p] == 0 then orphaned[p] = true end
    end
    reset_sc_bands(dst, orphaned)
  end
  return n
end

function M.disconnect(src, dst)
  r.Undo_BeginBlock()
  local n = disconnect_dir(src, dst)
  r.Undo_EndBlock(("DynEQ: disconnect %s -> %s"):format(M.track_name(src), M.track_name(dst)), -1)
  return n
end

-- removes the sidechain between two tracks (either direction); returns number of sends removed
function M.disconnect_pair(a, b)
  r.Undo_BeginBlock()
  local n = disconnect_dir(a, b) + disconnect_dir(b, a)
  r.Undo_EndBlock("DynEQ: disconnect", -1)
  return n
end

-- turns one sidechained band back to Self/off; removes the send(s) on its pair
-- once no other band on the track listens to that pair
function M.disconnect_band(track, fx, band)
  r.Undo_BeginBlock()
  local map = M.param_map(track, fx)
  local pair = M.band_pair(track, fx, map, band)
  M.bset(track, fx, map, band, "Detector", 0)
  M.bset(track, fx, map, band, "Enable", 0)
  if not pair_in_use(track, pair) then remove_receives_on_pair(track, pair) end
  r.Undo_EndBlock("DynEQ: remove band " .. band, -1)
end

return M
