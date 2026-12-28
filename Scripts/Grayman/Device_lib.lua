-- @noindex
-- Device Strip: reads a track's effects, containers included, and moves, copies and sets them.
-- Load with: local L = dofile(script_dir .. "Device_lib.lua")

local r = reaper
local M = {}
M.VERSION = "0.1"
M.KNOBS = 8
local NESTED = 0x2000000 -- where REAPER's ids for effects in containers begin
local SECTION = "GraymanDeviceStrip"
local UNDO_FX = 2

local function config(track, fx, key)
  local ok, value = r.TrackFX_GetNamedConfigParm(track, fx, key)
  return ok and value or nil
end
function M.valid(track) return track ~= nil and r.ValidatePtr2(0, track, "MediaTrack*") end

-- "VST3: MCompressor (MeldaProduction)" -> "MCompressor"
function M.short_name(name) return (name:gsub("^%u[%w]*: ", ""):gsub("%s+%([^()]*%)$", "")) end

-- ----------------------------------------------------------------- chain ---

-- An effect's id: where it is among its neighbours, and which container holds them.
-- A container's own id and stride give the ids of everything in it.
local function id_in(holder, count, pos)
  if not holder then return pos end
  return holder.base + (pos + 1) * holder.stride
end
local function as_holder(holder, count, pos)
  local stride = holder and holder.stride or 1
  local base = holder and holder.base + (pos + 1) * stride or NESTED + pos + 1
  return base, stride * (count + 1)
end

-- Every effect as { fx, guid, name, plugin, pos, holder, children, parallel }. children is set for containers.
function M.read(track)
  local function list(holder, count, id)
    local out = { holder = holder, count = count }
    for pos = 0, count - 1 do
      local fx = id(pos)
      local e = { fx = fx, pos = pos, list = out, guid = r.TrackFX_GetFXGUID(track, fx) or ("?" .. fx) }
      e.name = select(2, r.TrackFX_GetFXName(track, fx))
      e.plugin = config(track, fx, "original_name") or e.name
      e.parallel = (tonumber(config(track, fx, "parallel")) or 0) > 0
      local inside = tonumber(config(track, fx, "container_count") or "")
      if inside then
        local base, stride = as_holder(holder, count, pos)
        e.children = list({ base = base, stride = stride, entry = e }, inside, function(n) return tonumber(config(track, fx, "container_item." .. n)) end)
      end
      out[#out + 1] = e
    end
    return out
  end
  return list(nil, r.TrackFX_GetCount(track), function(pos) return pos end)
end
-- Calls visit(entry, depth) for every effect, in order.
function M.each(list, visit, depth)
  for _, e in ipairs(list) do
    visit(e, depth or 0)
    if e.children then M.each(e.children, visit, (depth or 0) + 1) end
  end
end
function M.find(list, guid)
  local found
  M.each(list, function(e) if e.guid == guid then found = e end end)
  return found
end

-- ------------------------------------------------------------- positions ---

local function holds(entry, list)
  while list and list.holder do
    if list.holder.entry == entry then return true end
    list = list.holder.entry.list
  end
  return false
end
-- gap 0 is before the first effect of list, 1 after it, and so on.
function M.can_drop(entry, list, gap, copy)
  if holds(entry, list) or entry.children == list then return false end
  return copy or entry.list ~= list or (gap ~= entry.pos and gap ~= entry.pos + 1)
end
function M.drop(track, entry, list, gap, copy)
  if not M.can_drop(entry, list, gap, copy) then return false end
  local pos = gap
  if not copy and entry.list == list and gap > entry.pos then pos = gap - 1 end
  r.Undo_BeginBlock2(0)
  r.TrackFX_CopyToTrack(track, entry.fx, track, id_in(list.holder, list.count, pos), not copy)
  r.Undo_EndBlock2(0, (copy and "Copy " or "Move ") .. M.short_name(entry.name), UNDO_FX)
  return true
end
function M.remove(track, entry)
  r.Undo_BeginBlock2(0)
  r.TrackFX_Delete(track, entry.fx)
  r.Undo_EndBlock2(0, "Remove " .. M.short_name(entry.name), UNDO_FX)
end
function M.add(track, name)
  r.Undo_BeginBlock2(0)
  local fx = r.TrackFX_AddByName(track, name, false, -1)
  if fx >= 0 then r.TrackFX_Show(track, fx, 2) end -- REAPER may open its window
  r.Undo_EndBlock2(0, "Add " .. M.short_name(name), UNDO_FX)
  return fx >= 0 and fx or nil
end

-- -------------------------------------------------------------- controls ---

-- Controls worth showing first, for plugins whose first parameters aren't the useful ones.
local FAVOURITES = {
  { "Rack Manager", { "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8" } },
  { "ReaComp", { "Threshold", "Ratio", "Attack", "Release", "Knee", "Wet", "Dry", "Pre-comp" } },
  { "ModHub", { "Scene select (automatable; MIDI ch16)", "XY X", "XY Y", "LFO 1 Period beats", "LFO 2 Period beats", "LFO 3 Period beats", "LFO 4 Period beats", "Random Period beats" } },
  { "Note FX", { "Chance", "Chord", "Arpeggio", "Scale", "Strum", "Echo", "Rate", "Octaves" } },
}
local JUNK = { "^bypass$", "^delta$", "^resvd", "^reserved", "midi cc", "^internal", "^param ?%d+$", "^program$", "^%-$", "^$" }

function M.param_name(track, fx, p) return select(2, r.TrackFX_GetParamName(track, fx, p)) end
-- REAPER adds its own bypass, wet and delta after a plugin's parameters.
function M.own_params(track, fx)
  local bypass = r.TrackFX_GetParamFromIdent(track, fx, ":bypass")
  return bypass >= 0 and bypass or r.TrackFX_GetNumParams(track, fx)
end
local function key(track, fx, plugin)
  local ident = (config(track, fx, "fx_ident") or plugin):gsub("^.*[/\\]", "")
  return "knobs_" .. ident:gsub("[^%w%.%-_]", "_")
end
function M.default_knobs(track, fx, plugin)
  local count, out, used = M.own_params(track, fx), {}, {}
  local function take(p) if #out < M.KNOBS and not used[p] then used[p] = true out[#out + 1] = p end end
  for _, f in ipairs(FAVOURITES) do
    if plugin:find(f[1], 1, true) then
      local at = {}
      for p = 0, math.min(count, 300) - 1 do
        local _, ident = r.TrackFX_GetParamIdent(track, fx, p)
        at[M.param_name(track, fx, p)] = p
        local macro = ident:lower():match("macro(%d+)$") -- Rack Manager renames its macros
        if macro then at["Macro " .. tonumber(macro)] = p end
      end
      for _, name in ipairs(f[2]) do if at[name] then take(at[name]) end end
    end
  end
  for p = 0, math.min(count, 300) - 1 do
    if #out == M.KNOBS then break end
    local name, junk = M.param_name(track, fx, p):lower(), false
    for _, pattern in ipairs(JUNK) do junk = junk or name:find(pattern) ~= nil end
    if not junk then take(p) end
  end
  return out
end
-- The parameters shown for a plugin, the same wherever it is used.
function M.knobs(track, e)
  if e.children then return {} end
  local saved = r.GetExtState(SECTION, key(track, e.fx, e.plugin))
  if saved == "" then return M.default_knobs(track, e.fx, e.plugin), false end
  local out, count = {}, r.TrackFX_GetNumParams(track, e.fx)
  for p in saved:gmatch("%d+") do if tonumber(p) < count then out[#out + 1] = tonumber(p) end end
  return out, true
end
function M.save_knobs(track, e, list) r.SetExtState(SECTION, key(track, e.fx, e.plugin), #list > 0 and table.concat(list, ",") or "none", true) end
function M.reset_knobs(track, e) r.DeleteExtState(SECTION, key(track, e.fx, e.plugin), true) end

local MOVERS = { "mod.active", "plink.active" }
function M.modulated(track, fx, p)
  for _, m in ipairs(MOVERS) do if config(track, fx, "param." .. p .. "." .. m) == "1" then return true end end
  return false
end
-- A modulated parameter is moved by its baseline, or the modulation would hide the change.
function M.value(track, fx, p, modulated)
  if modulated then
    local base = tonumber(config(track, fx, "param." .. p .. ".mod.baseline") or "")
    local _, low, high = r.TrackFX_GetParam(track, fx, p)
    if base and high > low then return math.max(0, math.min(1, (base - low) / (high - low))) end
  end
  return r.TrackFX_GetParamNormalized(track, fx, p)
end
function M.set(track, fx, p, share, modulated)
  if modulated then
    local _, low, high = r.TrackFX_GetParam(track, fx, p)
    r.TrackFX_SetNamedConfigParm(track, fx, "param." .. p .. ".mod.baseline", tostring(low + share * (high - low)))
  else r.TrackFX_SetParamNormalized(track, fx, p, share) end
end
-- Ends a change, for automation. REAPER adds the undo step itself, a moment later.
function M.finish(track, fx, p) r.TrackFX_EndParamEdit(track, fx, p) end
function M.is_switch(track, fx, p)
  local ok, _, _, _, toggle = r.TrackFX_GetParameterStepSizes(track, fx, p)
  return ok and toggle
end
function M.edit(track, name, change)
  r.Undo_BeginBlock2(0) change() r.Undo_EndBlock2(0, name, UNDO_FX)
end
return M
