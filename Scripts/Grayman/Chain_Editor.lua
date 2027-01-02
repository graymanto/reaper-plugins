-- @description Chain Editor: a plugin browser, and the selected track's effects as connected nodes
-- @author Graham
-- @version 0.2.1
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Finds plugins and saved chains quickly, and shows the track's chain with its parallel paths. Drag to add, reorder, route and replace.
-- @provides
--   Browser_lib.lua
--   Chain_lib.lua
--   Device_lib.lua
--   Suite_ui.lua

local r = reaper
local TITLE = "Chain Editor"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local D = dofile(dir .. "Device_lib.lua")
local K = dofile(dir .. "Chain_lib.lua")(D)
local B = dofile(dir .. "Browser_lib.lua")
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip, line, dot = U.alpha, U.box, U.label, U.button, U.area, U.tip, U.line, U.dot
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)
r.set_action_options(1 | 4) -- running it again closes it, and the action shows as on

local SIDE, QUICK, ROW, HEADING = 312, 142, 40, 30
local NODE_W, NODE_H, GAP_X, GAP_Y, PAD, TOP = 152, 52, 46, 14, 16, 28 -- the graph, before zooming
local KINDS = { { "all", "All" }, { "instrument", "Instruments" }, { "effect", "Effects" }, { "chain", "Chains" } }
local S = { search = "", kind = "all", change = -1, read = 0, picked = {}, page = {}, pan_x = 0, pan_y = 0, zoom = 1, auto = true, held = {}, rows = {}, at = 1 }
local G, nodes, gaps, wires, multis = {}, {}, {}, {}, {}
local LANE = { 0x6AC8B2FF, 0xD9A26DFF, 0x82A9DEFF, 0xB39CDBFF } -- a colour for each band, as in the splitter's own window
local COLUMN_GAP, ENDS = 44, 56 -- running down: between columns, and room for In and Out
local SETTINGS = "GraymanChainEditor"
S.down = r.GetExtState(SETTINGS, "down") == "1"

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end
local function later(job) S.later = job end
local function mine(item) S.mine[item.key] = S.mine[item.key] or {} return S.mine[item.key] end
local function keep() if not B.save_mine(S.mine) then say("Favourites and tags couldn't be saved", true) end S.stale = true end

-- ----------------------------------------------------------------- reading ---

local function load_chains() -- plugins stay as they are
  local list = {}
  for _, i in ipairs(S.items) do if i.kind ~= "chain" and not i.builtin then list[#list + 1] = i end end
  for _, i in ipairs(B.read_chains()) do list[#list + 1] = i end
  list[#list + 1] = { key = "builtin|multiband", name = "Multiband", maker = "Different effects for low and high", kind = "effect", types = { "Tools" }, date = 0, inside = { "Band splitter", "Crossover" }, formats = { { format = "Chain Editor", add = K.MULTIBAND } }, builtin = true }
  list.by_ident = S.items.by_ident
  S.items, S.stale = list, true
end
local function load()
  if S.items then return end
  S.loader = S.loader or B.loader()
  local items, count = S.loader()
  S.loaded = count
  if not items then return end
  S.items, S.mine = items, B.load_mine()
  if B.catch_up(items, S.mine) then B.save_mine(S.mine) end
  load_chains()
end

local function real(list) -- without the level taps
  local out = {}
  for _, e in ipairs(list) do if not K.is_tap(e) then out[#out + 1] = e end end
  return out
end
local function find(guid) return guid and S.list and D.find(S.list, guid) end
local function rescan()
  local track = S.locked and D.valid(S.locked) and S.locked or nil
  if S.locked and not track then S.locked = nil end
  track = track or r.GetSelectedTrack2(0, 0, true)
  local change, now = r.GetProjectStateChangeCount(0), r.time_precise()
  if track ~= S.track then
    if S.levels and S.track and D.valid(S.track) then K.set_levels(S.track, false) if track then K.set_levels(track, true) end end
    S.track, S.force, S.picked, S.main, S.drag, S.trial, S.auto, S.held = track, true, {}, nil, nil, nil, true, {}
  end
  if not track then S.list = nil return end
  if S.force or change ~= S.change or now - S.read > 1 then
    S.list, S.change, S.read, S.force = D.read(track), change, now, false
    S.levels = K.levels_on(track)
    if S.levels and not K.levels_fit(S.list) and not S.drag then K.set_levels(track, true) S.list = D.read(track) end -- changed outside this window
    for guid in pairs(S.picked) do if not find(guid) then S.picked[guid] = nil end end
    if S.main and not find(S.main) then S.main = nil end
    if S.trial and not find(S.trial.guid) then S.trial = nil end
    S.quick = nil
  end
end

-- ---------------------------------------------------------------- changing ---

local function used(item) local m = mine(item) m.count, m.last = (m.count or 0) + 1, os.time() keep() end
local function pick(guid) S.picked, S.main, S.quick = guid and { [guid] = true } or {}, guid, nil end
local function added(new, item)
  S.force = true
  if not new then say(K.problem or item.name .. " couldn't be added", true) return end
  pick(new[#new])
  return true
end
-- After the chosen effect, or at the end
local function next_place()
  local e = find(S.main)
  if not e then return { step = 1e6 } end
  if K.part(e) == "band" then return { holder = e.guid, step = 1e6 } end
  local list = real(e.list)
  for n, step in ipairs(K.steps(list)) do for _, x in ipairs(step) do if x == e then return { holder = e.list.holder and e.list.holder.entry.guid, step = n } end end end
end
local function what(item, format) return (format or item.formats[1]).add end
local function add(item, place, format)
  if not S.track then say("Select a track first", true) return end
  if added(K.add(S.track, what(item, format), place or next_place(), item.name), item) then used(item) end
end
local function replace(item, guid)
  local e = find(guid)
  if e and added(K.replace(S.track, e, what(item), item.name), item) then used(item) end
end
-- Trying: the effect is really there, and one click keeps it or takes it away again.
local function try(item)
  if not S.track then say("Select a track first", true) return end
  local t = S.trial
  if t then
    local e = find(t.guid)
    local new = e and K.replace(S.track, e, what(item), item.name)
    if not added(new, item) then return end
    t.guid, t.item = new[1], item
    for i = 2, #new do t.more = t.more or {} t.more[#t.more + 1] = new[i] end
    return
  end
  local old = find(S.main)
  local new = K.add(S.track, what(item), next_place(), item.name)
  if not added(new, item) then return end
  t = { guid = new[1], item = item, old = old and not old.children and old.guid, more = {} }
  for i = 2, #new do t.more[#t.more + 1] = new[i] end
  S.trial = t
end
local function end_trial(kept)
  local t = S.trial
  S.trial, S.force = nil, true
  if not t then return end
  local e, old = find(t.guid), t.instead and find(t.old)
  if kept then
    if old then K.remove(S.track, old) end
    used(t.item) pick(t.guid)
  elseif e then
    K.change(S.track, "Stop trying " .. t.item.name, function()
      for _, g in ipairs(t.more) do local x = D.find(D.read(S.track), g) if x then K.remove(S.track, x) end end
      K.remove(S.track, D.find(D.read(S.track), t.guid))
      local back = t.instead and D.find(D.read(S.track), t.old)
      if back then r.TrackFX_SetEnabled(S.track, back.fx, true) end
    end)
    pick(t.old and find(t.old) and t.old or nil)
  end
end
local function trial_instead()
  local t, track = S.trial, S.track
  local old = find(t.old)
  if not old then return end
  t.instead = not t.instead
  K.change(track, (t.instead and "Bypass " or "Enable ") .. D.short_name(old.name), function()
    r.TrackFX_SetEnabled(track, old.fx, not t.instead)
    -- One of several parallel paths is replaced where it is
    local several = false
    for _, step in ipairs(K.steps(real(old.list))) do for _, e in ipairs(step) do if e == old then several = #step > 1 end end end
    if t.instead and several then t.beside = K.move(track, find(t.guid), { beside = t.old })
    elseif t.beside then t.beside = nil K.after_its_step(track, D.find(D.read(track), t.guid)) end
  end)
  S.force = true
end

local function picked() local list = {} if S.list then D.each(S.list, function(e) if S.picked[e.guid] then list[#list + 1] = e end end) end return list end
local function remove_picked()
  local list = picked()
  if #list == 1 and K.part(list[1]) then say("A band can't be removed. Use fewer bands, or right-click it to empty it.", true) return end
  if #list == 0 then return end
  K.change(S.track, #list == 1 and "Remove " .. D.short_name(list[1].name) or "Remove " .. #list .. " effects", function()
    for _, e in ipairs(list) do local now = D.find(D.read(S.track), e.guid) if now then K.remove(S.track, now) end end
  end)
  pick(nil) S.force = true
end
local function wrap(entries)
  local first = entries[1]
  for _, e in ipairs(entries) do if e.list ~= first.list then say("Choose effects that are side by side", true) return end end
  table.sort(entries, function(a, b) return a.pos < b.pos end)
  local guid = K.wrap(S.track, entries)
  if guid then pick(guid) S.force = true end
end
local function save(guid)
  local e = find(guid)
  local ok, name = r.GetUserInputs(guid and "Save container as a chain" or "Save chain", 1, "Name, or folder/name,extrawidth=200,separator=|", e and e.name ~= "Container" and D.short_name(e.name) or "")
  if not ok then return end
  name = K.clean_name(name)
  if name == "" then return end
  if r.file_exists(r.GetResourcePath() .. "/FXChains/" .. name .. ".RfxChain") and r.MB("There is already a chain called " .. name .. ".\n\nReplace it?", TITLE, 4) ~= 6 then return end
  local path, why = K.save_chain(S.track, name, guid)
  if path then say("Saved " .. name) load_chains() else say(why, true) end
end

-- ------------------------------------------------------------------ popups ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function item(text, action, on, enabled) if ImGui.MenuItem(ctx, text, nil, on or false, enabled ~= false) then later(action) end end
local function menu_button(id, x, y, w, text, help, contents, kind)
  if button(id, x, y, w, 26, "", kind, help) then ImGui.OpenPopup(ctx, id .. "menu") end
  label(x + 9, y + 6, text, F.small, kind == "accent" and C.accent or C.text, w - 28)
  U.chevron(x + w - 13, y + 13, kind == "accent" and C.accent or C.muted)
  popup(id .. "menu", contents)
end

local function edit_tags(i)
  local ok, text = r.GetUserInputs("Tags for " .. i.name, 1, "With commas between,extrawidth=220,separator=|", table.concat(mine(i).tags or {}, ", "))
  if not ok then return end
  local list, seen = {}, {}
  for word in text:gmatch("[^,]+") do local t = word:gsub("^%s+", ""):gsub("%s+$", "") if t ~= "" and not seen[t:lower()] then seen[t:lower()] = true list[#list + 1] = t end end
  mine(i).tags = list keep()
end
local function star(i) local m = mine(i) m.favourite = not m.favourite keep() end
local function row_menu()
  local i = S.menu_item
  if not i then return end
  ImGui.TextDisabled(ctx, i.name)
  local e = find(S.main)
  item(e and "Add after " .. D.short_name(e.name) or "Add", function() add(i) end, false, S.track ~= nil)
  item("Add beside " .. (e and D.short_name(e.name) or "the chosen effect"), function() add(i, { beside = S.main }) end, false, e ~= nil)
  item("Replace " .. (e and D.short_name(e.name) or "the chosen effect"), function() replace(i, S.main) end, false, e ~= nil)
  item("Try it", function() try(i) end, false, S.track ~= nil)
  if #i.formats > 1 and ImGui.BeginMenu(ctx, "Add as") then
    for n, f in ipairs(i.formats) do item(f.format .. "##" .. n, function() add(i, nil, f) end) end
    ImGui.EndMenu(ctx)
  end
  ImGui.Separator(ctx)
  item("Favourite", function() star(i) end, mine(i).favourite)
  item("Tags...", function() edit_tags(i) end)
  for _, t in ipairs(B.tags(S.mine)) do
    local at for n, x in ipairs(mine(i).tags or {}) do if x == t then at = n end end
    item("   " .. t, function() local m = mine(i) m.tags = m.tags or {} if at then table.remove(m.tags, at) else m.tags[#m.tags + 1] = t end keep() end, at ~= nil)
  end
end

-- ----------------------------------------------------------------- browser ---

-- The rows: { item } or { heading }
local function build_rows()
  local filter = { search = S.search, kind = S.favourites and "favourites" or S.kind, type = S.type, maker = S.maker, tag = S.tag }
  local key = table.concat({ S.search, filter.kind, S.kind, S.type or "", S.maker or "", S.tag or "" }, "\n")
  if key == S.rows_key and not S.stale then return end
  if key ~= S.rows_key then S.at, S.top = 1, true end
  S.rows_key, S.stale = key, false
  local rows = {}
  local function section(name, list)
    if #list == 0 then return end
    rows[#rows + 1] = { heading = name }
    for _, i in ipairs(list) do rows[#rows + 1] = { item = i } end
  end
  local all = B.find(S.items, filter, S.mine)
  if S.favourites and S.kind ~= "all" then local some = {} for _, i in ipairs(all) do if i.kind == S.kind then some[#some + 1] = i end end all = some end
  if key == "\nall\nall\n\n\n" then
    section("Favourites", B.find(S.items, { kind = "favourites" }, S.mine))
    local routing = {}
    for _, i in ipairs(all) do if i.builtin or i.name == "Container" and i.maker == "" then routing[#routing + 1] = i end end
    section("Routing", routing)
    section("New", B.top(all, 8, function(i) return i.kind ~= "chain" and i.date end))
    section("Used lately", B.top(all, 8, function(i) return (S.mine[i.key] and S.mine[i.key].last or 0) > 0 and S.mine[i.key].last or (i.recent or 0) end))
    section("Used most", B.top(all, 8, function(i) local n = S.mine[i.key] and S.mine[i.key].count or 0 return n > 1 and n end))
    local chains = B.find(S.items, { kind = "chain" }, S.mine)
    section("Saved chains", chains)
    section("Everything", all)
  else for _, i in ipairs(all) do rows[#rows + 1] = { item = i } end end
  S.rows, S.found = rows, #all
  local y = 0
  for _, row in ipairs(rows) do row.y = y y = y + (row.heading and HEADING or ROW) end
  rows.height = y
  local hold = S.hold
  S.hold = nil
  if hold then
    local later_ones = 0
    for k = #rows, 1, -1 do
      if rows[k].item == hold.item then
        if later_ones == hold.after then S.at, S.scroll_to = k, math.max(0, (S.scroll or 0) + rows[k].y - hold.y) break end
        later_ones = later_ones + 1
      end
    end
  end
end
local function current() local row = S.rows[S.at] return row and row.item end
local function step_row(by)
  local at = S.at + by
  while S.rows[at] and S.rows[at].heading do at = at + (by < 0 and -1 or 1) end
  if S.rows[at] then S.at, S.show_row = at, true end
end

local function star_shape(x, y, size, colour, full)
  local px, py
  for i = 0, 10 do
    local a, d = -math.pi / 2 + i * math.pi / 5, i % 2 == 0 and size or size * .45
    local sx, sy = x + math.cos(a) * d, y + math.sin(a) * d
    if px then line(px, py, sx, sy, colour, 1.4) end
    px, py = sx, sy
  end
  if full then dot(x, y, size * .52, colour) end
end
local INK = { instrument = C.warning, effect = C.accent, chain = C.blue }
local function browser_row(row, n, w)
  local i, y = row.item, row.y
  local id = "row" .. n
  local m = S.mine[i.key] or {}
  ImGui.SetNextItemAllowOverlap(ctx)
  area(id, 6, y, w - 14, ROW - 2)
  local hover, active = U.row_hovered(S.drag and S.drag.far), ImGui.IsItemActive(ctx)
  if ImGui.IsItemActivated(ctx) then local mx, my = ImGui.GetMousePos(ctx) S.at, S.drag = n, { item = i, x = mx, y = my } end
  if ImGui.IsItemDeactivated(ctx) and S.drag and S.drag.item then if S.drag.far then S.drag.drop = true else S.drag = nil end end
  if active and hover and ImGui.IsMouseDoubleClicked(ctx, 0) then S.drag = nil later(function() add(i) end) end -- active: not on the star or Try
  if hover and ImGui.IsMouseClicked(ctx, 1) then S.at, S.menu_item, S.open_menu = n, i, true end
  local on = n == S.at
  if on or hover then box(6, y, w - 14, ROW - 2, on and C.accent_dark or C.control, on and alpha(C.accent, .55)) end
  box(12, y + 9, 3, ROW - 20, INK[i.kind], nil, 1.5)
  local right = w - 18
  if hover and not (S.drag and S.drag.far) then
    if S.track then
      if button("try" .. id, right - 62, y + 8, 34, 22, "Try", nil, "Adds it for now. Then keep it, drop it, or try the next one.") then later(function() try(i) end) end
    end
  end
  if hover or m.favourite then
    if area("star" .. id, right - 24, y + 7, 24, 24) then
      -- The list can grow or shrink above this row, so it is found again and kept under the mouse
      local after = 0 for k = n + 1, #S.rows do if S.rows[k].item == i then after = after + 1 end end
      later(function() S.hold = { item = i, after = after, y = y } star(i) end)
    end
    local over = ImGui.IsItemHovered(ctx)
    tip(m.favourite and "Take it out of your favourites" or "Make it a favourite")
    star_shape(right - 12, y + 19, over and 7.5 or 6.5, (m.favourite or over) and C.warning or C.dim, m.favourite)
  end
  local room = right - 20 - (hover and 66 or m.favourite and 26 or 4)
  label(22, y + 4, i.name, F.body, on and C.accent or C.text, room)
  local about
  if i.kind == "chain" then about = #i.inside > 0 and table.concat(i.inside, ", ") or "Empty"
  else
    about = i.maker .. (#i.types > 0 and (i.maker ~= "" and "  -  " or "") .. table.concat(i.types, ", ", 1, math.min(2, #i.types)) or "")
    if m.tags and #m.tags > 0 then about = table.concat(m.tags, ", ") .. "  -  " .. about end
  end
  label(22, y + 21, about, F.small, on and C.muted or C.dim, room)
end

local function browser(x, y, h)
  box(x, y, SIDE, h, C.panel, C.border)
  if not S.items then
    label(x, y + h / 2 - 10, S.loaded and "Listing your plugins: " .. S.loaded or "Listing your plugins", F.body, C.muted, SIDE, "centre")
    return
  end
  S.search, S.focus_search = U.search("##search", x + 12, y + 12, SIDE - 24, "Find a plugin or chain", S.search, S.focus_search ~= false)
  S.typing = ImGui.IsItemActive(ctx)
  local bx = x + 12
  for _, k in ipairs(KINDS) do
    local w = U.measure(k[2], F.small) + 18
    if button("kind" .. k[1], bx, y + 52, w, 24, k[2], S.kind == k[1] and "accent" or nil) then S.kind = k[1] end
    bx = bx + w + 5
  end
  if button("favourites", x + SIDE - 38, y + 52, 26, 24, "", S.favourites and "warning" or nil, "Only favourites") then S.favourites = not S.favourites end
  star_shape(x + SIDE - 25, y + 64, 6, S.favourites and C.warning or C.muted, S.favourites)
  local w = (SIDE - 24 - 10) / 3
  local function choose(id, n, none, value, list, set, help)
    menu_button(id, x + 12 + (n - 1) * (w + 5), y + 82, w, value or none, help, function()
      item(none, function() set(nil) end, value == nil)
      ImGui.Separator(ctx)
      if ImGui.BeginChild(ctx, id .. "list", 230, math.min(360, #list * 23 + 4)) then
        for _, one in ipairs(list) do if ImGui.Selectable(ctx, one[1] .. (one[2] and "  (" .. one[2] .. ")" or ""), value == one[1]) then later(function() set(one[1]) end) S.close_menu = true end end
        ImGui.EndChild(ctx)
      end
      if S.close_menu then S.close_menu = nil ImGui.CloseCurrentPopup(ctx) end
    end, value and "accent" or nil)
  end
  local types, tags = {}, {}
  for n, t in ipairs(B.TYPES) do types[n] = { t } end
  for n, t in ipairs(B.tags(S.mine)) do tags[n] = { t } end
  S.makers = S.makers or B.makers(S.items)
  choose("type", 1, "Any type", S.type, types, function(v) S.type = v end, "What it does")
  choose("maker", 2, "Any maker", S.maker, S.makers, function(v) S.maker = v end, "Who made it")
  choose("tag", 3, "Any tag", S.tag, tags, function(v) S.tag = v end, "Your own tags. Right-click a plugin to give it some.")
  build_rows()
  if S.top then S.top = nil ImGui.SetNextWindowScroll(ctx, 0, 0) S.at = S.rows[1] and S.rows[1].heading and 2 or 1
  elseif S.scroll_to then ImGui.SetNextWindowScroll(ctx, 0, S.scroll_to) S.scroll_to = nil
  elseif S.show_row then
    S.show_row = nil
    local row, room = S.rows[S.at], h - 144
    if row then
      if row.y < (S.scroll or 0) then ImGui.SetNextWindowScroll(ctx, 0, row.y) elseif row.y + ROW > (S.scroll or 0) + room then ImGui.SetNextWindowScroll(ctx, 0, row.y + ROW - room) end
    end
  end
  U.child("rows", x + 1, y + 116, SIDE - 2, h - 144, function()
    local scroll, cw = ImGui.GetScrollY(ctx), SIDE - 2 - 6
    S.scroll = scroll
    for n, row in ipairs(S.rows) do
      if row.y > scroll + h then break end
      if row.y + ROW > scroll then
        if row.heading then label(16, row.y + 11, row.heading, F.small, C.dim) else browser_row(row, n, cw) end
      end
    end
    if #S.rows == 0 then label(0, 40, "Nothing matches", F.body, C.dim, cw, "centre") end
    return math.max(S.rows.height, 10)
  end)
  label(x + 14, y + h - 22, S.found .. (S.found == 1 and " match" or " matches"), F.small, C.dim)
  if button("again", x + SIDE - 76, y + h - 25, 64, 20, "Reload", nil, "Lists your plugins and chains again, such as after installing one") then later(function() S.items, S.loader, S.makers, S.rows_key = nil, nil, nil, nil end) end
  if S.open_menu then S.open_menu = nil ImGui.OpenPopup(ctx, "rowmenu") end
  popup("rowmenu", row_menu)
end

-- ------------------------------------------------------------------- graph ---
-- The sound runs across or down. "Along" is the way it runs, and parallel paths are side by side the other way.

local function gap() return S.down and 26 or GAP_X end
local function beside() return S.down and 16 or GAP_Y end
-- A multiband, the bands to draw, and how it is set
local function read_multi(e)
  local m = K.multi(e)
  if not m then return nil end
  local fx, track = m.splitter.fx, S.track
  local function value(p) return (r.TrackFX_GetParam(track, fx, p)) end
  m.count = K.band_count(track, m)
  m.splits = {}
  for i = 1, 3 do m.splits[i] = 20 * 1000 ^ r.TrackFX_GetParamNormalized(track, fx, K.PARAM.split(i)) end
  m.splits = K.tidy(m.splits, m.count)
  m.state, m.lanes = {}, {}
  local any = false
  for b = 1, m.count do any = any or value(K.PARAM.solo(b)) > .5 end
  for b = 1, K.BANDS do
    local s = { used = b <= m.count, mute = value(K.PARAM.mute(b)) > .5, solo = value(K.PARAM.solo(b)) > .5, name = b <= m.count and K.band_name(b, m.count) or "Band " .. b }
    s.heard = s.used and not s.mute and (s.solo or not any)
    m.state[b] = s
    if s.used or #m.bands[b].children > 0 then m.lanes[#m.lanes + 1] = b end -- effects in a band that isn't used are still there
  end
  return m
end
local function hertz(v) return v >= 10000 and ("%.1f kHz"):format(v / 1000) or v >= 1000 and ("%.2f kHz"):format(v / 1000) or v < 100 and ("%.1f Hz"):format(v) or ("%.0f Hz"):format(v) end
local function multi_of(e)
  local m = multis[e.guid]
  if m == nil then m = e.children and read_multi(e) or false multis[e.guid] = m end
  return m
end

local size
local function step_size(step)
  local along, across = 0, 0
  for i, e in ipairs(step) do
    local w, h = size(e)
    along, across = math.max(along, S.down and h or w), across + (S.down and w or h) + (i > 1 and beside() or 0)
  end
  return along, across
end
local function size_of(list)
  local along, across = 0, 0
  for n, step in ipairs(K.steps(real(list))) do
    local a, c = step_size(step)
    along, across = along + a + (n > 1 and gap() or 0), math.max(across, c)
  end
  if S.down then return math.max(across, NODE_W), math.max(along, list.holder and NODE_H or 0) end
  return math.max(along, list.holder and 90 or 0), math.max(across, NODE_H)
end
local LANE_HEAD, LANE_GAP, LANE_PAD, SPLIT_W, SPLIT_H, JOIN_W, JOIN_H, LINK = 30, 8, 14, 134, NODE_H, 76, 34, 16
local function lane_size(m, b)
  local w, h = size_of(m.bands[b].children)
  if S.down then return w + 20, h + LANE_HEAD + LANE_PAD * 2 end
  return math.max(w, NODE_W) + 48, h + LANE_HEAD + 12
end
function size(e)
  if not e.children then return NODE_W, NODE_H end
  local m = multi_of(e)
  if m then
    local along, across = 0, -LANE_GAP
    for _, b in ipairs(m.lanes) do local w, h = lane_size(m, b) along, across = math.max(along, S.down and h or w), across + LANE_GAP + (S.down and w or h) end
    if S.down then return across, along + SPLIT_H + JOIN_H + LINK * 2 end
    return along + SPLIT_W + JOIN_W + LINK * 2, across
  end
  local w, h = size_of(e.children)
  if S.down then return w + PAD * 2, h + TOP + PAD * 2 + 12 end
  return w + PAD * 2 + 28, h + TOP + PAD + 6
end

local function join(a, b, colour, dim) wires[#wires + 1] = { a[1], a[2], b[1], b[2], colour = colour, dim = dim } end
local lay
local function lay_multi(e, m, x, y, w, h, several)
  local off = S.down and { 0, SPLIT_H + LINK } or { SPLIT_W + LINK, 0 }
  nodes[#nodes + 1] = { e = e, kind = "box", x = x, y = y, w = w, h = h, several = several, multi = m }
  nodes[#nodes + 1] = { e = e, kind = "split", x = x, y = y, w = S.down and w or SPLIT_W, h = S.down and SPLIT_H or h, multi = m }
  nodes[#nodes + 1] = { e = e, kind = "join", x = S.down and x or x + w - JOIN_W, y = S.down and y + h - JOIN_H or y, w = S.down and w or JOIN_W, h = S.down and JOIN_H or h, multi = m }
  local lx, ly = x + off[1], y + off[2]
  for _, b in ipairs(m.lanes) do
    local band, state = m.bands[b], m.state[b]
    local lw, lh = lane_size(m, b)
    if S.down then lh = h - SPLIT_H - JOIN_H - LINK * 2 else lw = w - SPLIT_W - JOIN_W - LINK * 2 end
    nodes[#nodes + 1] = { e = band, kind = "band", x = lx, y = ly, w = lw, h = lh, multi = m, band = b }
    local colour, dim = LANE[b], not state.heard
    if S.down then
      local mid = lx + lw / 2
      join({ mid, ly - LINK }, { mid, ly }, colour, dim) join({ mid, ly + lh }, { mid, ly + lh + LINK }, colour, dim)
      lay(band.children, lx + 10, ly + LANE_HEAD + LANE_PAD, lw - 20, lh - LANE_HEAD - LANE_PAD * 2, { mid, ly + LANE_HEAD }, { mid, ly + lh }, colour, dim)
      lx = lx + lw + LANE_GAP
    else
      local mid = ly + LANE_HEAD + (lh - LANE_HEAD - 12) / 2
      join({ lx - LINK, mid }, { lx, mid }, colour, dim) join({ lx + lw, mid }, { lx + lw + LINK, mid }, colour, dim)
      lay(band.children, lx + 24, ly + LANE_HEAD, lw - 48, lh - LANE_HEAD - 12, { lx, mid }, { lx + lw, mid }, colour, dim)
      ly = ly + lh + LANE_GAP
    end
  end
end
-- Places a list and everything in it, in a box. from: where its sound comes in, to: where it leaves.
-- columns: for the whole chain running down, the steps each column begins with and how wide it is.
function lay(list, x, y, w, h, from, to, colour, dim, columns)
  local down, holder = S.down, list.holder and list.holder.entry.guid
  local steps, last, column = K.steps(real(list)), { from }, 1
  local wide, mid, at
  local function start(width) wide = width mid = down and x + wide / 2 or y + h / 2 end
  start(columns and columns[1].w or w)
  local along = 0
  for n, step in ipairs(steps) do along = along + step_size(step) + (n > 1 and gap() or 0) end
  -- a short path sits in the middle of its lane
  at = columns and y or down and y + math.max(0, (h - along) / 2) or x + math.max(0, (w - along) / 2)
  if columns then from = { mid, from[2] } last = { from } end
  local function add_gap(n, along_at, again)
    gaps[#gaps + 1] = { place = { holder = holder, step = n }, x = down and mid or along_at, y = down and along_at or mid, reach = down and wide or h, list = list, again = again }
  end
  local before = down and from[2] or from[1]
  for n, step in ipairs(steps) do
    local sa, sc = step_size(step)
    local via
    if columns and columns[column + 1] and columns[column + 1].first == n then
      add_gap(n - 1, at - gap() / 2)
      x = x + wide + COLUMN_GAP column = column + 1
      via = x - COLUMN_GAP / 2
      start(columns[column].w) at = y
      add_gap(n - 1, at - gap() / 2, true)
    else add_gap(n - 1, n == 1 and (before + at) / 2 or at - gap() / 2) end
    local c, ends = mid - sc / 2, {}
    for i, e in ipairs(step) do
      local ew, eh = size(e)
      local ex, ey = at + (sa - ew) / 2, c
      if down then ex, ey = c, at + (sa - eh) / 2 end
      local into, out = { ex, ey + eh / 2 }, { ex + ew, ey + eh / 2 }
      if down then into, out = { ex + ew / 2, ey }, { ex + ew / 2, ey + eh } end
      for _, p in ipairs(last) do join(p, into, colour, dim) wires[#wires].via = via end
      ends[i] = out
      local m = multi_of(e)
      if m then lay_multi(e, m, ex, ey, ew, eh, #step > 1)
      else
        nodes[#nodes + 1] = { e = e, x = ex, y = ey, w = ew, h = eh, several = #step > 1 }
        if e.children and down then lay(e.children, ex + PAD, ey + TOP + PAD, ew - PAD * 2, eh - TOP - PAD * 2 - 12, { into[1], ey + TOP }, { into[1], out[2] - 6 })
        elseif e.children then lay(e.children, ex + PAD + 14, ey + TOP, ew - PAD * 2 - 28, eh - TOP - PAD - 6, { ex + 6, into[2] }, { ex + ew - 6, into[2] }) end
      end
      c = c + (down and ew or eh) + beside()
    end
    last, at = ends, at + sa + gap()
  end
  if columns then to = { mid, (#steps == 0 and y + h or at - gap()) + 28 } end
  local after = down and to[2] or to[1]
  add_gap(#steps, #steps == 0 and (before + after) / 2 or (at - gap() + after) / 2)
  for _, p in ipairs(last) do join(p, to, colour, dim) end
  return from, to
end

-- How to divide a chain that runs down into columns, so it can be read as large as possible
local function plan(list, w, h, count)
  local steps = K.steps(real(list))
  local sizes = {}
  for n, step in ipairs(steps) do local a, c = step_size(step) sizes[n] = { a, math.max(c, NODE_W) } end
  local function fill(limit)
    local out, high, used = {}, 0, 0
    for n, s in ipairs(sizes) do
      if n == 1 or used + gap() + s[1] > limit then out[#out + 1] = { first = n, w = s[2] } used = s[1]
      else used = used + gap() + s[1] out[#out].w = math.max(out[#out].w, s[2]) end
      high = math.max(high, used)
    end
    return out, high
  end
  local best
  for wanted = count or 1, count or math.min(#steps, 9) do
    local low, top = 0, 0
    for _, s in ipairs(sizes) do low, top = math.max(low, s[1]), top + s[1] + gap() end
    for _ = 1, 18 do local middle = (low + top) / 2 if #(fill(middle)) <= wanted then top = middle else low = middle end end
    local out, high = fill(top)
    local wide = (#out - 1) * COLUMN_GAP
    for _, c in ipairs(out) do wide = wide + c.w end
    local zoom = math.min(1, (w - 36) / wide, (h - 20) / (high + 2 * ENDS))
    if not best or zoom > best.zoom * 1.1 then best = { columns = out, w = wide, h = high, zoom = zoom } end
  end
  return best or { columns = { { first = 1, w = 220 } }, w = 220, h = 40, zoom = 1 }
end

local function sx(x) return G.x + (x - S.pan_x) * S.zoom end
local function sy(y) return G.y + (y - S.pan_y) * S.zoom end
local function text(x, y, words, f, size_, colour, width, align) -- like label(), with the zoom
  local z = S.zoom
  if size_ * z < 6 then return end
  words = U.fitted(words, f, width * (f == F.small and 12 or 14) / size_)
  if align == "centre" then x = x + (width - U.measure(words, f) * size_ / (f == F.small and 12 or 14)) / 2 end
  local px, py = U.screen(sx(x), sy(y))
  ImGui.DrawList_AddTextEx(G.draw, f, size_ * z, px, py, colour, words)
end
local function wire(w, colour, thickness)
  local x1, y1 = U.screen(sx(w[1]), sy(w[2]))
  local x2, y2 = U.screen(sx(w[3]), sy(w[4]))
  if w.via then -- from the end of a column up to the start of the next
    local xm, out, round = U.screen(sx(w.via), 0), 13 * S.zoom, 8 * S.zoom
    ImGui.DrawList_PathClear(G.draw)
    ImGui.DrawList_PathLineTo(G.draw, x1, y1)
    local function corner(x, y, nx, ny) ImGui.DrawList_PathBezierQuadraticCurveTo(G.draw, x, y, nx, ny) end
    ImGui.DrawList_PathLineTo(G.draw, x1, y1 + out - round) corner(x1, y1 + out, x1 + round, y1 + out)
    ImGui.DrawList_PathLineTo(G.draw, xm - round, y1 + out) corner(xm, y1 + out, xm, y1 + out - round)
    ImGui.DrawList_PathLineTo(G.draw, xm, y2 - out + round) corner(xm, y2 - out, xm + round, y2 - out)
    ImGui.DrawList_PathLineTo(G.draw, x2 - round, y2 - out) corner(x2, y2 - out, x2, y2 - out + round)
    ImGui.DrawList_PathLineTo(G.draw, x2, y2)
    ImGui.DrawList_PathStroke(G.draw, colour, 0, thickness)
  elseif S.down then
    local bend = math.max(5 * S.zoom, math.min(60, (y2 - y1) * .6))
    ImGui.DrawList_AddBezierCubic(G.draw, x1, y1, x1, y1 + bend, x2, y2 - bend, x2, y2, colour, thickness)
  else
    local bend = math.max(6, math.min(60, (x2 - x1) * .5))
    ImGui.DrawList_AddBezierCubic(G.draw, x1, y1, x1 + bend, y1, x2 - bend, y2, x2, y2, colour, thickness)
  end
end

local function power_dot(x, y, live)
  local px, py, z = sx(x), sy(y), S.zoom
  if live then dot(px, py, 7 * z, alpha(C.accent, .2)) dot(px, py, 4.3 * z, C.accent) else U.arc(px, py, 4 * z, 0, math.pi * 2, C.dim, 1.4) end
end
-- Words on top of a line, in the middle of it
local function hint(x, y, words, size_, back)
  local wide = U.measure(words, F.small) * size_ / 12 + 14
  box(sx(x - wide / 2), sy(y - 10), wide * S.zoom, 20 * S.zoom, back, nil, 5)
  text(x - wide / 2, y - size_ * .6, words, F.small, size_, C.dim, wide + 2, "centre")
end
-- Where a band's mute and solo are
local function pill_at(n, which) return n.x + n.w - 52 + which * 24, n.y + 6, 21, 18 end
local function multi_node(n, live)
  local e, z, m = n.e, S.zoom, n.multi
  live = live and r.TrackFX_GetEnabled(S.track, m.box.fx) and not r.TrackFX_GetOffline(S.track, m.box.fx)
  local x, y, w, h = sx(n.x), sy(n.y), n.w * z, n.h * z
  local chosen, trying = S.picked[e.guid], S.trial and S.trial.guid == e.guid
  if n.kind == "box" then return end
  if n.kind == "band" then
    local s, colour = m.state[n.band], LANE[n.band]
    local heard = live and s.heard
    box(x, y, w, h, alpha(heard and colour or C.dim, chosen and .13 or .055), chosen and colour or alpha(heard and colour or C.dim, S.hot == n and .6 or .35), 8)
    box(sx(n.x + 10), sy(n.y + 9), 3 * z, 13 * z, heard and colour or C.dim, nil, 1.5)
    text(n.x + 19, n.y + 7, s.used and s.name or s.name .. "  -  not in use", F.bold, 13, heard and C.text or C.dim, n.w - (s.used and 78 or 26))
    if s.used then
      for i, one in ipairs { { "M", s.mute, C.mute, C.mute_dark }, { "S", s.solo, C.warning, C.warning_dark } } do
        local bx, by, bw, bh = pill_at(n, i - 1)
        box(sx(bx), sy(by), bw * z, bh * z, one[2] and one[4] or C.control, one[2] and one[3] or C.border, 4)
        text(bx, by + 2.5, one[1], F.small, 11, one[2] and one[3] or C.muted, bw, "centre")
      end
    end
    return
  end
  box(x, y, w, h, chosen and C.accent_dark or C.panel, trying and C.warning or chosen and C.accent or S.hot == n and C.dim or C.border, 7)
  if n.kind == "split" then
    local top = S.down and n.y or n.y + n.h / 2 - 26
    power_dot(n.x + 16, top + 18, live)
    local name = D.short_name(e.name)
    text(n.x + 30, top + 9, name == "Multiband" and "Band splitter" or name, F.bold, 14, live and C.text or C.dim, n.w - 38)
    local list = {}
    for i = 1, m.count - 1 do list[i] = hertz(m.splits[i]) end
    local state = r.TrackFX_GetOffline(S.track, e.fx) and "Offline" or not r.TrackFX_GetEnabled(S.track, e.fx) and "Bypassed"
    text(n.x + 30, top + 28, state or (S.down or m.count == 2) and table.concat(list, ", ") or m.count .. " bands", F.small, 12, state and C.warning or C.dim, n.w - 38)
  else text(n.x, S.down and n.y + 8 or n.y + n.h / 2 - 9, S.down and "Band joiner" or "Joiner", F.bold, 13, live and C.text or C.dim, n.w, "centre") end
end

local function node(n, live)
  if n.kind then return multi_node(n, live) end
  local e, z = n.e, S.zoom
  local x, y, w, h = sx(n.x), sy(n.y), n.w * z, n.h * z
  local on = r.TrackFX_GetEnabled(S.track, e.fx) and not r.TrackFX_GetOffline(S.track, e.fx)
  live = live and on
  local chosen, trying = S.picked[e.guid], S.trial and S.trial.guid == e.guid
  local edge = trying and C.warning or chosen and C.accent or S.hot == n and C.dim or C.border
  if e.children then
    box(x, y, w, h, alpha(C.accent, live and .05 or .02), chosen and C.accent or trying and C.warning or alpha(C.accent, live and .4 or .18), 8)
    text(n.x + 30, n.y + 7, D.short_name(e.name), F.bold, 14, live and C.text or C.dim, n.w - 44)
  else
    box(x, y, w, h, chosen and C.accent_dark or C.panel, edge, 7)
    text(n.x + 30, n.y + 9, D.short_name(e.name), F.bold, 14, live and C.text or C.dim, n.w - 40)
    local kind = r.TrackFX_GetOffline(S.track, e.fx) and "Offline" or not r.TrackFX_GetEnabled(S.track, e.fx) and "Bypassed" or nil
    local wet = r.TrackFX_GetParamFromIdent(S.track, e.fx, ":wet")
    local share = wet >= 0 and r.TrackFX_GetParamNormalized(S.track, e.fx, wet) or 1
    local _, maker = B.parse(e.plugin)
    text(n.x + 30, n.y + 28, kind or share < .995 and ("%.0f%% wet"):format(share * 100) or D.short_name(e.name) ~= D.short_name(e.plugin) and D.short_name(e.plugin) or maker, F.small, 12, kind and C.warning or C.dim, n.w - 40)
  end
  power_dot(n.x + 16, n.y + (e.children and 15 or 18), live)
end

-- Where something dragged would go: { place }, { replace = guid } and how to show it
local function target(mx, my)
  local gx, gy = (mx - G.x) / S.zoom + S.pan_x, (my - G.y) / S.zoom + S.pan_y
  if mx < G.x or my < G.y or mx > G.x + G.w or my > G.y + G.h then return nil end
  local moving, down = S.drag.guid, S.down
  local function forbidden(e) -- a container can't go into itself
    while e do if e.guid == moving then return true end e = e.list.holder and e.list.holder.entry end
    return false
  end
  local hit
  for _, n in ipairs(nodes) do
    local side = (not n.kind or n.kind == "box") and 12 or 0
    local sx_, sy_ = down and math.min(side, 7) or 0, down and 0 or side
    if gx >= n.x - sx_ and gx <= n.x + n.w + sx_ and gy >= n.y - sy_ and gy <= n.y + n.h + sy_ and not forbidden(n.e) then hit = n end -- the innermost comes last
  end
  local function nearest(fits)
    local best, off
    for _, g in ipairs(gaps) do
      if fits(g) then
        local d = down and math.abs(gy - g.y) + 4 * math.max(0, math.abs(gx - g.x) - g.reach / 2) or math.abs(gx - g.x)
        if not off or d < off then best, off = g, d end
      end
    end
    return best and { place = best.place, gap = best }
  end
  local across = hit and (down and (gx - hit.x) / hit.w or (gy - hit.y) / hit.h)
  local along = hit and (down and gy - hit.y or gx - hit.x)
  local list = hit and hit.e.list or S.list
  if hit and (hit.kind == "split" or hit.kind == "join") then -- before or after all of it
    local step for n, one in ipairs(K.steps(real(list))) do for _, e in ipairs(one) do if e == hit.e then step = hit.kind == "split" and n - 1 or n end end end
    return nearest(function(g) return g.list == list and g.place.step == step end)
  end
  local edge = hit and (not hit.kind or hit.kind == "box") and (hit.e.children ~= nil)
  if edge then
    local depth = (down and hit.w or hit.h) * across
    if depth < 5 or depth > (down and hit.w or hit.h) - 6 then return { place = { beside = hit.e.guid }, node = hit } end
    if hit.kind == "box" then return nearest(function(g) return g.list.holder and g.list.holder.entry.list == hit.e.children end) end
    list = hit.e.children
  elseif hit and hit.kind == "band" then list = hit.e.children
  elseif hit and not (down and (along < 9 or along > hit.h - 9)) then
    if S.drag.item and across > .28 and across < .72 then return { replace = hit.e.guid, node = hit } end
    return { place = { beside = hit.e.guid }, node = hit }
  end
  return nearest(function(one) return one.list == list end)
end

local function drop(t)
  local d = S.drag
  if d.item then
    if t.replace then replace(d.item, t.replace) else add(d.item, t.place) end
  else
    local e = find(d.guid)
    if e then K.move(S.track, e, t.place) S.force = true end
  end
end

local function set_switch(m, p, on, name) D.edit(S.track, name, function() r.TrackFX_SetParam(S.track, m.splitter.fx, p, on and 1 or 0) end) end
local function mute_band(m, b) set_switch(m, K.PARAM.mute(b), not m.state[b].mute, (m.state[b].mute and "Unmute the " or "Mute the ") .. m.state[b].name:lower() .. " band") end
local function solo_band(m, b) set_switch(m, K.PARAM.solo(b), not m.state[b].solo, (m.state[b].solo and "Unsolo the " or "Solo the ") .. m.state[b].name:lower() .. " band") end
local function set_bands(m, count) D.edit(S.track, "Use " .. count .. " bands", function() r.TrackFX_SetParamNormalized(S.track, m.splitter.fx, K.PARAM.count, (count - 2) / 2) end) end
local function toggle_window(fx) r.TrackFX_Show(S.track, fx, r.TrackFX_GetFloatingWindow(S.track, fx) and 2 or 3) end
local function band_menu(e, b, m)
  local s = m.state[b]
  ImGui.TextDisabled(ctx, s.used and s.name .. " band" or s.name .. ", not in use")
  item("Mute", function() mute_band(m, b) end, s.mute, s.used)
  item("Solo", function() solo_band(m, b) end, s.solo, s.used)
  local chosen = current()
  item("Add " .. (chosen and chosen.name or "..."), function() add(chosen, { holder = e.guid, step = 1e6 }) end, false, chosen ~= nil)
  ImGui.Separator(ctx)
  item("Empty this band", function() K.clear_band(S.track, e) end, false, #e.children > 0)
end
local function node_menu()
  local e = find(S.main)
  if not e then ImGui.CloseCurrentPopup(ctx) return end
  local part, band = K.part(e)
  if part == "band" then return band_menu(e, band, multi_of(e.list.holder.entry)) end
  local m = multi_of(e)
  local track, list = S.track, picked()
  ImGui.TextDisabled(ctx, #list > 1 and #list .. " effects" or D.short_name(e.name))
  local main = m and m.splitter.fx or e.fx
  item(r.TrackFX_GetFloatingWindow(track, main) and "Close window" or "Open window", function() toggle_window(main) end)
  if m and ImGui.BeginMenu(ctx, "Bands") then
    for n = 2, K.BANDS do item(n .. " bands", function() set_bands(m, n) end, n == m.count) end
    ImGui.EndMenu(ctx)
  end
  local on, offline = r.TrackFX_GetEnabled(track, e.fx), r.TrackFX_GetOffline(track, e.fx)
  item("On", function() D.edit(track, (on and "Bypass " or "Enable ") .. D.short_name(e.name), function() for _, x in ipairs(list) do r.TrackFX_SetEnabled(track, x.fx, not on) end end) end, on)
  item("Offline", function() D.edit(track, "Offline " .. D.short_name(e.name), function() for _, x in ipairs(list) do r.TrackFX_SetOffline(track, x.fx, not offline) end end) end, offline)
  item("Rename...", function()
    local ok, name = r.GetUserInputs("Rename " .. D.short_name(e.name), 1, "Name (empty for its own),extrawidth=160,separator=|", select(2, r.TrackFX_GetNamedConfigParm(track, e.fx, "renamed_name")))
    if ok then D.edit(track, "Rename " .. D.short_name(e.name), function() r.TrackFX_SetNamedConfigParm(track, e.fx, "renamed_name", name) end) end
  end)
  ImGui.Separator(ctx)
  local steps, at, several = K.steps(real(e.list)), 1, false
  for n, s in ipairs(steps) do for _, x in ipairs(s) do if x == e then at, several = n, #s > 1 end end end
  item("Run beside the one before it", function() K.move(track, e, { beside = steps[at - 1][#steps[at - 1]].guid }) end, false, at > 1 and not several)
  item("Run after the others", function() K.move(track, e, { holder = e.list.holder and e.list.holder.entry.guid, step = at }) end, false, several)
  item("Add a clean path beside it", function()
    local new = K.add(track, "JS:utility/volume", { beside = e.guid }, "a clean path")
    local x = new and D.find(D.read(track), new[1])
    if x then r.TrackFX_SetNamedConfigParm(track, x.fx, "renamed_name", "Clean path") end
  end)
  item(#list > 1 and "Put them in a container" or "Put it in a container", function() wrap(list) end)
  if m then item("Take the bands away, keep the effects", function() K.unsplit(track, e) pick(nil) end)
  else
    item("Split it into bands", function() local g = K.split_up(track, e) if g then pick(g) else say(K.problem or "It couldn't be split", true) end end, false, #list == 1)
    if e.list.holder and K.part(e.list.holder.entry) then item("Copy it to the other bands", function() K.copy_to_bands(track, e) end, false, #list == 1) end
  end
  item("Duplicate", function() local g = K.duplicate(track, e) if g then pick(g) end end)
  local chosen = current()
  item("Replace with " .. (chosen and chosen.name or "..."), function() replace(chosen, e.guid) end, false, chosen ~= nil and #list == 1)
  if e.children then item("Save as a chain...", function() save(e.guid) end) end
  ImGui.Separator(ctx)
  item(#list > 1 and "Remove them" or "Remove", remove_picked)
end

local function level_pill(x, y, n)
  local now = r.time_precise()
  local h = S.held[n] or { v = 0, at = now }
  S.held[n] = h
  local v = K.level(n)
  h.v = math.max(v, h.v * 10 ^ (-24 * (now - h.at) / 20))
  if v >= (h.top or 0) or now - (h.top_at or 0) > 2 then h.top, h.top_at = math.max(v, h.v), now end
  h.at = now
  local db = h.top > 1e-5 and 20 * math.log(h.top, 10) or nil
  local ink = not db and C.dim or db > 0 and C.error or db > -3 and C.warning or C.accent
  local words = db and ("%.1f"):format(db):gsub("^%-0%.0$", "0.0") or "-inf"
  local w, z = 40, math.max(.8, S.zoom)
  local px, py = sx(x) - w / 2 * z, sy(y) + 6 * z
  if S.down then px, py = sx(x) + 9 * z, sy(y) - 11 * z end
  box(px, py, w * z, 22 * z, C.workspace, alpha(ink, .6), 5)
  local bar = h.v > 1e-4 and math.max(0, math.min(1, (20 * math.log(h.v, 10) + 60) / 66)) or 0
  if bar > 0 then box(px + 3, py + 17 * z, (w * z - 6) * bar, 2.5, ink, nil, 1) end
  local size_ = 11 * z
  local tw = U.measure(words, F.small) * size_ / 12
  local tx, ty = U.screen(px + (w * z - tw) / 2, py + 2 * z)
  ImGui.DrawList_AddTextEx(G.draw, F.small, size_, tx, ty, ink, words)
end

local function set_down(down) S.down, S.auto, S.look, S.look_y = down, true, nil, nil r.SetExtState(SETTINGS, "down", down and "1" or "0", true) end

local function graph(x, y, w, h)
  G.x, G.y, G.w, G.h, G.draw = x, y, w, h, ImGui.GetWindowDrawList(ctx)
  box(x, y, w, h, C.well, C.border)
  if not S.track or not S.list then
    label(x, y + h / 2 - 20, "Select a track", F.title, C.muted, w, "centre")
    label(x, y + h / 2 + 8, "Its effects show here, connected the way the sound runs.", F.body, C.dim, w, "centre")
    return
  end
  nodes, gaps, wires, multis = {}, {}, {}, {}
  local empty = #real(S.list) == 0
  local enter, leave, tw, th, left, top, total_w, total_h
  if S.down then
    local p = plan(S.list, w, h, not S.auto and S.columns or nil)
    S.columns = #p.columns
    tw, th = p.w, p.h
    enter, leave = lay(S.list, 0, 0, tw, th, { 0, -28 }, nil, nil, nil, p.columns)
    left, top, total_w, total_h = -18, -ENDS, tw + 36, th + ENDS * 2
  else
    tw, th = size_of(S.list)
    if empty then tw = 220 end
    enter, leave = lay(S.list, 0, 0, tw, th, { -58, th / 2 }, { tw + 58, th / 2 })
    left, top, total_w, total_h = -110, -16, tw + 220, th + 32
  end
  if S.auto then
    S.zoom = math.max(S.down and .6 or .66, math.min(1, w / total_w, h / total_h))
    local function fit(from, total, room, look) -- too long to read whole, so it keeps the chosen effect in view
      room = room / S.zoom
      if total <= room + .5 then return from - (room - total) / 2, nil end
      local at = math.max(from, math.min(from + total - room, look or from))
      return at, at
    end
    if S.main and S.main ~= S.seen then
      for _, n in ipairs(nodes) do
        if n.e.guid == S.main and (not n.kind or n.kind == "split" or n.kind == "band") then
          if S.look then if n.x - 60 < S.look then S.look = n.x - 60 elseif n.x + n.w + 60 > S.look + w / S.zoom then S.look = n.x + n.w + 60 - w / S.zoom end end
          if S.look_y then if n.y - 40 < S.look_y then S.look_y = n.y - 40 elseif n.y + n.h + 40 > S.look_y + h / S.zoom then S.look_y = n.y + n.h + 40 - h / S.zoom end end
        end
      end
    end
    S.pan_x, S.look = fit(left, total_w, w, S.look)
    S.pan_y, S.look_y = fit(top, total_h, h, S.look_y)
  end
  local function zoom_to(z, vx, vy) -- the place at vx, vy in the window stays where it is
    z = math.max(.3, math.min(2, z))
    local gx, gy = vx / S.zoom + S.pan_x, vy / S.zoom + S.pan_y
    S.pan_x, S.pan_y, S.zoom, S.auto = gx - vx / z, gy - vy / z, z, false
  end
  local main
  for _, n in ipairs(nodes) do if n.e.guid == S.main and n.kind ~= "box" and n.kind ~= "join" then main = n end end
  if main and not S.auto and S.main ~= S.seen then -- something chosen or added out of sight comes into view
    local function show(pan, from, length, room) room = room / S.zoom return from < pan and from - 20 or from + length > pan + room and from + math.min(length, room) + 20 - room or pan end
    S.pan_x, S.pan_y = show(S.pan_x, main.x, main.w, w), show(S.pan_y, main.y, main.h, h)
  end
  S.seen = S.main
  if S.zoom_by then
    local vx, vy = w / 2, h / 2
    if main then -- around the chosen effect, if it is in sight
      local cx, cy = (main.x + main.w / 2 - S.pan_x) * S.zoom, (main.y + main.h / 2 - S.pan_y) * S.zoom
      if cx > 0 and cx < w and cy > 0 and cy < h then vx, vy = cx, cy end
    end
    zoom_to(S.zoom_by == 0 and 1 or S.zoom * S.zoom_by, vx, vy) S.zoom_by = nil
  end
  local corner = {} -- the zoom buttons come before the chain, or it would take their clicks
  for i, b in ipairs { { "out", 1 / 1.25, 28, "Zoom out" }, { "size", 0, 50, "Click for full size" }, { "in", 1.25, 28, "Zoom in" } } do
    local bx = x + w - 116 + (i == 1 and 0 or i == 2 and 28 or 78)
    if area("zoom" .. b[1], bx, y + h - 36, b[3], 26) then S.zoom_by = b[2] end
    corner[i] = { bx, b[3], ImGui.IsItemHovered(ctx) }
    tip(b[4] .. ".\nYou can also use the mouse wheel, or Cmd (Ctrl on Windows) with + and -. Cmd and 0 fits the chain again.")
  end
  area("graph", x, y, w, h)
  local hover = ImGui.IsItemHovered(ctx)
  local ox, oy = U.screen(0, 0)
  local mx, my = ImGui.GetMousePos(ctx)
  mx, my = mx - ox, my - oy
  local gx, gy = (mx - x) / S.zoom + S.pan_x, (my - y) / S.zoom + S.pan_y
  S.hot = nil
  if hover then
    for _, n in ipairs(nodes) do if gx >= n.x and gx <= n.x + n.w and gy >= n.y and gy <= n.y + n.h and n.kind ~= "box" then S.hot = n end end
    local wheel, sideways = ImGui.GetMouseWheel(ctx)
    if wheel ~= 0 or sideways ~= 0 then
      S.auto = false
      if sideways ~= 0 or ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) then S.pan_x = S.pan_x - (sideways + (sideways == 0 and wheel or 0)) * 40 / S.zoom
      else
        zoom_to(S.zoom * 1.12 ^ wheel, mx - x, my - y)
      end
    end
    local n = S.hot
    if ImGui.IsMouseClicked(ctx, 1) then
      if n then if not S.picked[n.e.guid] then pick(n.e.guid) else S.main, S.quick = n.e.guid, nil end ImGui.OpenPopup(ctx, "nodemenu") else ImGui.OpenPopup(ctx, "graphmenu") end
    elseif n and ImGui.IsMouseDoubleClicked(ctx, 0) then
      S.drag = nil
      if n.kind ~= "band" then later(function() r.TrackFX_Show(S.track, n.multi and n.multi.splitter.fx or n.e.fx, 3) end) end
    elseif ImGui.IsMouseClicked(ctx, 0) and not S.drag then
      local top = n and (n.kind == "split" and not S.down and n.y + n.h / 2 - 26 or n.y)
      local pill if n and n.kind == "band" and n.multi.state[n.band].used then for i = 0, 1 do local bx, by, bw, bh = pill_at(n, i) if gx >= bx - 1 and gx <= bx + bw + 1 and gy >= by - 3 and gy <= by + bh + 3 then pill = i end end end
      if pill then later(function() (pill == 0 and mute_band or solo_band)(n.multi, n.band) end)
      elseif n and n.kind ~= "band" and n.kind ~= "join" and gx < n.x + 28 and gy >= top and gy < top + 32 then
        later(function() local on = r.TrackFX_GetEnabled(S.track, n.e.fx) D.edit(S.track, (on and "Bypass " or "Enable ") .. D.short_name(n.e.name), function() r.TrackFX_SetEnabled(S.track, n.e.fx, not on) end) end)
      elseif n then
        if n.kind == "band" then pick(n.e.guid)
        elseif ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) then S.picked[n.e.guid], S.main, S.quick = not S.picked[n.e.guid] or nil, n.e.guid, nil
        else pick(n.e.guid) S.drag = { guid = n.e.guid, x = mx + ox, y = my + oy } end
      else S.panning = { mx, my, S.pan_x, S.pan_y } end
    end
    if n and not S.drag then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) end
  end
  if S.panning then
    local p = S.panning
    if ImGui.IsMouseDown(ctx, 0) then
      if math.abs(mx - p[1]) + math.abs(my - p[2]) > 4 then p.far, S.auto = true, false end
      if p.far then S.pan_x, S.pan_y = p[3] - (mx - p[1]) / S.zoom, p[4] - (my - p[2]) / S.zoom end
    else S.panning = nil if not p.far then pick(nil) end end
  end
  if S.drag and S.drag.guid and not ImGui.IsMouseDown(ctx, 0) then if S.drag.far then S.drag.drop = true else S.drag = nil end end

  local px, py = U.screen(x, y)
  ImGui.DrawList_PushClipRect(G.draw, px + 1, py + 1, px + w - 1, py + h - 1, true)
  local live = r.GetMediaTrackInfo_Value(S.track, "I_FXEN") > 0
  local ink, thick = alpha(live and C.accent or C.dim, .55), math.max(1.2, 2 * S.zoom)
  for _, n in ipairs(nodes) do if n.e.children then node(n, live) end end
  for _, one in ipairs(wires) do wire(one, one.colour and alpha(live and not one.dim and one.colour or C.dim, .6) or ink, thick) end
  for _, n in ipairs(nodes) do if not n.e.children then node(n, live) end end
  for _, one in ipairs(wires) do
    local colour = live and not one.dim and (one.colour or C.accent) or C.dim
    dot(sx(one[1]), sy(one[2]), 3 * S.zoom, colour) dot(sx(one[3]), sy(one[4]), 3 * S.zoom, colour)
  end
  for _, g in ipairs(gaps) do
    if g.list.holder and #g.list == 0 then hint(g.x, g.y, "Drop effects here", 12, K.part(g.list.holder.entry) and C.panel or C.well) end
  end
  for i, p in ipairs { S.down and { enter[1] - 20, enter[2] - 26, "In" } or { enter[1] - 34, enter[2] - 13, "In" }, S.down and { leave[1] - 20, leave[2], "Out" } or { leave[1] - 6, leave[2] - 13, "Out" } } do
    box(sx(p[1]), sy(p[2]), 40 * S.zoom, 26 * S.zoom, C.control, C.border, 13)
    text(p[1], p[2] + 5, p[3], F.small, 12, C.muted, 40, "centre")
  end
  if empty then hint((enter[1] + leave[1]) / 2, S.down and (enter[2] + leave[2]) / 2 or th / 2 - 28, "Drag a plugin here, or double-click one", 14, C.well) end
  if S.levels then
    local n = 0
    for _, g in ipairs(gaps) do if g.list == S.list and not g.again then level_pill(g.x, g.y, n) n = n + 1 end end
  end

  if S.drag then
    local d = S.drag
    if not d.far and math.abs(mx + ox - d.x) + math.abs(my + oy - d.y) > 6 then d.far = true end
    if ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then S.drag = nil
    elseif d.far then
      local t = target(mx, my)
      local words = d.item and d.item.name or find(d.guid) and D.short_name(find(d.guid).name) or ""
      if t and t.replace then box(sx(t.node.x) - 2, sy(t.node.y) - 2, t.node.w * S.zoom + 4, t.node.h * S.zoom + 4, alpha(C.warning, .12), C.warning, 8) words = words .. "  instead of " .. D.short_name(t.node.e.name)
      elseif t and t.node then
        local n = t.node
        if S.down then box(sx(n.x + n.w + 3), sy(n.y), math.max(3, 5 * S.zoom), n.h * S.zoom, C.accent, nil, 2) else box(sx(n.x), sy(n.y + n.h + 3), n.w * S.zoom, math.max(3, 5 * S.zoom), C.accent, nil, 2) end
        words = words .. "  beside " .. D.short_name(n.e.name)
      elseif t then
        local g = t.gap
        local reach = math.min(g.reach, S.down and 120 or 80) / 2
        if S.down then box(sx(g.x - reach), sy(g.y) - 1.5, reach * 2 * S.zoom, 3, C.accent, nil, 1.5) else box(sx(g.x) - 1.5, sy(g.y - reach), 3, reach * 2 * S.zoom, C.accent, nil, 1.5) end
        local part, band = nil, nil
        if g.list.holder then part, band = K.part(g.list.holder.entry) end
        if part then words = words .. "  in " .. multi_of(g.list.holder.entry.list.holder.entry).state[band].name end
      end
      local front = ImGui.GetForegroundDrawList(ctx)
      local lw = U.measure(words, F.bold) + 22
      local lx, ly = mx + ox + 14, my + oy + 10
      ImGui.DrawList_AddRectFilled(front, lx, ly, lx + lw, ly + 26, C.accent_dark, 5) ImGui.DrawList_AddRect(front, lx, ly, lx + lw, ly + 26, t and (t.replace and C.warning or C.accent) or C.border, 5)
      ImGui.PushFont(ctx, F.bold) ImGui.DrawList_AddText(front, lx + 11, ly + 5, t and C.text or C.dim, words) ImGui.PopFont(ctx)
      if d.drop then if t then later(function() S.drag = d drop(t) S.drag = nil end) end S.drag = nil end
    end
  end
  box(x + w - 116, y + h - 36, 106, 26, C.control, C.border, 6)
  for _, c in ipairs(corner) do if c[3] then box(c[1] + 1, y + h - 35, c[2] - 2, 24, C.raised, nil, 5) end end
  local cy = y + h - 23
  line(x + w - 107, cy, x + w - 97, cy, C.text, 1.6) line(x + w - 29, cy, x + w - 19, cy, C.text, 1.6) line(x + w - 24, cy - 5, x + w - 24, cy + 5, C.text, 1.6)
  label(x + w - 88, y + h - 31, ("%.0f%%"):format(S.zoom * 100), F.small, C.muted, 50, "centre")
  ImGui.DrawList_PopClipRect(G.draw)
  popup("nodemenu", node_menu)
  popup("graphmenu", function()
    item("Add a multiband", function() local i for _, x in ipairs(S.items or {}) do if x.builtin then i = x end end if i then add(i) end end)
    item("Add a container", function() local new = K.add(S.track, "Container", next_place(), "a container") if new then pick(new[1]) S.force = true end end)
    ImGui.Separator(ctx)
    item("Across", function() set_down(false) end, not S.down)
    item("Down", function() set_down(true) end, S.down)
    item("Fit the chain in the window", function() S.auto = true end, S.auto)
  end)
end

local function trial_bar(x, y, w)
  local t = S.trial
  box(x, y, w, 40, C.warning_dark, alpha(C.warning, .6), 7)
  label(x + 14, y + 11, "Trying " .. t.item.name, F.bold, C.warning, w - 440)
  local bx = x + w - 10
  local function right(id, bw, words, help, kind) bx = bx - bw local hit = button(id, bx, y + 7, bw, 26, words, kind, help) bx = bx - 6 return hit end
  if right("keep", 60, "Keep", "Leaves it in the chain", "accent") then later(function() end_trial(true) end) end
  if right("dropit", 70, "Drop it", "Takes it out again") then later(function() end_trial(false) end) end
  if right("nexttry", 74, "Try next", "Puts the next plugin in the list in its place") then later(function()
      local at = S.at
      repeat local before = S.at step_row(1) until S.at == before or current() and current() ~= t.item and current().kind == t.item.kind
      local i = current()
      if i and i ~= t.item and i.kind == t.item.kind then try(i) else S.at = at say("That was the last one in the list") end
    end) end
  local old = find(t.old)
  if old and right("instead", 180, "Instead of " .. D.short_name(old.name), "Bypasses " .. D.short_name(old.name) .. " while you listen. Keep then removes it.", t.instead and "accent" or nil) then later(trial_instead) end
end

-- -------------------------------------------------------------- quick view ---

-- The splits of a multiband, to drag, and a strip for each band
local function quick_multi(x, y, w, m, chosen)
  local track, fx, e = S.track, m.splitter.fx, m.box
  local on = r.TrackFX_GetEnabled(track, e.fx)
  local name = D.short_name(e.name)
  label(x + 14, y + 12, name, F.bold, C.text, 166)
  if button("quickon", x + 14, y + 36, 78, 24, on and "On" or "Bypassed", on and "accent" or "mute", "Switches the whole multiband on or off") then later(function() D.edit(track, (on and "Bypass " or "Enable ") .. name, function() r.TrackFX_SetEnabled(track, e.fx, not on) end) end) end
  if button("quickopen", x + 98, y + 36, 78, 24, "Window", nil, "Opens the splitter's own window, which also shows the sound") then later(function() toggle_window(fx) end) end
  label(x + 14, y + 74, "Bands", F.small, C.muted)
  for n = 2, K.BANDS do
    if button("bands" .. n, x + 14 + (n - 2) * 56, y + 92, 50, 24, tostring(n), n == m.count and "accent" or nil, "Effects in a band you take away stay there, and work again when it comes back") and n ~= m.count then later(function() set_bands(m, n) end) end
  end
  line(x + 190, y + 12, x + 190, y + QUICK - 12, C.hairline, 1)
  local px, pw, top, high = x + 204, w - 218, y + 12, 46
  local function at(hz) return px + pw * math.log(hz / 20) / math.log(1000) end
  area("splits", px, top, pw, high)
  local hover, ox, oy, mx = ImGui.IsItemHovered(ctx), U.screen(0, 0)
  mx = ImGui.GetMousePos(ctx) - ox
  local near, off
  for i = 1, m.count - 1 do local d = math.abs(mx - at(m.splits[i])) if d < 12 and (not off or d < off) then near, off = i, d end end
  local held = S.split
  if hover and near and ImGui.IsMouseDoubleClicked(ctx, 0) then
    held, S.split = nil, nil
    local p, start = K.PARAM.split(near), ({ 150, 1500, 6000 })[near]
    r.TrackFX_SetParamNormalized(track, fx, p, math.log(start / 20) / math.log(1000)) D.finish(track, fx, p)
  elseif ImGui.IsItemActivated(ctx) and near then held = { n = near, last = mx, x = at(m.splits[near]), fx = fx } S.split = held
  elseif held and held.fx == fx and ImGui.IsItemActive(ctx) then
    if mx ~= held.last then
      held.x, held.last, held.moved = held.x + (mx - held.last) * (ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and .2 or 1), mx, true
      local hz = 20 * 1000 ^ ((held.x - px) / pw)
      local low, top_ = held.n > 1 and m.splits[held.n - 1] * 1.12 or 20, held.n < m.count - 1 and m.splits[held.n + 1] / 1.12 or 20000
      r.TrackFX_SetParamNormalized(track, fx, K.PARAM.split(held.n), math.log(math.max(low, math.min(top_, hz)) / 20) / math.log(1000))
    end
  elseif held then if held.moved and held.fx == fx then D.finish(track, fx, K.PARAM.split(held.n)) end held, S.split = nil, nil end
  if hover and (near or held) then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeEW) end
  if not held then tip("Drag a line to move where the sound is split.\nHold Shift for fine control, double-click to reset.") end
  box(px, top, pw, high, C.well, C.border, 6)
  for b = 1, m.count do
    local from, to = b > 1 and at(m.splits[b - 1]) or px + 1, b < m.count and at(m.splits[b]) or px + pw - 1
    local s = m.state[b]
    box(from, top + 1, to - from, high - 2, alpha(s.heard and on and LANE[b] or C.dim, chosen == b and .34 or .2), nil, 0.01)
    if to - from > 30 then label(from + 4, top + 5, s.name, F.small, s.heard and on and LANE[b] or C.dim, to - from - 8, "centre") end
  end
  for i = 1, m.count - 1 do
    local lx, lit = at(m.splits[i]), held and held.n == i or not held and hover and near == i
    box(lx - 1, top + 1, 2, high - 2, lit and C.accent or C.text, nil, 0.01)
  end
  for i = 1, m.count - 1 do
    local lx, lit, words = at(m.splits[i]), held and held.n == i or not held and hover and near == i, hertz(m.splits[i])
    local tw = U.measure(words, F.small) + 12
    local tx = math.max(px + 2, math.min(px + pw - tw - 2, lx - tw / 2))
    local lower = i > 1 and lx - at(m.splits[i - 1]) < 64 and i % 2 == 0 -- close ones take turns in height
    box(tx, top + (lower and 4 or 25), tw, 18, lit and C.accent_dark or C.control, lit and C.accent or C.border, 4)
    label(tx + 6, top + (lower and 5 or 26), words, F.small, lit and C.accent or C.text)
  end
  local each = (pw + 10) / m.count
  for b = 1, m.count do
    local s, cx, cw = m.state[b], px + (b - 1) * each, each - 10
    box(cx, y + 71, 3, 16, s.heard and on and LANE[b] or C.dim, nil, 1.5)
    label(cx + 9, y + 70, s.name, F.body, s.heard and C.text or C.dim, cw - 66)
    if button("bandmute" .. b, cx + cw - 50, y + 68, 23, 21, "M", s.mute and "mute" or nil, "Mute this band") then later(function() mute_band(m, b) end) end
    if button("bandsolo" .. b, cx + cw - 23, y + 68, 23, 21, "S", s.solo and "warning" or nil, "Hear only this band, and others with solo on") then later(function() solo_band(m, b) end) end
    local p = K.PARAM.level(b)
    local new, done = U.slider("bandlevel" .. b, cx, y + 98, cw, r.TrackFX_GetParamNormalized(track, fx, p), select(2, r.TrackFX_GetFormattedParamValue(track, fx, p)), .8, "How loud this band is after its effects.\nDouble-click for 0 dB, hold Shift for fine control.")
    if new then r.TrackFX_SetParamNormalized(track, fx, p, new) end
    if done then D.finish(track, fx, p) end
  end
end

local function quick(x, y, w)
  box(x, y, w, QUICK, C.panel, C.border)
  local e, track = find(S.main), S.track
  if e then
    local part, band = K.part(e)
    local m = part == "band" and read_multi(e.list.holder.entry) or e.children and read_multi(e)
    if m then return quick_multi(x, y, w, m, band) end
  end
  if not e then
    label(x, y + QUICK / 2 - 22, "Click an effect to see its main controls here. Double-click it to open its window.", F.body, C.muted, w, "centre")
    label(x, y + QUICK / 2 + 2, S.down and "Drop a plugin between effects to run it in turn, at the side of one to run it beside, or on one to replace it." or "Drop a plugin between effects to run it in turn, above or below one to run it beside, or on one to replace it.", F.small, C.dim, w, "centre")
    return
  end
  local q = S.quick
  if not q or q.guid ~= e.guid then
    q = { guid = e.guid, pages = D.pages(track, e) }
    S.quick = q
  end
  local page = math.min(S.page[e.guid] or 1, #q.pages)
  local on = r.TrackFX_GetEnabled(track, e.fx)
  local left = 190
  label(x + 14, y + 12, D.short_name(e.name), F.bold, C.text, left - 24)
  if button("quickon", x + 14, y + 36, 78, 24, on and "On" or "Bypassed", on and "accent" or "mute", "Switches it on or off") then later(function() D.edit(track, (on and "Bypass " or "Enable ") .. D.short_name(e.name), function() r.TrackFX_SetEnabled(track, e.fx, not on) end) end) end
  if button("quickopen", x + 98, y + 36, 78, 24, "Window", nil, "Opens the plugin's own window") then later(function() r.TrackFX_Show(track, e.fx, r.TrackFX_GetFloatingWindow(track, e.fx) and 2 or 3) end) end
  local wet = r.TrackFX_GetParamFromIdent(track, e.fx, ":wet")
  if wet >= 0 then
    local moved = D.modulated(track, e.fx, wet)
    local share = D.value(track, e.fx, wet, moved)
    label(x + 14, y + 72, "Mix", F.small, C.muted)
    local new, done = U.slider("quickwet", x + 14, y + 89, left - 28, share, ("%.0f%%"):format(share * 100), 1, "How much of the effect is mixed in")
    if new then D.set(track, e.fx, wet, new, moved) end
    if done then D.finish(track, e.fx, wet) end
  end
  line(x + left, y + 12, x + left, y + QUICK - 12, C.hairline, 1)
  local px, pw = x + left + 14, w - left - 28
  if e.children then
    local count = 0 D.each(e.children, function() count = count + 1 end)
    label(px, y + 14, count == 1 and "1 effect inside" or count .. " effects inside", F.body, C.muted, pw)
    if button("savebox", px, y + 40, 130, 26, "Save as a chain", nil, "Saves this container and what is in it") then later(function() save(e.guid) end) end
    return
  end
  local bx = px
  if #q.pages > 1 then
    for i, p in ipairs(q.pages) do
      local bw = math.min(110, U.measure(p.name, F.small) + 16)
      if bx + bw > px + pw then break end
      if button("quickpage" .. i, bx, y + 9, bw, 20, p.name, i == page and "accent" or nil) then S.page[e.guid] = i end
      bx = bx + bw + 5
    end
  end
  local each = (pw + 10) / 4
  for i, p in ipairs(q.pages[page].list) do
    local column, row = (i - 1) % 4, (i - 1) // 4
    local cx, cy = px + column * each, y + 36 + row * 50
    local moved = D.modulated(track, e.fx, p)
    local share, name = D.value(track, e.fx, p, moved), D.param_name(track, e.fx, p)
    label(cx, cy, name, F.small, moved and C.blue or C.muted, each - 12)
    local new, done = U.slider("quick" .. i, cx, cy + 17, each - 10, share, select(2, r.TrackFX_GetFormattedParamValue(track, e.fx, p)), nil, name .. (moved and "\nSomething moves this control. This sets where it starts from." or "\nHold Shift for fine control."))
    if new then D.set(track, e.fx, p, new, moved) end
    if done then D.finish(track, e.fx, p) end
  end
  if #q.pages[page].list == 0 then label(px, y + 44, "This plugin shows REAPER no controls. Open its window instead.", F.body, C.dim, pw) end
end

-- ------------------------------------------------------------------ window ---

local function toolbar(w)
  local x = w - 12
  local function right(id, bw, words, help, kind, enabled) x = x - bw local hit = button(id, x, 16, bw, 26, words, kind, help, enabled) x = x - 6 return hit end
  local there = S.track ~= nil and S.list ~= nil
  local some = there and #real(S.list) > 0
  if right("fit", 46, "Fit", "Shows the whole chain", S.auto and "accent" or nil, there) then S.auto = true end
  if right("direction", 66, S.down and "Down" or "Across", "Which way the chain runs. Down fits more effects on the screen.", nil, there) then set_down(not S.down) end
  if right("levels", 66, "Levels", "Shows how loud it is between the steps while the song plays.\nIt puts small meters in the chain, and takes them out when you turn it off or close this window.", S.levels and "accent" or nil, there) then
    later(function()
      local on = not S.levels
      if not K.set_levels(S.track, on) then K.set_levels(S.track, false) say("Level_Tap.jsfx isn't installed in Effects/Grayman", true) end
      S.held, S.force = {}, true
    end)
  end
  if right("save", 92, "Save chain", "Saves the whole chain, to find it in the list on the left", nil, some) then later(function() save() end) end
  if right("lock", 118, S.locked and "Locked here" or "Follow selection", S.locked and "Shows this track whatever is selected" or "Shows the selected track. Click to stay on this one.", S.locked and "accent" or nil, there) then S.locked = not S.locked and S.track or nil end
  if there then
    local on = r.GetMediaTrackInfo_Value(S.track, "I_FXEN") > 0
    if right("chainon", 86, on and "Chain on" or "Chain off", "Switches all the track's effects on or off", on and "accent" or "mute") then
      later(function() D.edit(S.track, on and "Bypass all effects" or "Enable all effects", function() r.SetMediaTrackInfo_Value(S.track, "I_FXEN", on and 0 or 1) end) end)
    end
  end
end

local function keys()
  if not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) then return end
  local function hit(name, again) return ImGui.IsKeyPressed(ctx, ImGui["Key_" .. name], again or false) end
  local command = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut)
  if hit("DownArrow", true) then step_row(1) elseif hit("UpArrow", true) then step_row(-1) end
  if command and hit("F") then S.focus_search = true end
  if command and (hit("Equal", true) or hit("KeypadAdd", true)) then S.zoom_by = 1.25 elseif command and (hit("Minus", true) or hit("KeypadSubtract", true)) then S.zoom_by = 1 / 1.25
  elseif command and (hit("0") or hit("Keypad0")) then S.auto = true end
  if (hit("Enter") or hit("KeypadEnter")) and current() and not ImGui.IsPopupOpen(ctx, "", ImGui.PopupFlags_AnyPopup) then
    local i = current()
    if S.trial then later(function() end_trial(true) end) elseif command then later(function() try(i) end) else later(function() add(i) end) end
  end
  if S.typing then return end
  if command and hit("Z") then local redo = ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) later(function() r.Main_OnCommand(redo and 40030 or 40029, 0) end)
  elseif command and hit("D") then later(function() local e = find(S.main) local g = e and K.duplicate(S.track, e) if g then pick(g) end end)
  elseif hit("Delete") or hit("Backspace") then later(remove_picked)
  elseif hit("Space") then r.Main_OnCommandEx(40044, 0, 0)
  elseif hit("Escape") and not S.drag then pick(nil) end
end

local function window(w, h)
  local name = S.track and select(2, r.GetTrackName(S.track))
  local count = 0
  if S.list then D.each(S.list, function(e) if not e.children and not K.is_tap(e) and not K.part(e) then count = count + 1 end end) end
  local note = name and name .. "  -  " .. (count == 0 and "no effects" or count == 1 and "1 effect" or count .. " effects") or "No track selected"
  if S.message then note = S.message if r.time_precise() - S.said > 5 then S.message = nil end end
  U.header(w, "CHAIN / EDITOR", note, S.message and S.problem, { 14, 20, 9, 16 })
  toolbar(w)
  local x, y, gw = SIDE + 22, 70, w - SIDE - 34
  browser(12, y, h - y - 12)
  local top = y
  if S.trial then trial_bar(x, y, gw) top = y + 48 end
  graph(x, top, gw, h - top - QUICK - 20)
  quick(x, h - QUICK - 12, gw)
  keys()
end

r.atexit(function()
  if S.levels and S.track and D.valid(S.track) then K.set_levels(S.track, false) end
  r.set_action_options(8)
end)

local function loop()
  load() rescan()
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1180, 680, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 980, 480, 6000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    ImGui.End(ctx)
  end
  U.pop_style()
  if S.later then local job = S.later S.later = nil job() S.force = true end -- once nothing is being drawn from it any more
  if CHAIN_PROBE then CHAIN_PROBE(S, { set_down = set_down, wires = function() return wires end, read_multi = read_multi, K = K, D = D, B = B, ctx = ctx, nodes = function() return nodes end, gaps = function() return gaps end, G = G, sx = sx, sy = sy, screen = U.screen, pick = pick }) end
  if open then r.defer(loop) end
end
r.defer(loop)
