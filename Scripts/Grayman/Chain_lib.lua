-- @noindex
-- Changes a track's chain for the Chain Editor, keeping its parallel paths in order.
-- Load with: local K = dofile(script_dir .. "Chain_lib.lua")(D), where D is Device_lib.lua. Effects are entries from D.read().
-- A list of effects runs in steps. Most steps are one effect. A step of several is a set of parallel paths.

local r = reaper
local K = {}
local UNDO_FX = 2
local TAP = "Level Tap (used by the Chain Editor)"

-- { { entry }, { entry, entry }, ... }
function K.steps(list)
  local out = {}
  for i, e in ipairs(list) do
    if e.parallel and i > 1 then local s = out[#out] s[#s + 1] = e else out[#out + 1] = { e } end
  end
  return out
end
-- A multiband is a container with a splitter, a container for each band and a joiner. All four bands are always there, so
-- what is in a band stays when fewer are used.
K.MULTIBAND = "@multiband" -- what to give K.add
K.BANDS = 4
local SPLITTER, JOINER = "Band Splitter", "Band Joiner"
K.PARAM = { count = 0, phase = 16, connected = 17, split = function(n) return n end, level = function(b) return 1 + b * 3 end, mute = function(b) return 2 + b * 3 end, solo = function(b) return 3 + b * 3 end }
-- { box, splitter, joiner, bands } for a multiband's container, or nil
function K.multi(e)
  local c = e.children
  if not c or #c ~= K.BANDS + 2 or not c[1].plugin:find(SPLITTER, 1, true) or not c[#c].plugin:find(JOINER, 1, true) then return nil end
  local m = { box = e, splitter = c[1], joiner = c[#c], bands = {} }
  for b = 1, K.BANDS do m.bands[b] = c[b + 1] if not c[b + 1].children then return nil end end
  return m
end
-- "splitter", "joiner" or "band" and its number, for the parts of a multiband, which have to stay where they are
function K.part(e)
  local m = e.list.holder and K.multi(e.list.holder.entry)
  if not m then return nil end
  if e == m.splitter then return "splitter" elseif e == m.joiner then return "joiner" end
  return "band", e.pos, m
end
-- The frequencies it splits at, in order and with room between them, as the splitter itself does it
function K.tidy(splits, count)
  local out = {}
  for i = 1, 3 do out[i] = math.max(i > 1 and out[i - 1] * 1.12 or 20, math.min(splits[i], 20000 / 1.12 ^ math.max(0, count - 1 - i))) end
  return out
end
function K.band_name(b, count) return ({ { "Low", "High" }, { "Low", "Mid", "High" }, { "Low", "Low mid", "High mid", "High" } })[count - 1][b] end
function K.is_tap(e) return e.plugin:find(TAP, 1, true) ~= nil end

if not r then return function() return K end end
return function(D)
  local function config(track, fx, key, value)
    if value then return r.TrackFX_SetNamedConfigParm(track, fx, key, value) end
    local ok, v = r.TrackFX_GetNamedConfigParm(track, fx, key)
    return ok and v or nil
  end

  -- REAPER marks an effect as "beside the one before it", and the mark goes with it wherever it moves. So the marks are
  -- noted before a change, and put right after it.
  local function roles(track)
    local out = {}
    local function look(list)
      for n, step in ipairs(K.steps(list)) do
        for i, e in ipairs(step) do
          out[e.guid] = { step = tostring(list.holder and list.holder.entry.guid) .. n, first = i == 1, mode = config(track, e.fx, "parallel") or "0" }
          if e.children then look(e.children) end
        end
      end
    end
    look(D.read(track))
    return out
  end
  -- given: a role for each effect that is new or has moved: a step's name to join, or false for a step of its own
  local function put_right(track, before, given)
    local function look(list)
      local last
      for i, e in ipairs(list) do
        local role = before[e.guid]
        local step = role and role.step
        if given[e.guid] ~= nil then step = given[e.guid] end
        local own = config(track, e.fx, "parallel") or "0"
        local new = not role and given[e.guid] == nil -- came along inside something, so its mark is right
        if new then step = own ~= "0" and last or {} end
        local beside = i > 1 and step and step == last
        local mode = new and own or beside and (role and role.mode ~= "0" and role.mode or "1") or "0"
        if (config(track, e.fx, "parallel") or "0") ~= mode then config(track, e.fx, "parallel", mode) end
        last = step or {}
        if e.children then look(e.children) end
      end
    end
    look(D.read(track))
  end
  K.roles = roles

  local depth = 0
  local function change(track, name, job)
    depth = depth + 1
    if depth == 1 then r.PreventUIRefresh(1) r.Undo_BeginBlock2(0) end
    local levels = depth == 1 and K.levels_on(track)
    local ok, result = xpcall(job, debug.traceback)
    if levels and ok and K.levels_on(track) then K.fit_levels(track, true) end
    depth = depth - 1
    if depth == 0 then r.Undo_EndBlock2(0, name, UNDO_FX) r.PreventUIRefresh(-1) end
    if not ok then error(result, 0) end
    return result
  end
  K.change = change

  -- Where something can go:
  --   { holder = container's guid or nil, step = n }   a step of its own after step n, 0 for the start
  --   { beside = guid }                                a parallel path next to an effect
  local function list_of(track, guid)
    local all = D.read(track)
    if not guid then return all end
    local e = D.find(all, guid)
    return e and e.children
  end
  -- Moves effects that are already on the track, by guid, to a place. Returns whether it could.
  local function put(track, guids, place, before)
    local given, moved = {}, false
    do -- the parts of a multiband stay as they are
      local at = D.find(D.read(track), place.beside or place.holder or "")
      if at and (place.beside and K.part(at) or not place.beside and K.multi(at)) then return false end
    end
    local target_step, after = false, nil
    if place.beside then
      if not before[place.beside] then return false end
      target_step, after = before[place.beside].step, place.beside
    else
      local list = list_of(track, place.holder)
      if not list then return false end
      local steps, left = {}, {}
      for _, g in ipairs(guids) do left[g] = true end
      for i, e in ipairs(list) do -- by where they were, because the new ones may be here already
        local role = before[e.guid]
        if role and not K.is_tap(e) then
          if #steps == 0 or steps[#steps].name ~= role.step then steps[#steps + 1] = { name = role.step } end
          if not left[e.guid] then steps[#steps].last = e.guid end
        end
      end
      for i = 1, math.min(place.step, #steps) do after = steps[i].last or after end
    end
    for _, g in ipairs(guids) do
      local all = D.read(track)
      local e = D.find(all, g)
      if not e then return moved end
      local list, gap
      if after then local a = D.find(all, after) list, gap = a.list, a.pos + 1
      elseif place.holder then local h = D.find(all, place.holder) list, gap = h and h.children, 0
      else list, gap = all, 0 end
      if not list then return moved end
      if D.can_drop(e, list, gap) then D.drop(track, e, list, gap) end
      given[g], after, moved = target_step, g, true
    end
    put_right(track, before, given)
    return moved
  end

  function K.move(track, entry, place)
    if place.beside == entry.guid or K.part(entry) then return false end
    if entry.children then -- not into itself
      local inside = false
      D.each(entry.children, function(c) inside = inside or c.guid == place.beside or c.guid == place.holder end)
      if inside or place.holder == entry.guid then return false end
    end
    return change(track, "Move " .. D.short_name(entry.name), function() return put(track, { entry.guid }, place, roles(track)) end)
  end
  -- Puts a multiband at the end of the track's chain, with everything connected. Returns whether it could.
  local function build_multiband(track)
    local at = r.TrackFX_GetCount(track)
    local function fail(why) while r.TrackFX_GetCount(track) > at do r.TrackFX_Delete(track, r.TrackFX_GetCount(track) - 1) end K.problem = why return false end
    if r.TrackFX_AddByName(track, "Container", false, -1) < 0 then return fail("This needs REAPER 7 or newer") end
    config(track, at, "container_nch", "16")
    local box = r.TrackFX_GetFXGUID(track, at)
    local function into(name)
      local fx = r.TrackFX_AddByName(track, name, false, -1)
      if fx < 0 then return false end
      r.TrackFX_Show(track, fx, 2)
      local all = D.read(track)
      local list = D.find(all, box).children
      D.drop(track, all[#all], list, #list)
      return true
    end
    if not into("VST3:Band Splitter") then return fail("Band Splitter.vst3 isn't installed") end
    for _ = 1, K.BANDS do into("Container") end
    if not into("JS:Grayman/Band_Joiner.jsfx") then return fail("Band_Joiner.jsfx isn't installed in Effects/Grayman") end
    local m = K.multi(D.find(D.read(track), box))
    if not m then return fail("The multiband couldn't be put together") end
    -- Each band has two channels of its own. Channels 9 to 12 take the levels from the splitter to the joiner.
    for pin = 0, 11 do
      r.TrackFX_SetPinMappings(track, m.splitter.fx, 1, pin, 1 << pin, 0)
      r.TrackFX_SetPinMappings(track, m.joiner.fx, 0, pin, 1 << pin, 0)
    end
    for b, e in ipairs(m.bands) do
      r.TrackFX_SetNamedConfigParm(track, e.fx, "renamed_name", "Band " .. b)
      for pin = 0, 1 do for side = 0, 1 do r.TrackFX_SetPinMappings(track, e.fx, side, pin, 1 << (b * 2 - 2 + pin), 0) end end
    end
    r.TrackFX_SetNamedConfigParm(track, m.box.fx, "renamed_name", "Multiband")
    r.TrackFX_SetParam(track, m.splitter.fx, K.PARAM.connected, 1)
    return true
  end
  -- Adds a plugin or a saved chain, by what REAPER calls it. Returns the guids of what was added.
  function K.add(track, what, place, name)
    return change(track, "Add " .. (name or what), function()
      local before, count = roles(track), r.TrackFX_GetCount(track)
      K.problem = nil
      if what == K.MULTIBAND then build_multiband(track) else r.TrackFX_AddByName(track, what, false, -1) end
      local new, marks = {}, {}
      for fx = count, r.TrackFX_GetCount(track) - 1 do
        r.TrackFX_Show(track, fx, 2) -- REAPER may open its window
        new[#new + 1] = r.TrackFX_GetFXGUID(track, fx)
        marks[fx - count + 1] = config(track, fx, "parallel") or "0"
      end
      if #new == 0 then return nil end
      if place then
        put(track, new, place, before)
        if #new > 1 and not place.beside then -- a chain keeps its own parallel paths
          local all = D.read(track)
          for i, g in ipairs(new) do local e = D.find(all, g) if e and i > 1 then config(track, e.fx, "parallel", marks[i]) end end
        end
      end
      return new
    end)
  end
  function K.remove(track, entry, name)
    if K.part(entry) then return end
    change(track, name or "Remove " .. D.short_name(entry.name), function()
      local before = roles(track)
      r.TrackFX_Delete(track, entry.fx)
      put_right(track, before, {})
    end)
  end
  function K.duplicate(track, entry)
    return change(track, "Duplicate " .. D.short_name(entry.name), function()
      local before = roles(track)
      local gap = entry.pos + 1
      for _, e in ipairs(entry.list) do if e.pos >= gap and before[e.guid].step == before[entry.guid].step then gap = e.pos + 1 end end
      D.drop(track, entry, entry.list, gap, true)
      local list = list_of(track, entry.list.holder and entry.list.holder.entry.guid)
      local new = list and list[gap + 1]
      if not new or before[new.guid] then return nil end
      put_right(track, before, { [new.guid] = false })
      return new.guid
    end)
  end
  -- Puts another plugin or chain in an effect's place: same step, on or off, and as much of it mixed in.
  function K.replace(track, entry, what, name)
    return change(track, "Replace " .. D.short_name(entry.name) .. " with " .. (name or what), function()
      local wet = r.TrackFX_GetParamFromIdent(track, entry.fx, ":wet")
      local mix, on = wet >= 0 and r.TrackFX_GetParamNormalized(track, entry.fx, wet) or 1, r.TrackFX_GetEnabled(track, entry.fx)
      local new = K.add(track, what, { beside = entry.guid }, name)
      if not new then return nil end
      local before = roles(track)
      local all = D.read(track)
      for i, g in ipairs(new) do
        local e = D.find(all, g)
        r.TrackFX_SetEnabled(track, e.fx, on)
        local p = r.TrackFX_GetParamFromIdent(track, e.fx, ":wet")
        if #new == 1 and mix < 1 and p >= 0 then r.TrackFX_SetParamNormalized(track, e.fx, p, mix) end
      end
      r.TrackFX_Delete(track, D.find(all, entry.guid).fx)
      -- Several in place of one run one after another, unless they had to share a step with others
      local given, others = {}, false
      for g, role in pairs(before) do if role.step == before[entry.guid].step and g ~= entry.guid then local own = false for _, n in ipairs(new) do own = own or n == g end others = others or not own end end
      if not others then for _, g in ipairs(new) do given[g] = false end end
      put_right(track, before, given)
      return new
    end)
  end
  -- How many bands a multiband uses now
  function K.band_count(track, m) return math.max(2, math.min(K.BANDS, math.floor(r.TrackFX_GetParamNormalized(track, m.splitter.fx, K.PARAM.count) * 2 + 2.5))) end
  -- Puts a multiband in an effect's place, with the effect in each band that is used.
  function K.split_up(track, entry)
    if K.multi(entry) or K.part(entry) then return nil end
    return change(track, "Split " .. D.short_name(entry.name) .. " into bands", function()
      local new = K.add(track, K.MULTIBAND, { beside = entry.guid })
      if not new then return nil end
      local function now() local all = D.read(track) return K.multi(D.find(all, new[1])), D.find(all, entry.guid) end
      local m, e = now()
      for b = 2, K.band_count(track, m) do m, e = now() D.drop(track, e, m.bands[b].children, 0, true) end
      m, e = now()
      K.move(track, e, { holder = m.bands[1].guid, step = 0 })
      for b = 1, K.BANDS do -- the first one in a list has nothing to run beside
        local first = now().bands[b].children[1]
        if first and first.parallel then config(track, first.fx, "parallel", "0") end
      end
      return new[1]
    end)
  end
  -- Adds a copy of an effect in a band at the end of the other bands that are used.
  function K.copy_to_bands(track, entry)
    local band = entry.list.holder and entry.list.holder.entry
    if not band then return false end
    local what, at, m = K.part(band)
    if what ~= "band" then return false end
    return change(track, "Copy " .. D.short_name(entry.name) .. " to the other bands", function()
      for b = 1, K.band_count(track, m) do
        if b ~= at then
          local all = D.read(track)
          local list = K.multi(D.find(all, m.box.guid)).bands[b].children
          D.drop(track, D.find(all, entry.guid), list, #list, true)
          list = K.multi(D.find(D.read(track), m.box.guid)).bands[b].children
          if list[#list].parallel then config(track, list[#list].fx, "parallel", "0") end
        end
      end
      return true
    end)
  end
  -- Takes a multiband away and leaves its effects in the chain, one band after another.
  function K.unsplit(track, entry)
    return change(track, "Take the bands away", function()
      local mode, after, first = config(track, entry.fx, "parallel") or "0", entry.guid, true
      for b = 1, K.BANDS do
        local count = #K.multi(D.find(D.read(track), entry.guid)).bands[b].children
        for n = 1, count do
          local all = D.read(track)
          local e, a = K.multi(D.find(all, entry.guid)).bands[b].children[1], D.find(all, after)
          local own = config(track, e.fx, "parallel") or "0"
          D.drop(track, e, a.list, a.pos + 1)
          config(track, D.find(D.read(track), e.guid).fx, "parallel", first and mode or n == 1 and "0" or own)
          after, first = e.guid, false
        end
      end
      local before = roles(track)
      r.TrackFX_Delete(track, D.find(D.read(track), entry.guid).fx)
      put_right(track, before, {})
      return true
    end)
  end
  function K.clear_band(track, entry)
    return change(track, "Empty a band", function() for _ = 1, #entry.children do r.TrackFX_Delete(track, D.find(D.read(track), entry.guid).children[1].fx) end end)
  end

  -- Puts effects of one list, from the first to the last given, in a container of their own.
  function K.wrap(track, entries)
    return change(track, "Put in a container", function()
      local before = roles(track)
      local new = K.add(track, "Container", { beside = entries[#entries].guid })
      if not new then return nil end
      local box = new[1]
      local given = { [box] = #entries == 1 and before[entries[1].guid].step or false }
      local after
      for _, e in ipairs(entries) do
        local all = D.read(track)
        local one, holder = D.find(all, e.guid), D.find(all, box)
        D.drop(track, one, holder.children, after and D.find(all, after).pos + 1 or 0)
        after = e.guid
      end
      put_right(track, before, given)
      return box
    end)
  end
  -- Runs an effect after the ones it was beside, or beside the step before it.
  function K.beside_previous(track, entry)
    local steps = K.steps(entry.list)
    for i, step in ipairs(steps) do
      if step[1] == entry and #step == 1 and i > 1 then return change(track, "Run beside " .. D.short_name(steps[i - 1][1].name), function() config(track, entry.fx, "parallel", "1") return true end) end
    end
    return false
  end
  function K.after_its_step(track, entry)
    for i, step in ipairs(K.steps(entry.list)) do
      for _, e in ipairs(step) do if e == entry and #step > 1 then return K.move(track, entry, { holder = entry.list.holder and entry.list.holder.entry.guid, step = i }) end end
    end
    return false
  end

  -- -------------------------------------------------------- saving a chain ---

  -- The text of the track's chain, or of one container, the way REAPER saves chains
  function K.chain_text(chunk, guid)
    local lines, inside, level, out = {}, false, 0, {}
    for line in chunk:gmatch("[^\r\n]+") do
      if not inside then inside = line:match("^%s*<FXCHAIN%s*$") ~= nil
      else
        if line:match("^%s*<") then level = level + 1 elseif line:match("^%s*>%s*$") then level = level - 1 if level < 0 then break end end
        lines[#lines + 1] = line
      end
    end
    local skip, first, last = 0, 1, #lines
    if guid then -- from the container's BYPASS line to the lines after it
      local from
      for i, line in ipairs(lines) do
        if line:match("^%s*BYPASS ") then from = nil end
        if line:match("^%s*<CONTAINER") and not from then
          local depth, stop = 0, #lines
          for k = i, #lines do
            if lines[k]:match("^%s*<") then depth = depth + 1 elseif lines[k]:match("^%s*>%s*$") then depth = depth - 1 if depth == 0 then stop = k break end end
          end
          for k = stop + 1, #lines do
            if lines[k]:match("^%s*BYPASS ") or lines[k]:match("^%s*<[^P]") then break end
            if lines[k]:find(guid, 1, true) then
              first, last = i, stop
              while first > 1 and not lines[first]:match("^%s*BYPASS ") do first = first - 1 end
              break
            end
          end
          if last ~= #lines or first ~= 1 then break end
        end
      end
      if first == 1 and last == #lines then return nil end
    end
    local tap = {} -- the lines of level taps, each from its BYPASS line to the next
    local start = first
    for i = first, last do
      if lines[i]:match("^BYPASS ") then start = i end
      if lines[i]:match("^<JS ") and lines[i]:find("Level_Tap", 1, true) then
        for k = start, last do if k > i and lines[k]:match("^BYPASS ") then break end tap[k] = true end
      end
    end
    for i = first, last do
      local line = lines[i]
      if tap[i] then goto next_line end
      if skip > 0 then
        if line:match("^%s*<") then skip = skip + 1 elseif line:match("^%s*>%s*$") then skip = skip - 1 end
      elseif line:match("^%s*<PARMENV") then skip = 1 -- the song's automation stays with the song
      elseif not (line:match("^%s*WNDRECT") or line:match("^%s*SHOW ") or line:match("^%s*LASTSEL") or line:match("^%s*DOCKED") or line:match("^%s*FXID ") or line:match("^%s*FLOATPOS") or line:match("^%s*FLOAT ")) then out[#out + 1] = line end
      ::next_line::
    end
    if guid then out[#out + 1] = "WAK 0 0" end
    return #out > 0 and table.concat(out, "\n") .. "\n" or nil
  end
  function K.save_chain(track, name, guid)
    local _, chunk = r.GetTrackStateChunk(track, "", false)
    local text = K.chain_text(chunk, guid)
    if not text then return nil, "There is nothing to save" end
    local folder = r.GetResourcePath() .. "/FXChains"
    local sub = name:match("^(.*)/[^/]*$")
    r.RecursiveCreateDirectory(folder .. (sub and "/" .. sub or ""), 0)
    local path = folder .. "/" .. name .. ".RfxChain"
    local f = io.open(path, "wb")
    if not f then return nil, "REAPER's FXChains folder can't be written to" end
    f:write(text) f:close()
    return path
  end
  function K.clean_name(name) return (name:gsub('[\\:*?"<>|\r\n]', " "):gsub("%.%.+", " "):gsub("^[%s/]+", ""):gsub("[%s/]+$", "")) end

  -- ------------------------------------------------- levels between steps ---
  -- A small effect after each step tells how loud it is there. They change nothing and go away with the display.

  r.gmem_attach("GraymanChainLevels")
  function K.levels_on(track) for _, e in ipairs(D.read(track)) do if K.is_tap(e) then return true end end return false end
  -- Makes sure there is a tap at the start and after each step. Returns false if that effect isn't installed.
  function K.fit_levels(track, on)
    local all = D.read(track)
    if on and K.levels_fit(all) then return true end
    for i = #all, 1, -1 do if K.is_tap(all[i]) then r.TrackFX_Delete(track, all[i].fx) end end
    if not on then return true end
    local steps = K.steps(D.read(track))
    for n = #steps, 0, -1 do
      local at = n == 0 and 0 or steps[n][#steps[n]].pos + 1
      local fx = r.TrackFX_AddByName(track, "JS:Grayman/Level_Tap.jsfx", false, -1000 - at)
      if fx < 0 then return false end
      r.TrackFX_Show(track, fx, 2)
      r.TrackFX_SetParam(track, fx, 0, n) config(track, fx, "parallel", "0")
      r.gmem_write(n * 2, 0)
    end
    return true
  end
  -- REAPER always makes a step to undo for these, so it gets a name
  function K.set_levels(track, on) return change(track, on and "Show levels in the chain" or "Hide levels in the chain", function() return K.fit_levels(track, on) end) end
  -- Are the taps where they should be?
  function K.levels_fit(list)
    local steps = K.steps(list)
    if #steps % 2 == 0 then return false end
    for i, s in ipairs(steps) do if (i % 2 == 1) ~= (#s == 1 and K.is_tap(s[1])) then return false end end
    return true
  end
  function K.level(n) -- the loudest since the last time it was asked
    local v = r.gmem_read(n * 2)
    r.gmem_write(n * 2, 0)
    return v
  end
  return K
end
