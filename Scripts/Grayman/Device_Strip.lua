-- @description Device Strip: the selected track's effects side by side, with their main controls
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Shows the selected track's effects as devices. Drag them to reorder, turn their controls, switch them on and off.

local r = reaper
local TITLE = "Device Strip"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local L = dofile(dir .. "Device_lib.lua")
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip = U.alpha, U.box, U.label, U.button, U.area, U.tip
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

r.set_action_options(1 | 4) -- running it again closes it, and the action shows as on
r.atexit(function() r.set_action_options(8) end)

local HEAD, CELL_W, GAP, SIDE, CLOSED = 32, 64, 22, 150, 168
local CELL, TIGHT = 92, 58 -- the height of a control, and the least it fits in
local S = { change = -1, read = 0, closed = {}, knobs = {}, find = "" }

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
        k = { list = L.knobs(track, e) }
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
          local list, at = {}, S.param_at
          for i, q in ipairs(e.knobs.list) do list[i] = q end
          list[at] = p
          L.save_knobs(track, e, list) relearn()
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
    local _, own = L.knobs(track, e)
    item("Show its usual controls", function() L.reset_knobs(track, e) relearn() end, false, own)
  end
  ImGui.Separator(ctx)
  item("Remove", function() L.remove(track, e) end)
end

local function knob_menu(track, e, i)
  local one = e.knobs[i]
  ImGui.TextDisabled(ctx, one.name)
  local function change(edit) local list = {} for n, p in ipairs(e.knobs.list) do list[n] = p end edit(list) L.save_knobs(track, e, list) relearn() end
  item("Show another control here...", function() S.param_at, S.param_for = i, e.guid S.open_param = true end)
  item("Move left", function() change(function(l) l[i], l[i - 1] = l[i - 1], l[i] end) end, false, i > 1)
  item("Move right", function() change(function(l) l[i], l[i + 1] = l[i + 1], l[i] end) end, false, i < #e.knobs)
  item("Remove from the strip", function() change(function(l) table.remove(l, i) end) end)
  ImGui.Separator(ctx)
  item("Modulate...", function() r.TrackFX_SetNamedConfigParm(track, e.fx, "param." .. one.p .. ".mod.visible", "1") end)
  item("Show its envelope", function() L.edit(track, "Show envelope", function() r.GetFXEnvelope(track, e.fx, one.p, true) end) r.TrackList_AdjustWindows(false) end)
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
local function columns(e, h) return math.max(2, math.ceil((#e.knobs + (#e.knobs < L.KNOBS and 1 or 0)) / (rows_for(h)))) end
local function width(e, h)
  if e.children then
    if S.closed[e.guid] then return CLOSED end
    local w = 10
    for _, c in ipairs(e.children) do w = w + width(c, h - HEAD - 8) + GAP end
    return math.max(CLOSED + 20, w + GAP - 10)
  end
  return S.closed[e.guid] and CLOSED or math.max(CLOSED, columns(e, h) * CELL_W + 16)
end

local draw_list
local function device(track, e, x, y, h, live)
  local w = width(e, h)
  local on = r.TrackFX_GetEnabled(track, e.fx)
  live = live and on and not e.offline
  local closed, moved = S.closed[e.guid], S.moving and S.moving.guid == e.guid and S.moving.far
  box(x, y, w, h, e.children and C.workspace or C.panel, e.children and alpha(C.accent, live and .35 or .15) or C.border, 7)
  box(x + 1, y + 1, w - 2, HEAD - 2, moved and C.accent_dark or C.control, nil, 6)

  if area("power" .. e.guid, x, y, 28, HEAD) then later(function() L.edit(track, undo_name(on and "Bypass" or "Enable", e), function() r.TrackFX_SetEnabled(track, e.fx, not on) end) end) end
  local over = ImGui.IsItemHovered(ctx) tip(on and "On. Click to bypass." or "Bypassed. Click to switch on.")
  if on and live then U.dot(x + 15, y + HEAD / 2, 7.5, alpha(C.accent, .2)) U.dot(x + 15, y + HEAD / 2, 4.5, C.accent)
  else U.arc(x + 15, y + HEAD / 2, 4, 0, math.pi * 2, over and C.muted or C.dim, 1.5) end

  local has_wet = e.wet >= 0
  local name_w = w - 28 - 24 - (has_wet and 50 or 0)
  area("name" .. e.guid, x + 28, y, name_w, HEAD)
  if ImGui.IsItemActivated(ctx) then local mx, my = ImGui.GetMousePos(ctx) S.moving = { guid = e.guid, x = mx, y = my } end
  if ImGui.IsItemDeactivated(ctx) and S.moving and S.moving.guid == e.guid then
    if not S.moving.far then later(function() r.TrackFX_Show(track, e.fx, r.TrackFX_GetFloatingWindow(track, e.fx) and 2 or 3) end) S.moving = nil
    else S.moving.drop = true end
  end
  if ImGui.IsItemClicked(ctx, 1) then ImGui.OpenPopup(ctx, "menu" .. e.guid) end
  if not S.moving then tip(e.name .. (e.offline and " (offline)" or "") .. "\nClick to open its window, drag to move it, right-click for more.") end
  label(x + 30, y + 8, L.short_name(e.name), F.bold, live and C.text or C.dim, name_w - 4)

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
  local e, copy = L.find(S.list, m.guid), ImGui.IsKeyDown(ctx, ImGui.Mod_Ctrl)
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
    if down ~= 0 or across ~= 0 then ImGui.SetScrollX(ctx, S.view - (down + across) * 60) end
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
  U.push_style()
  if S.dock then ImGui.SetNextWindowDockID(ctx, S.dock) S.dock = nil end
  ImGui.SetNextWindowSize(ctx, 1180, 246, ImGui.Cond_FirstUseEver)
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
