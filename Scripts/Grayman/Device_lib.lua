-- @noindex
-- Device Strip: reads a track's effects, containers included, and moves, copies and sets them.
-- Load with: local L = dofile(script_dir .. "Device_lib.lua")

local r = reaper
local M = {}
M.VERSION = "0.2"
M.KNOBS, M.PAGES = 8, 16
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

-- Pages of controls for plugins whose own order isn't the useful one. The rest follow, unless only is set.
local function numbered(name, from, to) local out = {} for i = from, to do out[#out + 1] = name:format(i) end return out end
local DYNEQ = { "VST3: DynEQ", only = true }
for n = 1, 8 do
  local page = {}
  for i, name in ipairs({ "Frequency", "Gain", "Q", "Range", "Threshold", "Attack", "Release", "State" }) do page[i] = n .. " " .. name end
  DYNEQ[#DYNEQ + 1] = { "Band " .. n, page }
end
local CURVES = { "CurveShaper", only = true }
for n = 1, 4 do
  local page = {}
  for i, name in ipairs({ "Depth", "Offset", "Phase", "Smooth", "Sync length", "Rate", "Playback", "Trigger" }) do page[i] = (n > 1 and "Curve " .. n .. " " or "") .. name end
  CURVES[#CURVES + 1] = { "Curve " .. n, page }
end
DYNEQ[#DYNEQ + 1] = { "Main", { "On", "Output", "Look-ahead" } }
local FAVOURITES = {
  DYNEQ, CURVES,
  { "Rack Manager", { "Macros", numbered("Macro %d", 1, 8) }, only = true },
  { "Envelope Follower", { "Main", { "Attack", "Hold", "Release", "Low cut", "High cut", "Floor", "Ceiling", "On" } }, only = true },
  { "ReaComp", { "Main", { "Threshold", "Ratio", "Attack", "Release", "Knee", "Wet", "Dry", "Pre-comp" } } },
  { "VST3: ModHub", { "Main", { "Scene", "Knob 1", "Knob 2", "Knob 3", "Knob 4", "Knob 5", "Knob 6", "On" } },
    { "Pads", { "Knob 7", "Knob 8", "Knob 1 up/down", "Knob 2 up/down", "Knob 3 up/down", "Knob 4 up/down", "Knob 5 up/down", "Knob 6 up/down" } }, only = true },
  { "ModHub", { "Main", { "Scene select (automatable; MIDI ch16)", "XY X", "XY Y", "LFO 1 Period beats", "LFO 2 Period beats", "LFO 3 Period beats", "LFO 4 Period beats", "Random Period beats" } },
    { "LFO 1 and 2", { "LFO 1 Shape", "LFO 1 Sync", "LFO 1 Rate Hz", "LFO 1 Phase degrees", "LFO 2 Shape", "LFO 2 Sync", "LFO 2 Rate Hz", "LFO 2 Phase degrees" } },
    { "LFO 3 and 4", { "LFO 3 Shape", "LFO 3 Sync", "LFO 3 Rate Hz", "LFO 3 Phase degrees", "LFO 4 Shape", "LFO 4 Sync", "LFO 4 Rate Hz", "LFO 4 Phase degrees" } },
    { "Random, follower", { "Random Rate Hz", "Random Sync", "Random Period beats", "Follower Attack ms", "Follower Release ms", "Follower Gain" } }, only = true },
  { "Note FX", { "Modules", { "Chance", "Chord", "Arpeggio", "Scale", "Strum", "Echo", "Rate", "Octaves" } },
    { "Arpeggio", { "Order", "Rate", "Steps", "Octaves", "Swing", "Length", "Start", "Latch" } },
    { "Chance", { "Notes that play", "Chance applies to", "Vary velocity", "Pattern of bars" } },
    { "Chord", { "Chord note 1", "Chord note 2", "Chord note 3", "Chord note 4", "Chord note 5", "Inversion", "Added notes", "Chord steps" } },
    { "Strum, echo", { "Strum direction", "Time between notes", "Fade", "Echo time", "Echoes", "Echo level", "Echo shift" } },
    { "Scale", { "Key", "Own root", "Own scale", "Other notes" } }, only = true },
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
-- A name for a page from the words its controls share, such as "Band 2".
local function page_name(names, number)
  if #names > 1 then
    local words = {}
    for w in names[1]:gmatch("[%w%.]+") do words[#words + 1] = w end
    local shared = {}
    for _, w in ipairs(words) do
      local all = true
      for _, n in ipairs(names) do all = all and (" " .. n:gsub("[^%w%.]+", " ") .. " "):find(" " .. w .. " ", 1, true) ~= nil end
      if all then shared[#shared + 1] = w end
    end
    local name = table.concat(shared, " ")
    if #name >= 3 then return name end
  end
  return number == 1 and "Main" or "Page " .. number
end
-- Pages of { name, list of parameters }
function M.default_pages(track, fx, plugin)
  local count, pages, used, only = math.min(M.own_params(track, fx), 300), {}, {}, false
  for _, f in ipairs(FAVOURITES) do
    if plugin:find(f[1], 1, true) then
      local at = {}
      for p = 0, count - 1 do
        local name, _, ident = M.param_name(track, fx, p), r.TrackFX_GetParamIdent(track, fx, p)
        at[name] = at[name] or p
        local macro = ident:lower():match("macro(%d+)$") -- Rack Manager renames its macros
        if macro then at["Macro " .. tonumber(macro)] = p end
      end
      for i = 2, #f do
        local list = {}
        for _, name in ipairs(f[i][2]) do if at[name] then list[#list + 1] = at[name] used[at[name]] = true end end
        if #list > 0 then pages[#pages + 1] = { name = f[i][1], list = list } end
      end
      only = f.only and #pages > 0
    end
  end
  if only then return pages end
  local list, names = {}, {}
  local function close()
    if #list > 0 and #pages < M.PAGES then pages[#pages + 1] = { name = page_name(names, #pages + 1), list = list } end
    list, names = {}, {}
  end
  for p = 0, count - 1 do
    local name = M.param_name(track, fx, p)
    local junk = used[p] or false
    for _, pattern in ipairs(JUNK) do junk = junk or name:lower():find(pattern) ~= nil end
    if not junk then
      list[#list + 1], names[#names + 1] = p, name
      if #list == M.KNOBS then close() end
    end
  end
  close()
  if #pages == 0 then pages[1] = { name = "Main", list = {} } end
  return pages
end
-- The pages for a plugin, the same wherever it is used, and whether they were chosen by hand.
-- Saved as "name|1,2,3;name|4,5". Version 0.1 saved one list, without a name.
function M.pages(track, e)
  if e.children then return { { name = "", list = {} } }, false end
  local saved = r.GetExtState(SECTION, key(track, e.fx, e.plugin))
  if saved == "" then return M.default_pages(track, e.fx, e.plugin), false end
  local pages, count = {}, r.TrackFX_GetNumParams(track, e.fx)
  for part in saved:gmatch("[^;]+") do
    local name, numbers = part:match("^(.-)|(.*)$")
    local list = {}
    for p in (numbers or part):gmatch("%d+") do if tonumber(p) < count and #list < M.KNOBS then list[#list + 1] = tonumber(p) end end
    pages[#pages + 1] = { name = name or "Main", list = list }
  end
  return pages, true
end
function M.clean_name(name) return (name:gsub("[|;\r\n]", " "):gsub("^%s+", ""):gsub("%s+$", "")) end
function M.save_pages(track, e, pages)
  local out = {}
  for i, p in ipairs(pages) do local name = M.clean_name(p.name) out[i] = (name ~= "" and name or "Page " .. i) .. "|" .. table.concat(p.list, ",") end
  r.SetExtState(SECTION, key(track, e.fx, e.plugin), table.concat(out, ";"), true)
end
function M.reset_pages(track, e) r.DeleteExtState(SECTION, key(track, e.fx, e.plugin), true) end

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
