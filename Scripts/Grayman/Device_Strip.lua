-- @description Device Strip: the selected track's effects side by side, with their main controls
-- @author Graham
-- @version 0.2
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Shows the selected track's effects as devices. Drag them to reorder, turn their controls from pages of eight, by mouse or with a MIDI controller.

local r = reaper
local TITLE = "Device Strip"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local L = dofile(dir .. "Device_lib.lua")
local M = dofile(dir .. "Remote_lib.lua")
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip = U.alpha, U.box, U.label, U.button, U.area, U.tip
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

r.set_action_options(1 | 4) -- running it again closes it, and the action shows as on
r.atexit(function() r.set_action_options(8) end)

local HEAD, CELL_W, GAP, SIDE, CLOSED, PAGED = 32, 64, 22, 150, 168, 242 -- PAGED leaves room for a name beside the page and wet controls
local CELL, TIGHT = 92, 58 -- the height of a control, and the least it fits in
local S = { change = -1, read = 0, closed = {}, knobs = {}, page = {}, active = {}, find = "" }
local remote = { map = M.load(), read = M.reader(), hands = {} }

local function later(job) S.later = job end
local function undo_name(verb, e) return verb .. " " .. L.short_name(e.name) end

local function rescan()
  local track = S.locked and L.valid(S.locked) and S.locked or nil
  if S.locked and not track then S.locked = nil end
  track = track or r.GetSelectedTrack2(0, 0, true)
  local change, now = r.GetProjectStateChangeCount(0), r.time_precise()
  if track ~= S.track then S.track, S.force, S.moving, S.turning, S.scroll_to = track, true, nil, nil, 0 end
  if not track then S.list = nil return end
  if S.force or change ~= S.change or now - S.read > 1 then
    S.list, S.change, S.read, S.force = L.read(track), change, now, false
    local seen = {}
    L.each(S.list, function(e)
      local k = S.knobs[e.guid]
      if not k then
        k = { pages = L.pages(track, e) }
        k.page = math.min(S.page[e.guid] or 1, #k.pages)
        k.list = k.pages[k.page].list
        for i, p in ipairs(k.list) do k[i] = { p = p, switch = L.is_switch(track, e.fx, p) } end
      end
      -- Names can change, as Rack Manager's macros do.
      for _, one in ipairs(k) do one.name, one.modulated = L.param_name(track, e.fx, one.p), L.modulated(track, e.fx, one.p) end
      seen[e.guid], e.knobs = k, k
      e.wet = r.TrackFX_GetParamFromIdent(track, e.fx, ":wet")
      e.offline = r.TrackFX_GetOffline(track, e.fx)
    end)
    S.knobs = seen
  end
end
-- The device a controller turns: the last one touched on this track, or the first.
local function active()
  if not S.list then return end
  local key = S.track and r.GetTrackGUID(S.track)
  local e = S.active[key] and L.find(S.list, S.active[key])
  if not e then L.each(S.list, function(x) if not e and not x.children then e = x end end) end
  return e
end
local function activate(track, e) if not e.children then S.active[r.GetTrackGUID(track)] = e.guid end end
local function go_to_page(e, page) S.page[e.guid], S.knobs[e.guid], S.force = page, nil, true end
local function relearn() S.knobs, S.force = {}, true end

-- ---------------------------------------------------------------- popups ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function item(text, action, on, enabled) if ImGui.MenuItem(ctx, text, nil, on or false, enabled ~= false) then later(action) end end

local function choose_param(track, e)
  ImGui.SetNextItemWidth(ctx, 260)
  if ImGui.IsWindowAppearing(ctx) then ImGui.SetKeyboardFocusHere(ctx) S.param_find = "" end
  local _, text = ImGui.InputTextWithHint(ctx, "##param", "Find a control", S.param_find or "")
  S.param_find = text
  local count, shown = L.own_params(track, e.fx), 0
  if ImGui.BeginChild(ctx, "params", 260, 220) then
    for p = 0, count - 1 do
      local name = L.param_name(track, e.fx, p)
      if name ~= "" and U.matches(name, text) then
        shown = shown + 1
        if shown > 200 then ImGui.TextDisabled(ctx, "Type to see more") break end
        if ImGui.Selectable(ctx, name .. "##" .. p) then
          e.knobs.list[S.param_at] = p
          L.save_pages(track, e, e.knobs.pages) relearn()
          ImGui.CloseCurrentPopup(ctx)
        end
      end
    end
    ImGui.EndChild(ctx)
  end
end

local function device_menu(track, e)
  item(r.TrackFX_GetOpen(track, e.fx) and "Close window" or "Open window", function() r.TrackFX_Show(track, e.fx, r.TrackFX_GetOpen(track, e.fx) and 2 or 3) end)
  local delta = r.TrackFX_GetParamFromIdent(track, e.fx, ":delta")
  local soloed = delta >= 0 and r.TrackFX_GetParam(track, e.fx, delta) > .5
  item("Hear only what it changes", function() L.edit(track, undo_name("Delta solo", e), function() r.TrackFX_SetParam(track, e.fx, delta, soloed and 0 or 1) end) end, soloed, delta >= 0)
  item("Offline", function() L.edit(track, undo_name("Offline", e), function() r.TrackFX_SetOffline(track, e.fx, not e.offline) end) end, e.offline)
  ImGui.Separator(ctx)
  item("Rename...", function()
    local ok, name = r.GetUserInputs("Rename " .. L.short_name(e.name), 1, "Name (empty for its own),extrawidth=160", select(2, r.TrackFX_GetNamedConfigParm(track, e.fx, "renamed_name")))
    if ok then L.edit(track, undo_name("Rename", e), function() r.TrackFX_SetNamedConfigParm(track, e.fx, "renamed_name", name) end) end
  end)
  item("Duplicate", function() L.drop(track, e, e.list, e.pos + 1, true) end)
  if not e.children then
    local _, own = L.pages(track, e)
    item("Show its usual controls", function() L.reset_pages(track, e) S.page[e.guid] = nil relearn() end, false, own)
  end
  ImGui.Separator(ctx)
  item("Remove", function() L.remove(track, e) end)
end

local function knob_menu(track, e, i)
  local one = e.knobs[i]
  ImGui.TextDisabled(ctx, one.name)
  local function change(edit) edit(e.knobs.list) L.save_pages(track, e, e.knobs.pages) relearn() end
  item("Show another control here...", function() S.param_at, S.param_for = i, e.guid S.open_param = true end)
  item("Move left", function() change(function(l) l[i], l[i - 1] = l[i - 1], l[i] end) end, false, i > 1)
  item("Move right", function() change(function(l) l[i], l[i + 1] = l[i + 1], l[i] end) end, false, i < #e.knobs)
  item("Remove from the strip", function() change(function(l) table.remove(l, i) end) end)
  ImGui.Separator(ctx)
  item("Modulate...", function() r.TrackFX_SetNamedConfigParm(track, e.fx, "param." .. one.p .. ".mod.visible", "1") end)
  item("Show its envelope", function() L.edit(track, "Show envelope", function() r.GetFXEnvelope(track, e.fx, one.p, true) end) r.TrackList_AdjustWindows(false) end)
end

local function page_menu(track, e)
  local pages, at = e.knobs.pages, e.knobs.page
  local function save(page) L.save_pages(track, e, pages) S.page[e.guid] = page relearn() end
  for i, p in ipairs(pages) do item(p.name .. "##" .. i, function() go_to_page(e, i) end, i == at) end
  ImGui.Separator(ctx)
  item("Add a page", function() table.insert(pages, at + 1, { name = "Page " .. #pages + 1, list = {} }) save(at + 1) end, false, #pages < L.PAGES)
  item("Rename page...", function()
    local ok, name = r.GetUserInputs("Rename page", 1, "Name,extrawidth=160,separator=|", pages[at].name)
    if ok then pages[at].name = name save(at) end
  end)
  item("Move page earlier", function() pages[at], pages[at - 1] = pages[at - 1], pages[at] save(at - 1) end, false, at > 1)
  item("Remove page", function() table.remove(pages, at) save(math.max(1, at - 1)) end, false, #pages > 1)
end

-- Listing every plugin takes REAPER a second or two, so it is done a little at a time.
local function load_plugins()
  if S.all_plugins then return end
  S.plugins = S.plugins or {}
  local start = r.time_precise()
  repeat
    local ok, name, ident = r.EnumInstalledFX(#S.plugins)
    if not ok then S.all_plugins = true return end
    S.plugins[#S.plugins + 1] = name ~= "" and name or ident
  until r.time_precise() - start > .008
end
local function add_menu(track)
  load_plugins()
  if ImGui.IsWindowAppearing(ctx) then ImGui.SetKeyboardFocusHere(ctx) S.find = "" end
  ImGui.SetNextItemWidth(ctx, 340)
  local _, text = ImGui.InputTextWithHint(ctx, "##plugin", S.all_plugins and "Find a plugin" or "Find a plugin (still listing)", S.find)
  S.find = text
  local function add(name) later(function() local fx = L.add(track, name) if fx then S.to_end = 3 end end) ImGui.CloseCurrentPopup(ctx) end
  if ImGui.BeginChild(ctx, "plugins", 340, 260) then
    local first, shown = nil, 0
    for i, name in ipairs(S.plugins) do
      if U.matches(name, text) then
        shown, first = shown + 1, (text ~= "" and first) or first or name
        if shown > 150 then ImGui.TextDisabled(ctx, "Type to see more") break end
        if ImGui.Selectable(ctx, name .. "##" .. i) then add(name) end
      end
    end
    if shown == 0 then ImGui.TextDisabled(ctx, "Nothing matches") end
    if first and text ~= "" and ImGui.IsKeyPressed(ctx, ImGui.Key_Enter) then add(first) end
    ImGui.EndChild(ctx)
  end
end

-- --------------------------------------------------------------- devices ---

local FROM, SWEEP = math.pi * .75, math.pi * 1.5
local function knob(track, e, i, x, y, cell, live)
  local one = e.knobs[i]
  local id = "knob" .. e.guid .. i
  area(id, x, y, CELL_W, cell - 2)
  if ImGui.IsItemActivated(ctx) then activate(track, e) end
  local hover, turning = ImGui.IsItemHovered(ctx), S.turning
  local share = L.value(track, e.fx, one.p, one.modulated)
  if ImGui.IsItemClicked(ctx, 1) then S.menu_knob = i ImGui.OpenPopup(ctx, "knobmenu" .. e.guid) end
  if one.switch then
    if ImGui.IsItemClicked(ctx, 0) then share = share > .5 and 0 or 1 L.set(track, e.fx, one.p, share, one.modulated) L.finish(track, e.fx, one.p) end
  elseif ImGui.IsItemActivated(ctx) then S.turning = { id = id, at = share }
  elseif turning and turning.id == id then
    if ImGui.IsItemActive(ctx) then
      local _, dy = ImGui.GetMouseDelta(ctx)
      if dy ~= 0 then
        turning.at = math.max(0, math.min(1, turning.at - dy * (ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and .0007 or .005)))
        turning.moved = true
        L.set(track, e.fx, one.p, turning.at, one.modulated)
      end
      share = turning.at
    else
      if turning.moved then L.finish(track, e.fx, one.p) end
      S.turning = nil
    end
  end
  local held = S.turning and S.turning.id == id
  local ink = live and C.accent or C.dim
  local small = cell < 72
  local radius, names = small and 13 or 18, small and y + 29 or y + 43
  local cx, cy = x + CELL_W / 2, y + radius + 3
  if one.switch then
    local on = share > .5
    box(cx - 15, cy - 8, 30, 16, on and live and C.accent_dark or C.well, on and alpha(ink, .8) or hover and C.dim or C.border, 8)
    U.dot(on and cx + 7 or cx - 7, cy, 4.5, on and ink or C.dim)
  else
    U.dot(cx, cy, radius - 3, (hover or held) and C.raised or C.control)
    U.arc(cx, cy, radius, FROM, FROM + SWEEP, C.border, 3)
    if share > .002 then U.arc(cx, cy, radius, FROM, FROM + SWEEP * share, ink, 3) end
    local a = FROM + SWEEP * share
    U.line(cx + math.cos(a) * radius * .3, cy + math.sin(a) * radius * .3, cx + math.cos(a) * radius * .7, cy + math.sin(a) * radius * .7, live and C.text or C.dim, 2)
  end
  local hand = remote.hands[i]
  if hand and hand.waiting == e.guid and not one.switch then -- where the controller's knob is, until it catches up
    local b = FROM + SWEEP * hand.at
    U.line(cx + math.cos(b) * (radius - 4), cy + math.sin(b) * (radius - 4), cx + math.cos(b) * (radius + 4), cy + math.sin(b) * (radius + 4), C.warning, 2.5)
  end
  if one.modulated then U.dot(x + CELL_W - 10, y + 6, 3, C.blue) end
  local _, value = r.TrackFX_GetFormattedParamValue(track, e.fx, one.p)
  label(x + 2, names, one.name, F.small, live and C.muted or C.dim, CELL_W - 4, "centre")
  label(x + 2, names + (small and 12 or 14), value, F.small, live and C.text or C.dim, CELL_W - 4, "centre")
  if not held then tip(one.name .. ": " .. value .. (one.modulated and "\nSomething moves this control. Turning it sets where it starts from." or "") .. (one.switch and "\nClick to switch. Right-click for more." or "\nDrag up or down, with Shift for fine control. Right-click for more.")) end
end

-- Rows of controls, and the height of each.
local function rows_for(h)
  local rows = math.max(1, math.floor((h - HEAD - 10) / TIGHT))
  if rows == 3 then rows = 2 end -- eight controls make even rows of 1, 2 or 4
  rows = math.min(rows, L.KNOBS // 2)
  return rows, math.min(CELL, (h - HEAD - 10) / rows)
end
local function columns(e, h)
  local shown = math.min(L.KNOBS, #e.knobs + 1) -- with room for the plus
  if #e.knobs.pages > 1 then shown = L.KNOBS end -- the same width on every page
  return math.max(2, math.ceil(shown / (rows_for(h))))
end
local function width(e, h)
  if e.children then
    if S.closed[e.guid] then return CLOSED end
    local w = 10
    for _, c in ipairs(e.children) do w = w + width(c, h - HEAD - 8) + GAP end
    return math.max(CLOSED + 20, w + GAP - 10)
  end
  if S.closed[e.guid] then return CLOSED end
  return math.max(#e.knobs.pages > 1 and PAGED or CLOSED, columns(e, h) * CELL_W + 16)
end

local draw_list
local function device(track, e, x, y, h, live)
  local w = width(e, h)
  local chosen = e == S.current and M.any(remote.map)
  local on = r.TrackFX_GetEnabled(track, e.fx)
  live = live and on and not e.offline
  local closed, moved = S.closed[e.guid], S.moving and S.moving.guid == e.guid and S.moving.far
  box(x, y, w, h, e.children and C.workspace or C.panel, e.children and alpha(C.accent, live and .35 or .15) or chosen and C.accent or C.border, 7)
  box(x + 1, y + 1, w - 2, HEAD - 2, moved and C.accent_dark or C.control, nil, 6)

  if area("power" .. e.guid, x, y, 28, HEAD) then later(function() L.edit(track, undo_name(on and "Bypass" or "Enable", e), function() r.TrackFX_SetEnabled(track, e.fx, not on) end) end) end
  local over = ImGui.IsItemHovered(ctx) tip(on and "On. Click to bypass." or "Bypassed. Click to switch on.")
  if on and live then U.dot(x + 15, y + HEAD / 2, 7.5, alpha(C.accent, .2)) U.dot(x + 15, y + HEAD / 2, 4.5, C.accent)
  else U.arc(x + 15, y + HEAD / 2, 4, 0, math.pi * 2, over and C.muted or C.dim, 1.5) end

  local has_wet = e.wet >= 0
  local paged = e.knobs.pages and #e.knobs.pages > 1 and not closed
  local name_w = w - 28 - 24 - (has_wet and 50 or 0) - (paged and 70 or 0)
  area("name" .. e.guid, x + 28, y, name_w, HEAD)
  if ImGui.IsItemActivated(ctx) then local mx, my = ImGui.GetMousePos(ctx) S.moving = { guid = e.guid, x = mx, y = my } activate(track, e) end
  if ImGui.IsItemDeactivated(ctx) and S.moving and S.moving.guid == e.guid then
    if not S.moving.far then later(function() r.TrackFX_Show(track, e.fx, r.TrackFX_GetFloatingWindow(track, e.fx) and 2 or 3) end) S.moving = nil
    else S.moving.drop = true end
  end
  if ImGui.IsItemClicked(ctx, 1) then ImGui.OpenPopup(ctx, "menu" .. e.guid) end
  if not S.moving then tip(e.name .. (e.offline and " (offline)" or "") .. "\nClick to open its window, drag to move it, right-click for more.") end
  label(x + 30, y + 8, L.short_name(e.name), F.bold, live and C.text or C.dim, name_w - 4)

  if paged then
    local px, k = x + 28 + name_w, e.knobs
    if button("page" .. e.guid, px, y + 5, 66, 22, k.pages[k.page].name, nil, ("Page %d of %d: %s\nClick to choose, or scroll."):format(k.page, #k.pages, k.pages[k.page].name)) then activate(track, e) ImGui.OpenPopup(ctx, "pages" .. e.guid) end
    if ImGui.IsItemHovered(ctx) then
      local wheel = ImGui.GetMouseWheel(ctx)
      S.wheel_used = true
      if wheel ~= 0 then local to = math.max(1, math.min(#k.pages, k.page + (wheel < 0 and 1 or -1))) if to ~= k.page then later(function() activate(track, e) go_to_page(e, to) end) end end
    end
  end
  if has_wet then
    local wx, share = x + w - 74, r.TrackFX_GetParamNormalized(track, e.fx, e.wet)
    local modulated = L.modulated(track, e.fx, e.wet)
    if modulated then share = L.value(track, e.fx, e.wet, true) end
    local new, done = U.slider("wet" .. e.guid, wx, y + 4, 48, share, ("%.0f%%"):format(share * 100), 1, "Wet: how much of the effect is mixed in. Double-click for 100%.")
    if new then L.set(track, e.fx, e.wet, new, modulated) end
    if done then L.finish(track, e.fx, e.wet) end
  end
  if area("fold" .. e.guid, x + w - 24, y, 22, HEAD) then S.closed[e.guid] = not closed end
  U.chevron(x + w - 13, y + HEAD / 2, ImGui.IsItemHovered(ctx) and C.text or C.dim, not closed) tip(closed and "Show its controls" or "Hide its controls")

  popup("menu" .. e.guid, function() device_menu(track, e) end)
  popup("pages" .. e.guid, function() page_menu(track, e) end)
  if closed then
    label(x + 12, y + HEAD + 12, e.children and #e.children .. (#e.children == 1 and " effect" or " effects") or e.offline and "Offline" or "", F.small, C.dim, w - 24)
  elseif e.children then
    draw_list(track, e.children, x + 10, y + HEAD, h - HEAD - 8, live, x + w)
  else
    local cols, open = columns(e, h), S.open_param and S.param_for == e.guid
    local left, _, cell = x + (w - cols * CELL_W) / 2, rows_for(h)
    for i = 1, #e.knobs do knob(track, e, i, left + ((i - 1) % cols) * CELL_W, y + HEAD + 8 + (i - 1) // cols * cell, cell, live) end
    if #e.knobs < L.KNOBS then
      local i = #e.knobs + 1
      local kx, ky = left + ((i - 1) % cols) * CELL_W + CELL_W / 2, y + HEAD + 8 + (i - 1) // cols * cell + 20
      if area("more" .. e.guid, kx - 18, ky - 18, 36, 36) then S.param_at, S.param_for, open = i, e.guid, true end
      local ink = ImGui.IsItemHovered(ctx) and C.text or C.dim tip("Show another control")
      U.line(kx - 5, ky, kx + 5, ky, ink) U.line(kx, ky - 5, kx, ky + 5, ink)
    end
    if open then S.open_param = nil ImGui.OpenPopup(ctx, "param" .. e.guid) end
    popup("knobmenu" .. e.guid, function() if e.knobs[S.menu_knob] then knob_menu(track, e, S.menu_knob) end end)
    popup("param" .. e.guid, function() choose_param(track, e) end)
  end
  return w
end

-- Draws effects side by side. Between them are the places where a dragged one can go.
function draw_list(track, list, x, y, h, live, right)
  local sx, sy = U.screen(0, y)
  for i, e in ipairs(list) do
    S.gaps[#S.gaps + 1] = { list = list, gap = i - 1, x = sx + x - GAP / 2, y = sy, h = h }
    local w = width(e, h)
    if S.reveal == e.guid then -- a controller moved to it
      S.reveal = nil
      if x < S.view + 14 then ImGui.SetScrollX(ctx, x - 14) elseif x + w > S.view + S.view_w - 14 then ImGui.SetScrollX(ctx, x + w - S.view_w + 14) end
    end
    if x + w >= S.view and x <= S.view + S.view_w then device(track, e, x, y, h, live) end -- only what can be seen
    x = x + w
    if i < #list then
      local mid, cy = x + GAP / 2, y + h / 2
      if list[i + 1].parallel then U.line(mid - 2, cy - 6, mid - 2, cy + 6, C.accent) U.line(mid + 2, cy - 6, mid + 2, cy + 6, C.accent)
      else U.line(mid - 5, cy, mid + 5, cy, C.dim) U.line(mid + 2, cy - 3, mid + 5, cy, C.dim) U.line(mid + 2, cy + 3, mid + 5, cy, C.dim) end
    end
    x = x + GAP
  end
  if #list == 0 and list.holder then label(x, y + 10, "Empty. Drop effects here.", F.small, C.dim, right - x - 10) end
  S.gaps[#S.gaps + 1] = { list = list, gap = #list, x = sx + x - GAP / 2, y = sy, h = h }
  return x
end

-- Follows a dragged device, shows where it would go, and puts it there.
local function moving(track, left, right)
  local m = S.moving
  if not m then return end
  local mx, my = ImGui.GetMousePos(ctx)
  if not m.far then if math.abs(mx - m.x) + math.abs(my - m.y) < 6 then return end m.far = true end
  if ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then S.moving = nil return end
  -- Once it copies it goes on copying, as the key is often let go just before the mouse button
  m.copy = m.copy or ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut)
  local e, copy = L.find(S.list, m.guid), m.copy
  if not e then S.moving = nil return end
  local best, score
  for _, g in ipairs(S.gaps) do
    -- Inside a container's own area its places win over the ones around it.
    local far = math.abs(mx - g.x) + (my < g.y - 4 and 400 or 0) + (my >= g.y and g.list.holder and -14 or 0)
    if far < 400 and L.can_drop(e, g.list, g.gap, copy) and (not best or far < score) then best, score = g, far end
  end
  local front = ImGui.GetForegroundDrawList(ctx)
  if best and best.x >= left - 12 and best.x <= right + 12 then
    ImGui.DrawList_AddRectFilled(front, best.x - 1.5, best.y + 2, best.x + 1.5, best.y + best.h - 2, C.accent, 1.5)
  end
  local text = (copy and "Copy " or "") .. L.short_name(e.name)
  local w = U.measure(text, F.bold) + 24
  ImGui.DrawList_AddRectFilled(front, mx + 12, my + 8, mx + 12 + w, my + 34, C.accent_dark, 5) ImGui.DrawList_AddRect(front, mx + 12, my + 8, mx + 12 + w, my + 34, C.accent, 5)
  ImGui.PushFont(ctx, F.bold) ImGui.DrawList_AddText(front, mx + 24, my + 13, C.text, text) ImGui.PopFont(ctx)
  if m.drop then
    S.moving = nil
    if best then later(function() L.drop(track, e, best.list, best.gap, copy) end) end
  end
end

-- ------------------------------------------------------------ controller ---

local function drop_hands() for _, h in pairs(remote.hands) do h.has, h.set, h.waiting = nil, nil, nil end end

local function step_device(by)
  local list, at = {}, 1
  L.each(S.list, function(e) if not e.children then list[#list + 1] = e if e == S.current then at = #list end end end)
  local e = list[math.max(1, math.min(#list, at + by))]
  if e then activate(S.track, e) S.reveal = e.guid end
end

-- Runs whether or not the strip can be seen, such as behind another tab.
local function controller()
  local events, map, now = remote.read(), remote.map, r.time_precise()
  if remote.learning then
    for _, event in ipairs(events) do
      local done = M.learn(remote.learning, event)
      if done then
        if done.button then map.buttons[done.button] = done.control else map.knobs, map.mode = done.knobs, M.voted(done) end
        M.save(map) remote.learning = nil drop_hands()
        break
      end
    end
    return
  end
  if not S.track or not S.list or not L.valid(S.track) then return end
  S.current = active()
  local e = S.current
  local place = e and e.guid .. e.knobs.page
  if place ~= remote.place then remote.place = place drop_hands() end
  for _, event in ipairs(events) do
    for name, control in pairs(map.buttons) do
      if control == event.control and event.value > 0 and e then
        local by = name:find("^next") and 1 or -1
        if name:find("device") then step_device(by)
        else go_to_page(e, math.max(1, math.min(#e.knobs.pages, e.knobs.page + by))) S.reveal = e.guid end
        return -- the rest would go to the old page
      end
    end
    for i = 1, M.KNOBS do
      local one = map.knobs[i] == event.control and e and e.knobs[i]
      if one then
        local hand = remote.hands[i] or {}
        remote.hands[i] = hand
        local share = L.value(S.track, e.fx, one.p, one.modulated)
        local new = M.turn(map, hand, share, event.value)
        hand.waiting = not new and e.guid or nil
        if new then
          if one.switch then
            local want = new > share and 1 or new < share and 0 or share
            if map.mode == "absolute" then want = new >= .5 and 1 or 0 end
            new = want
          end
          if new ~= share then L.set(S.track, e.fx, one.p, new, one.modulated) hand.open, hand.fx, hand.p, hand.track = now, e.guid, one.p, S.track end
          hand.set = new
        end
      end
    end
  end
  -- A knob has no end to its movement, so a pause ends the change.
  for _, hand in pairs(remote.hands) do
    if hand.open and now - hand.open > .4 then
      hand.open = nil
      local x = L.valid(hand.track) and L.find(L.read(hand.track), hand.fx)
      if x then L.finish(hand.track, x.fx, hand.p) end
    end
  end
end

local function controller_menu()
  local map, learning = remote.map, remote.learning
  ImGui.PushFont(ctx, F.bold) ImGui.Text(ctx, "MIDI controller") ImGui.PopFont(ctx)
  if learning then
    if learning.button then
      for _, b in ipairs(M.BUTTONS) do if b[1] == learning.button then ImGui.Text(ctx, "Press the button for: " .. b[2]) end end
    else
      ImGui.Text(ctx, "Turn your eight knobs one after another, each a little way.")
      ImGui.TextDisabled(ctx, #learning.knobs == 0 and "Waiting for the first knob" or #learning.knobs .. " of 8 found")
    end
    if ImGui.Button(ctx, "Cancel") then remote.learning = nil end
    return
  end
  ImGui.TextDisabled(ctx, "It turns the outlined device, on whichever track the strip shows.")
  local known = 0 for _ in pairs(map.knobs) do known = known + 1 end
  if ImGui.Button(ctx, known > 0 and "Learn the knobs again" or "Learn eight knobs") then remote.learning = M.learn_knobs() end
  if known > 0 then ImGui.SameLine(ctx) ImGui.TextDisabled(ctx, M.describe(map.knobs[1] or select(2, next(map.knobs))) .. " and " .. known - 1 .. " more") end
  for _, b in ipairs(M.BUTTONS) do
    if ImGui.Button(ctx, b[2]) then remote.learning = { button = b[1] } end
    ImGui.SameLine(ctx) ImGui.TextDisabled(ctx, map.buttons[b[1]] and M.describe(map.buttons[b[1]]) or "Click, then press a button")
  end
  ImGui.Separator(ctx)
  ImGui.TextDisabled(ctx, "What the knobs send")
  ImGui.PushStyleColor(ctx, ImGui.Col_FrameBg, C.raised) ImGui.PushStyleColor(ctx, ImGui.Col_FrameBgHovered, C.border)
  for _, mode in ipairs(M.MODES) do if ImGui.RadioButton(ctx, mode[2], map.mode == mode[1]) then map.mode = mode[1] M.save(map) drop_hands() end end
  if map.mode == "absolute" then
    local changed, on = ImGui.Checkbox(ctx, "Wait until a knob reaches the control's value", map.pickup)
    if changed then map.pickup = on M.save(map) drop_hands() end
  end
  ImGui.PopStyleColor(ctx, 2)
  if M.any(map) and ImGui.Button(ctx, "Forget this controller") then remote.map = { knobs = {}, buttons = {}, mode = "absolute", pickup = true } M.save(remote.map) drop_hands() end
end

-- ---------------------------------------------------------------- window ---

local function side(track, h)
  box(0, 0, SIDE, h, C.panel, nil, .01) box(SIDE - 1, 0, 1, h, C.border, nil, .01)
  box(0, 0, 4, h, U.track_colour(track), nil, .01)
  local master = track == r.GetMasterTrack(0)
  local name = select(2, r.GetTrackName(track))
  label(16, 12, master and "Master" or name, F.bold, C.text, SIDE - 26)
  local total = 0 L.each(S.list, function(e) if not e.children then total = total + 1 end end)
  label(16, 31, total == 0 and "No effects" or total == 1 and "1 effect" or total .. " effects", F.small, C.muted, SIDE - 26)
  local on = r.GetMediaTrackInfo_Value(track, "I_FXEN") > 0
  local y = 56
  if button("chain", 14, y, SIDE - 28, 24, on and "Effects on" or "Effects off", on and "accent" or "mute", "Switches every effect on this track on or off") then
    later(function() L.edit(track, on and "Bypass all effects" or "Enable all effects", function() r.SetMediaTrackInfo_Value(track, "I_FXEN", on and 0 or 1) end) end)
  end
  if h >= 118 and button("lock", 14, y + 30, SIDE - 28, 24, S.locked and "Locked here" or "Follow selection", S.locked and "accent" or nil, S.locked and "Shows this track whatever is selected. Click to follow the selection again." or "Shows the selected track. Click to stay on this one.") then
    S.locked = not S.locked and track or nil
  end
  if h >= 178 then
    if button("controller", 14, y + 90, SIDE - 28, 24, remote.learning and "Learning..." or "Controller", remote.learning and "warning" or M.any(remote.map) and "accent" or nil, "Set up a hardware MIDI controller") then ImGui.OpenPopup(ctx, "controller") end
    popup("controller", controller_menu)
  end
  if h >= 148 then
    local docked = ImGui.GetWindowDockID(ctx) ~= 0
    if button("dock", 14, y + 60, SIDE - 28, 24, docked and "Undock" or "Dock", nil, docked and "Makes this a window of its own" or "Puts the strip in REAPER's docker") then
      if docked then S.dock = 0
      else
        S.dock = -1
        for i = 0, 15 do if r.DockGetPosition(i) == 0 then S.dock = -1 - i break end end -- the first one at the bottom
      end
    end
  end
end

local function strip(track, w, h)
  ImGui.SetCursorScreenPos(ctx, U.screen(SIDE, 0))
  if S.scroll_to then ImGui.SetNextWindowScroll(ctx, S.scroll_to, 0) S.scroll_to = nil end
  if S.to_end then -- once the new device has been measured
    S.to_end = S.to_end - 1
    ImGui.SetNextWindowScroll(ctx, 1e6, 0)
    if S.to_end == 0 then S.to_end = nil end
  end
  if not ImGui.BeginChild(ctx, "strip", w - SIDE, h, 0, ImGui.WindowFlags_HorizontalScrollbar | ImGui.WindowFlags_NoScrollWithMouse) then return end
  local left = ImGui.GetWindowPos(ctx)
  S.view, S.view_w, S.gaps = ImGui.GetScrollX(ctx), w - SIDE, {}
  if ImGui.IsWindowHovered(ctx, ImGui.HoveredFlags_ChildWindows) and not ImGui.IsPopupOpen(ctx, "", ImGui.PopupFlags_AnyPopup) then
    local down, across = ImGui.GetMouseWheel(ctx)
    if S.wheel_used then S.wheel_used = nil elseif down ~= 0 or across ~= 0 then ImGui.SetScrollX(ctx, S.view - (down + across) * 60) end
  end
  local mx = ImGui.GetMousePos(ctx)
  if S.moving and S.moving.far then -- near an edge, a drag scrolls
    if mx < left + 40 then ImGui.SetScrollX(ctx, S.view - 12) elseif mx > left + w - SIDE - 40 then ImGui.SetScrollX(ctx, S.view + 12) end
  end
  U.nested(function()
    local tall = h - 24
    local x = draw_list(track, S.list, 14, 8, tall, r.GetMediaTrackInfo_Value(track, "I_FXEN") > 0, w)
    if #S.list == 0 then label(x + 4, 8 + tall / 2 - 22, "No effects on this track yet", F.bold, C.muted) x = x + 4 end
    local add_w, add_h = 44, #S.list == 0 and 28 or tall
    if #S.list == 0 then
      if button("add", x, 8 + tall / 2 + 2, 120, 28, "Add an effect", "accent") then ImGui.OpenPopup(ctx, "addfx") end
      add_w = 180
    else
      if area("add", x, 8, add_w, add_h) then ImGui.OpenPopup(ctx, "addfx") end
      local over = ImGui.IsItemHovered(ctx) tip("Add an effect")
      box(x, 8, add_w, add_h, over and C.control or C.workspace, over and C.dim or C.border, 7)
      local cx, cy, ink = x + add_w / 2, 8 + add_h / 2, over and C.text or C.dim
      U.line(cx - 7, cy, cx + 7, cy, ink, 2) U.line(cx, cy - 7, cx, cy + 7, ink, 2)
    end
    popup("addfx", function() add_menu(track) end)
    moving(track, left, left + w - SIDE)
    return x + add_w + 14, 8 + tall
  end)
  ImGui.EndChild(ctx)
end

local function loop()
  rescan()
  controller()
  U.push_style()
  if S.dock then ImGui.SetNextWindowDockID(ctx, S.dock) S.dock = nil end
  ImGui.SetNextWindowSize(ctx, 1180, 262, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 480, 150, 8000, 700)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    local w, h = ImGui.GetContentRegionAvail(ctx)
    if S.track and S.list and L.valid(S.track) then side(S.track, h) strip(S.track, w, h)
    else label(0, h / 2 - 20, "No track selected", F.title, C.muted, w, "centre") label(0, h / 2 + 8, "Select a track to see its effects here.", F.body, C.dim, w, "centre") end
    ImGui.End(ctx)
  end
  U.pop_style()
  -- Changes to the chain wait until the window is drawn, because they make the list out of date.
  if S.later then local job = S.later S.later = nil job() S.force = true end
  if open then r.defer(loop) end
end

r.defer(loop)
