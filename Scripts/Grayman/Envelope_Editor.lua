-- @description Envelope Editor: draw and shape any envelope of the selected track
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Shows one envelope large, over the track's notes or sound. Points, freehand drawing, repeating shapes, and changes to a whole section.
-- @provides
--   Envelope_curve.lua
--   Envelope_lib.lua
--   Suite_ui.lua

local r = reaper
local TITLE = "Envelope Editor"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local V = dofile(dir .. "Envelope_curve.lua")
local L = dofile(dir .. "Envelope_lib.lua")(V)
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip, line, dot = U.alpha, U.box, U.label, U.button, U.area, U.tip, U.line, U.dot
local clamp = V.clamp
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

r.set_action_options(1 | 4) -- running it again closes it, and the action shows as on
r.atexit(function() r.set_action_options(8) end)

local SIDE, AXIS, RULER, PANEL = 208, 58, 42, 136
local GRIDS = { { "Project grid" }, { "1 bar", "bar" }, { "1/2", 2 }, { "1/4", 1 }, { "1/8", .5 }, { "1/16", .25 }, { "1/32", .125 }, { "1/4 triplet", 2 / 3 }, { "1/8 triplet", 1 / 3 }, { "1/16 triplet", 1 / 6 } }
local RATES = { { "Whole section" }, { "8 bars", 8, true }, { "4 bars", 4, true }, { "2 bars", 2, true }, { "1 bar", 1, true }, { "1/2", 2 }, { "1/2 triplet", 4 / 3 }, { "1/4 dotted", 1.5 }, { "1/4", 1 }, { "1/4 triplet", 2 / 3 }, { "1/8 dotted", .75 }, { "1/8", .5 }, { "1/8 triplet", 1 / 3 }, { "1/16 dotted", .375 }, { "1/16", .25 }, { "1/16 triplet", 1 / 6 }, { "1/32", .125 } }
local LINES = { { 0, "Straight" }, { 1, "Square" }, { 2, "Slow start and end" }, { 3, "Fast start" }, { 4, "Fast end" }, { 5, "Bezier" } }
local WAVES = { { "sine", "Sine" }, { "triangle", "Triangle" }, { "up", "Ramp up" }, { "down", "Ramp down" }, { "square", "Square" }, { "steps", "Random steps" }, { "drift", "Random drift" } }

-- S.e: the envelope shown. S.item: the automation item being edited, or -1. S.points: its points.
-- S.section: { from, to }. S.base: what the section held before the change being made to it, so its sliders can go back and forth.
local S = {
  list = {}, item = -1, points = {}, from = 0, to = 16, low = -.04, high = 1.04, tool = "edit", tab = "set", grid = 1, ghosts = {}, chosen = {},
  snap = L.setting("snap") ~= "0", link = L.setting("link") == "1", ramp = tonumber(L.setting("ramp")) or .01, change = -1, shapes = L.shapes(),
  fill = { wave = "sine", rate = 9, depth = 1, centre = .5, phase = 0, grow = 0, width = .5, seed = 1 },
}
S.from, S.to = r.GetSet_ArrangeView2(0, false, 0, 0)

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end
local function later(job) S.later = job end
local function new_adjust() return { scale = 1, offset = 0, stretch = 1, smooth = 0, thin = 0, reverse = false } end
S.adjust = new_adjust()

-- ------------------------------------------------------------- what is shown ---

local function forget() S.base, S.adjust = nil, new_adjust() end
local function show(e, item)
  S.e, S.item, S.points, S.gesture = e, item or -1, {}, nil
  forget()
  if not e then return end
  S.chosen[r.GetTrackGUID(S.track)] = e.guid
  if S.fill_for ~= e.guid then -- shapes on a volume go up to 0 dB, not to the loudest there is
    S.fill_for, S.top = e.guid, e.volume and e.rest or 1
    S.fill.depth, S.fill.centre = S.top, S.top / 2
  end
  S.points = L.read(e, S.item)
  S.low, S.high = -.04, 1.04
end
local function step()
  local g = GRIDS[S.grid][2]
  return g == "bar" and L.bar_length(S.from) or g or L.project_grid()
end
local function snapped(t)
  if not S.snap or ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) then return math.max(0, t) end
  return math.max(0, L.snap(t, step()))
end

local function rescan()
  local project = r.EnumProjects(-1)
  local track = r.GetSelectedTrack2(0, 0, true)
  if project ~= S.project then S.project, S.ghosts, S.section, S.behind_track, S.change, S.clip_item = project, {}, nil, nil, -1, nil if not S.link then S.from, S.to = r.GetSet_ArrangeView2(0, false, 0, 0) end end
  if S.behind_track and not r.ValidatePtr2(0, S.behind_track, "MediaTrack*") then S.behind_track = nil end
  local change, now = r.GetProjectStateChangeCount(0), r.time_precise()
  local changed = track ~= S.track or change ~= S.change
  if changed or now - (S.read or 0) > .5 then
    if track ~= S.track then S.track, S.e = track, nil end
    S.read, S.list = now, L.list(track)
    if changed then S.regions, S.scene = L.regions(), nil end
    S.change = change
    local wanted, found = S.e and S.e.guid or track and S.chosen[r.GetTrackGUID(track)], nil
    for _, e in ipairs(S.list) do if e.guid == wanted then found = e end end
    if not S.gesture then
      if not found then show(S.list[1])
      elseif not S.e or S.item >= r.CountAutomationItems(found.env) then show(found)
      else
        S.e = found
        local points = L.read(found, S.item)
        if not L.same(points, S.points) then S.points = points forget() end -- changed outside this window, or by undo
      end
    end
  end
  -- Making a time selection in REAPER chooses the section here
  local a, b = r.GetSet_LoopTimeRange2(0, false, false, 0, 0, false)
  if a ~= S.sel_from or b ~= S.sel_to then
    S.sel_from, S.sel_to = a, b
    if b > a then S.section = { from = a, to = b } forget() end
  end
end

local function view(from, to)
  local length = clamp(to - from, .02, 36000)
  from = math.max(0, from)
  S.from, S.to = from, from + length
  if S.link then r.GetSet_ArrangeView2(0, true, 0, 0, S.from, S.to) S.arrange_from, S.arrange_to = r.GetSet_ArrangeView2(0, false, 0, 0) end
end
local function follow()
  if S.link then
    local a, b = r.GetSet_ArrangeView2(0, false, 0, 0)
    if a ~= S.arrange_from or b ~= S.arrange_to then S.from, S.to, S.arrange_from, S.arrange_to = a, b, a, b end
  elseif r.GetPlayState() & 1 == 1 and r.GetToggleCommandState(40036) == 1 and not S.gesture then
    local at = r.GetPlayPosition2Ex(0)
    if S.played and S.played <= S.to and at > S.to then view(at, at + S.to - S.from) end
    S.played = at
  else S.played = nil end
end
local function song_end() return math.max(r.GetProjectLength(0), 4) end

-- --------------------------------------------------------------- changing it ---

local function put(points) -- shows and plays a change at once. finish() makes it a step to undo
  S.points = V.tidy(points)
  L.write(S.e, S.item, S.points)
end
local function finish(name)
  L.undo(name)
  local marks = {}
  for _, p in ipairs(S.points) do if p.selected then marks[#marks + 1] = p end end
  S.points = L.read(S.e, S.item)
  for _, m in ipairs(marks) do for _, p in ipairs(S.points) do if math.abs(p.t - m.t) < 2e-5 and math.abs(p.u - m.u) < 1e-6 then p.selected = true end end end
  S.change = r.GetProjectStateChangeCount(0)
end
local function edit(name, points) put(points) finish(name) end

local function limits() -- where points can go: anywhere, or inside the automation item
  if S.item < 0 then return 0, math.huge end
  local item = L.item(S.e, S.item)
  return item.pool_from, item.pool_to
end
local function section()
  if not S.section then return nil end
  local low, high = limits()
  local from, to = clamp(S.section.from, low, high), clamp(S.section.to, low, high)
  if to - from < 1e-4 then return nil end
  return from, to
end
-- The section as it was when this kind of change began
local function base(kind)
  local from, to = section()
  if not from then return nil end
  local b = S.base
  if not b or b.kind ~= kind or b.now_from ~= from or b.now_to ~= to then
    b = { kind = kind, from = from, to = to, now_from = from, now_to = to, cut = V.cut(S.points, from, to) }
    S.base, S.adjust = b, new_adjust()
  end
  return b
end
-- Puts something in a section. Envelopes that are on or off only get steps, and the rest gets ramps.
local function join(cut, inner) if S.e.steps then return V.join(cut, V.stepped(inner), 0) end return V.join(cut, inner, S.ramp) end

local function set_level(u)
  local b = base("set")
  if b then S.level = u put(join(b.cut, V.level(b.cut, u))) end
end
local function fill()
  local b = base("fill")
  if not b then return end
  local o, rate = S.fill, RATES[S.fill.rate]
  local quarters = L.quarters(b.from, b.to)
  local length = not rate[2] and quarters or rate[3] and rate[2] * L.bar_length(b.from) or rate[2]
  local inner = V.fill(b.from, b.to, { wave = o.wave, saved = o.saved, rounds = math.min(quarters / length, 4000), depth = o.depth, centre = o.centre, phase = o.phase, grow = o.grow, width = o.width, seed = o.seed, edge = S.e.steps and 0 or S.ramp }, L.rounds(b.from, length))
  put(join(b.cut, inner))
end
local function adjust()
  local a, b = S.adjust, S.base
  local inner = b.cut.inner
  if a.reverse then inner = V.reversed(inner) end
  if a.scale ~= 1 or a.offset ~= 0 then inner = V.adjust(inner, a.scale, a.offset) end
  if a.smooth > 0 then inner = V.smoothed(inner, a.smooth ^ 2 * (b.to - b.from) * .5) end
  if a.thin > 0 then inner = V.thin(V.flat(inner), a.thin ^ 2 * .2) end
  local cut, to = b.cut, b.to
  if a.stretch ~= 1 then
    local _, high = limits()
    to = math.min(high, b.from + (b.to - b.from) * a.stretch)
    inner = V.stretched(inner, (to - b.from) / (b.to - b.from))
    if to > b.to then cut = V.cut(b.cut.points, b.from, to) else inner[#inner + 1] = V.point(b.to, inner[#inner].u) end
  end
  put(join(cut, inner))
  S.section = { from = b.from, to = to }
  b.now_from, b.now_to = b.from, to
end

local function copy_section(quiet)
  local from, to = section()
  if not from then return end
  local cut = V.cut(S.points, from, to)
  local inner = V.copy(cut.inner)
  for _, p in ipairs(inner) do p.t = p.t - from end
  S.clip = { points = inner, length = to - from }
  if not quiet then say("Copied " .. S.e.name) end
end
local function paste(fit)
  if not S.clip or not S.e then return end
  local low, high = limits()
  local from, to = section()
  if not from then from = clamp(r.GetCursorPositionEx(0), low, high) end
  to = math.min(high, fit and to or from + S.clip.length)
  if to - from < 1e-4 then say("There is no room for it here", true) return end
  local k, inner = fit and (to - from) / S.clip.length or 1, {}
  for i, p in ipairs(V.clip(S.clip.points, 0, fit and S.clip.length or to - from)) do inner[i] = p p.t = from + p.t * k end
  inner[#inner].t = to
  forget()
  edit("Paste", join(V.cut(S.points, from, to), inner))
  S.section = { from = from, to = to }
end
local function clear_section()
  local from, to = section()
  if not from then return end
  local cut = V.cut(S.points, from, to)
  forget()
  edit("Clear section", V.join(cut, {}, 0))
end
local function delete_selected() edit("Delete points", V.without_selected(S.points)) end
local function selected() local list = {} for _, p in ipairs(S.points) do if p.selected then list[#list + 1] = p end end return list end
local function select_none() for _, p in ipairs(S.points) do p.selected = nil end end
local function select_section() local from, to = section() for _, p in ipairs(S.points) do p.selected = from and p.t >= from - 1e-6 and p.t <= to + 1e-6 or nil end end
local function set_shape(shape, tension)
  local list = V.copy(S.points)
  for _, p in ipairs(list) do if p.selected then p.shape, p.tension = shape, tension or p.tension end end
  put(list)
end
local function make_item()
  local from, to = section()
  if not from then return end
  local n = L.make_item(S.e, from, to, V.cut(S.points, from, to).inner)
  if not n then say("REAPER couldn't make the item", true) return end
  forget() S.change = -1
  say("Made an automation item. Drag its end in the arrange view to repeat it.")
end
local function open_item(n) local e = S.e show(e, n) if n >= 0 then S.section = nil end end

-- ------------------------------------------------------------------ popups ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function item(text, action, on, enabled) if ImGui.MenuItem(ctx, text, nil, on or false, enabled ~= false) then later(action) end end
-- A button that opens a menu, with a small arrow
local function menu_button(id, x, y, w, text, help, contents, kind, enabled)
  if button(id, x, y, w, 26, "", kind, help, enabled) then ImGui.OpenPopup(ctx, id .. "menu") end
  local ink = enabled == false and C.dim or kind == "accent" and C.accent or C.text
  label(x + 10, y + 5, text, F.body, ink, w - 30)
  U.chevron(x + w - 14, y + 13, kind == "accent" and C.accent or C.muted)
  popup(id .. "menu", contents)
end
local function typed(id, x, y, w, text, help) -- returns what was typed, once Enter is pressed
  ImGui.SetCursorScreenPos(ctx, U.screen(x, y))
  ImGui.SetNextItemWidth(ctx, w)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_FramePadding, 8, 4) ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameBorderSize, 1)
  ImGui.PushFont(ctx, F.small)
  local shown = S.typing == id and S.typed or text
  local done, new = ImGui.InputText(ctx, "##" .. id, shown, ImGui.InputTextFlags_EnterReturnsTrue | ImGui.InputTextFlags_AutoSelectAll)
  if ImGui.IsItemActive(ctx) then S.typing, S.typed, S.keys_busy = id, new, true elseif S.typing == id then S.typing = nil end
  ImGui.PopFont(ctx)
  ImGui.PopStyleVar(ctx, 2)
  tip(help)
  return done and new or nil
end

local function add_menu()
  local track = S.track
  for _, kind in ipairs(L.missing(S.list)) do item(kind[1], function() S.chosen[r.GetTrackGUID(track)] = L.add(track, kind) S.e, S.change = nil, -1 end) end
  local function parameter(fx, param) S.chosen[r.GetTrackGUID(track)] = L.add_parameter(track, fx, param) S.e, S.change = nil, -1 end
  local fx, param, name = L.touched(track)
  ImGui.Separator(ctx)
  item(fx and "Last touched: " .. name or "Last touched control", function() parameter(fx, param) end, false, fx ~= nil)
  local effects = L.effects(track)
  if #effects > 0 then ImGui.Separator(ctx) end
  for _, one in ipairs(effects) do
    if ImGui.BeginMenu(ctx, one.name .. "##" .. one.fx) then
      ImGui.SetNextItemWidth(ctx, 240)
      if ImGui.IsWindowAppearing(ctx) then ImGui.SetKeyboardFocusHere(ctx) S.find = "" end
      local _, find = ImGui.InputTextWithHint(ctx, "##find", "Find a control", S.find or "")
      S.find = find
      S.keys_busy = true
      if ImGui.BeginChild(ctx, "controls", 240, 260) then
        local shown = 0
        for p = 0, r.TrackFX_GetNumParams(track, one.fx) - 1 do
          local _, control = r.TrackFX_GetParamName(track, one.fx, p, "")
          if control ~= "" and U.matches(control, S.find) then
            shown = shown + 1
            if shown > 200 then ImGui.TextDisabled(ctx, "Type to see more") break end
            if ImGui.Selectable(ctx, control .. "##" .. p) then later(function() parameter(one.fx, p) end) S.close_menus = true end
          end
        end
        ImGui.EndChild(ctx)
      end
      if S.close_menus then ImGui.CloseCurrentPopup(ctx) end
      ImGui.EndMenu(ctx)
    end
  end
  if S.close_menus then ImGui.CloseCurrentPopup(ctx) S.close_menus = nil end
end

local function point_menu()
  local list = selected()
  if #list == 0 then ImGui.CloseCurrentPopup(ctx) return end
  ImGui.TextDisabled(ctx, "The line after it")
  for _, l in ipairs(LINES) do item(l[2], function() set_shape(l[1], l[1] == 5 and 0 or nil) finish("Line shape") end, list[1].shape == l[1]) end
  ImGui.Separator(ctx)
  item("To the middle", function() for _, p in ipairs(S.points) do if p.selected then p.u = S.e.rest end end edit("Move points", S.points) end)
  item(#list == 1 and "Delete point" or "Delete points", delete_selected)
end

-- -------------------------------------------------------------- the envelopes ---

local GHOSTS = { 0x6FAEF2FF, 0xE8BD69FF, 0xC792EAFF, 0xF0855AFF, 0x8BC98BFF, 0xF16D83FF }
local function ghost_colour(e) local n = 0 for i, x in ipairs(S.list) do if x.guid == e.guid then n = i end end return GHOSTS[(n - 1) % #GHOSTS + 1] end

local function sidebar(x, y, h)
  box(x, y, SIDE, h, C.panel, C.border)
  label(x + 14, y + 12, "Envelopes", F.bold, C.text)
  if button("add", x + SIDE - 70, y + 8, 58, 24, "+ Add", nil, "Add an envelope for the track or one of its effects", S.track ~= nil) then ImGui.OpenPopup(ctx, "addmenu") end
  popup("addmenu", add_menu)
  local at = r.GetPlayState() & 1 == 1 and r.GetPlayPosition2Ex(0) or r.GetCursorPositionEx(0)
  U.child("envelopes", x + 1, y + 42, SIDE - 2, h - 46, function()
    for i, e in ipairs(S.list) do
      local ry, on = (i - 1) * 46, S.e and e.guid == S.e.guid
      if area("env" .. e.guid, 6, ry, SIDE - 48, 42) and not on then later(function() show(e) end) end
      local hover = ImGui.IsItemHovered(ctx)
      if on or hover then box(6, ry, SIDE - 14, 42, on and C.accent_dark or C.control, on and alpha(C.accent, .6)) end
      local ghost = S.ghosts[e.guid]
      label(16, ry + 5, e.name, F.bold, not e.active and C.dim or on and C.accent or C.text, SIDE - 66)
      label(16, ry + 23, e.active and e.place .. "  " .. L.text(e, L.now(e, at)) or e.place .. "  off", F.small, on and C.muted or C.dim, SIDE - 66)
      if not on then
        if area("ghost" .. e.guid, SIDE - 40, ry + 8, 26, 26) then S.ghosts[e.guid] = not ghost or nil end
        local over = ImGui.IsItemHovered(ctx)
        tip(ghost and "Stop showing it behind" or "Show it faintly behind the envelope you're editing")
        local ink = ghost and ghost_colour(e) or over and C.muted or C.border
        U.arc(SIDE - 27, ry + 26, 9, math.pi * 1.2, math.pi * 1.8, ink, 1.6) U.arc(SIDE - 27, ry + 16, 9, math.pi * .2, math.pi * .8, ink, 1.6) dot(SIDE - 27, ry + 21, 2.6, ink)
      end
    end
    return #S.list * 46
  end)
end

-- ------------------------------------------------------------------ the graph ---

local G = {} -- where the graph is: x, y, w, h
local function to_x(t) return G.x + (t - S.from) / (S.to - S.from) * G.w end
local function to_t(x) return S.from + (x - G.x) / G.w * (S.to - S.from) end
local function to_y(u) return G.y + G.h * (1 - (u - S.low) / (S.high - S.low)) end
local function to_u(y) return S.low + (1 - (y - G.y) / G.h) * (S.high - S.low) end

-- The curve that f gives, as a line across the graph
local function trace(f, colour, thickness, from, to, fill)
  local draw = ImGui.GetWindowDrawList(ctx)
  local left, right = math.max(G.x, from and to_x(from) or G.x), math.min(G.x + G.w, to and to_x(to) or G.x + G.w)
  if right <= left then return end
  ImGui.DrawList_PathClear(draw)
  local bottom, x = select(2, U.screen(0, G.y + G.h)), left
  while true do
    local sx, sy = U.screen(x, to_y(f(to_t(x))))
    ImGui.DrawList_PathLineTo(draw, sx, sy)
    if fill then ImGui.DrawList_AddRectFilled(draw, sx, sy, sx + math.min(2, right - x), bottom, fill) end
    if x >= right then break end
    x = math.min(right, x + (fill and 2 or 1.5))
  end
  ImGui.DrawList_PathStroke(draw, colour, 0, thickness)
end

local function backdrop()
  if S.behind == "nothing" then return end
  local track = S.behind_track or S.track
  local key = ("%s %.6f %.6f %d"):format(tostring(track), S.from, S.to, math.floor(G.w))
  if not S.scene or S.scene.key ~= key then
    local notes, sound = L.behind(track, S.from, S.to, math.max(50, math.floor(G.w / 2)))
    local low, high, loud = 127, 0, .05
    for _, n in ipairs(notes) do low, high = math.min(low, n[3]), math.max(high, n[3]) end
    for _, s in ipairs(sound) do loud = math.max(loud, s[4], -s[3]) end
    if high - low < 11 then local mid = (high + low) // 2 low, high = mid - 6, mid + 6 end
    S.scene = { key = key, notes = notes, sound = sound, low = low, high = high, loud = loud }
  end
  local s, mid = S.scene, G.y + G.h / 2
  for _, p in ipairs(s.sound) do
    local top, bottom = p[4] / s.loud * G.h * .42, p[3] / s.loud * G.h * .42
    local x = math.floor(to_x(p[1]))
    box(x, mid - top, math.max(1, math.floor(to_x(p[2])) - x), math.max(1, top - bottom), alpha(C.blue, .17), nil, .01)
  end
  local row = (G.h - 24) / (s.high - s.low + 1)
  for _, n in ipairs(s.notes) do
    local x, right = math.max(G.x, to_x(n[1])), math.min(G.x + G.w, to_x(n[2]))
    box(x, G.y + 12 + (s.high - n[3]) * row, math.max(2, right - x - 1), clamp(row - 1, 2, 14), alpha(C.blue, .14 + n[4] / 127 * .2), nil, 2)
  end
end

local function ruler(lines)
  local y = G.y - RULER
  box(G.x, y, G.w, RULER, C.panel, nil, .01)
  for _, region in ipairs(S.regions or {}) do
    local x, right = math.max(G.x, to_x(region.from)), math.min(G.x + G.w, to_x(region.to))
    if right - x > 2 then
      box(x + 1, y + 3, right - x - 2, 16, alpha(region.colour or C.dim, .3), alpha(region.colour or C.dim, .6), 3)
      if right - x > 24 then label(x + 6, y + 4, region.name, F.small, C.text, right - x - 12) end
    end
  end
  for _, l in ipairs(lines) do
    local x = to_x(l[1])
    if l[2] == 0 and x >= G.x - 1 then line(x, y + 24, x, y + RULER, C.border, 1) if x < G.x + G.w - 14 then label(x + 4, y + 24, tostring(l[3]), F.small, C.dim) end end
  end
end

local function nearest(mx, my)
  local best, off, segment = nil, 9, nil
  local first = math.max(1, V.before(S.points, S.from) - 1)
  for i = first, #S.points do
    local p = S.points[i]
    if p.t > S.to and i > first + 1 then break end
    local d = math.sqrt((to_x(p.t) - mx) ^ 2 + (to_y(p.u) - my) ^ 2)
    if d < off then best, off = i, d end
  end
  if not best and #S.points > 0 then
    local t = to_t(mx)
    local i = V.before(S.points, t)
    if i > 0 and (math.abs(to_y(V.at(S.points, t)) - my) < 6 or S.points[i].shape == 1 and S.points[i + 1] and math.abs(to_x(S.points[i + 1].t) - mx) < 4 and (my - to_y(S.points[i].u)) * (my - to_y(S.points[i + 1].u)) < 0) then segment = i end
  end
  return best, segment
end

local function readout(t, u, extra)
  local text = L.time_text(t) .. "    " .. L.text(S.e, u) .. (extra or "")
  local w = U.measure(text, F.small) + 16
  local x, y = clamp(to_x(t) + 12, G.x + 4, G.x + G.w - w - 4), clamp(to_y(u) - 32, G.y + 4, G.y + G.h - 26)
  box(x, y, w, 22, C.panel, C.border, 5)
  label(x + 8, y + 4, text, F.small, C.text)
end

-- The mouse on the graph and its ruler
local function mouse()
  area("graph", G.x, G.y - RULER, G.w, G.h + RULER)
  local hover = ImGui.IsItemHovered(ctx)
  local ox, oy = U.screen(0, 0)
  local mx, my = ImGui.GetMousePos(ctx)
  mx, my = mx - ox, my - oy
  local g, e = S.gesture, S.e
  S.pointed, S.over = nil, nil
  if hover then
    local wheel, sideways = ImGui.GetMouseWheel(ctx)
    local length = S.to - S.from
    if sideways ~= 0 then view(S.from - sideways * length * .06, S.to - sideways * length * .06) end
    if wheel ~= 0 then
      if ImGui.IsKeyDown(ctx, ImGui.Mod_Alt) or ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) then view(S.from - wheel * length * .06, S.to - wheel * length * .06)
      elseif ImGui.IsKeyDown(ctx, ImGui.Mod_Ctrl) then
        local u, k = to_u(clamp(my, G.y, G.y + G.h)), .88 ^ wheel
        S.low, S.high = math.max(-.04, u + (S.low - u) * k), math.min(1.04, u + (S.high - u) * k)
        if S.high - S.low < .01 then S.high = S.low + .01 end
      else local t, k = to_t(mx), .85 ^ wheel view(math.max(0, t - (t - S.from) * k), math.max(0, t - (t - S.from) * k) + length * k) end
    end
  end
  if hover and ImGui.IsMouseClicked(ctx, 2) then S.gesture = { kind = "pan", x = mx, from = S.from, to = S.to } g = S.gesture end
  if g and g.kind == "pan" then
    if ImGui.IsMouseDown(ctx, 2) then local dt = (g.x - mx) / G.w * (g.to - g.from) view(g.from + math.max(dt, -g.from), g.to + math.max(dt, -g.from)) ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) else S.gesture = nil end
    return
  end

  local t, u = to_t(clamp(mx, G.x, G.x + G.w)), clamp(to_u(my), 0, 1)
  local on_ruler = my < G.y
  if hover and not g and on_ruler then
    if my < G.y - RULER + 20 then
      for _, region in ipairs(S.regions or {}) do if t >= region.from and t < region.to then
        ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand)
        if ImGui.IsMouseClicked(ctx, 0) then S.section = { from = region.from, to = region.to } forget() select_none() return end
      end end
    end
    if ImGui.IsMouseClicked(ctx, 0) then S.gesture = { kind = "section", from = snapped(t), x = mx, ruler = true, t = t } end
    return
  end
  if not e then return end

  if hover and not g then
    local near, segment = nil, nil
    if S.tool == "edit" then near, segment = nearest(mx, my) end
    S.pointed, S.over = near, segment
    -- The strip along the bottom of an automation item opens it
    if my > G.y + G.h - 18 then for _, one in ipairs(S.items or {}) do if t >= one.from and t < one.to and one.n ~= S.item then
      ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand)
      if ImGui.IsMouseClicked(ctx, 0) then later(function() open_item(one.n) end) return end
    end end end
    if near then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) elseif segment then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeNS) end
    if ImGui.IsMouseClicked(ctx, 1) then
      if near or segment then
        if not S.points[near or segment].selected then select_none() S.points[near or segment].selected = true end
        ImGui.OpenPopup(ctx, "pointmenu")
      end
    elseif ImGui.IsMouseDoubleClicked(ctx, 0) and S.tool == "edit" then
      S.gesture = nil
      if near then S.focus_value = true
      else
        local at = snapped(t)
        local low, high = limits()
        if at >= low and at <= high then S.section = nil forget() edit("Add point", V.added(S.points, at, segment and V.at(S.points, at) or u, e.steps and 1 or nil)) end
      end
    elseif ImGui.IsMouseClicked(ctx, 0) then
      if S.tool == "draw" then forget() S.gesture = { kind = "draw", before = S.points, stroke = {}, t = t, u = u }
      elseif S.tool == "line" then forget() S.gesture = { kind = "line", before = S.points, t = snapped(t), u = u }
      elseif near then
        local p, more = S.points[near], ImGui.IsKeyDown(ctx, ImGui.Mod_Ctrl)
        if more then p.selected = not p.selected or nil elseif not p.selected then select_none() p.selected = true end
        if p.selected then S.gesture = { kind = "move", before = V.copy(S.points), index = near, x = mx, y = my, t = p.t, u = p.u } end
      elseif segment then
        local p, q = S.points[segment], S.points[segment + 1]
        select_none() p.selected = true
        local before = V.copy(S.points)
        if ImGui.IsKeyDown(ctx, ImGui.Mod_Alt) and q then S.gesture = { kind = "bend", before = before, index = segment, y = my, tension = p.shape == 5 and p.tension or 0, up = q.u >= p.u }
        else
          if q and p.shape ~= 1 then before[segment + 1].selected = true q.selected = true end
          S.gesture = { kind = "move", before = before, index = segment, x = mx, y = my, t = p.t, u = p.u, flat = true }
        end
      else S.gesture = { kind = "section", from = snapped(t), x = mx, t = t } end
    end
    g = S.gesture
  end
  if not g then return end

  if ImGui.IsMouseDown(ctx, 0) then
    local far = math.abs(mx - (g.x or mx)) + math.abs(my - (g.y or my)) > 3
    if g.kind == "section" then
      if math.abs(mx - g.x) > 4 then g.moved = true end
      if g.moved then
        local to = snapped(t)
        S.section = { from = math.min(g.from, to), to = math.max(g.from, to) }
        if not g.ruler then select_section() end
      end
    elseif g.kind == "move" and (g.moved or far) then
      g.moved = true
      local dt = g.flat and 0 or snapped(g.t + (mx - g.x) / G.w * (S.to - S.from)) - g.t
      if not g.flat and math.abs(mx - g.x) < 4 and not g.sideways then dt = 0 else g.sideways = true end
      local du = (g.y - my) / G.h * (S.high - S.low)
      if e.steps then du = math.floor(g.u + du + .5) - g.u end
      local moved = V.moved(g.before, dt, du)
      local low, high = limits()
      for _, p in ipairs(moved) do p.t = clamp(p.t, low, high) end
      S.points = moved L.write(e, S.item, moved)
      S.shown = moved[g.index]
    elseif g.kind == "bend" and (g.moved or far) then
      g.moved = true
      local list, p = V.copy(g.before), nil
      p = list[g.index] p.shape, p.tension = 5, clamp(g.tension + (my - g.y) / 120 * (g.up and 1 or -1), -1, 1)
      S.points = list L.write(e, S.item, list)
    elseif g.kind == "draw" or g.kind == "line" then
      local low, high = limits()
      if e.steps then u = u >= .5 and 1 or 0 end
      if g.kind == "draw" then
        g.stroke = V.stroke(g.stroke, clamp(g.t, low, high), g.u, clamp(t, low, high), u)
        g.t, g.u = t, u
      else
        local to = snapped(t)
        g.stroke = to >= g.t and { V.point(g.t, g.u), V.point(to, u) } or { V.point(to, u), V.point(g.t, g.u) }
        for _, p in ipairs(g.stroke) do p.t = clamp(p.t, low, high) end
      end
      local from, to = g.stroke[1].t, g.stroke[#g.stroke].t
      if to - from > 1e-4 then
        g.moved = true
        local inner = V.thin(g.stroke, .004)
        if e.steps then inner = V.stepped(inner) end
        S.points = V.join(V.cut(g.before, from, to), inner, 0) L.write(e, S.item, S.points)
      end
    end
  else -- let go
    S.gesture, S.shown = nil, nil
    if g.kind == "section" then
      if g.moved and S.section.to - S.section.from > 1e-4 then forget()
      elseif g.ruler then r.SetEditCurPos2(0, g.from, false, false)
      else S.section = nil select_none() forget() end
    elseif g.moved then
      forget()
      finish(g.kind == "move" and "Move points" or g.kind == "bend" and "Bend line" or "Draw")
      if g.kind == "draw" or g.kind == "line" then select_none() end
    end
  end
end

local function graph(x, y, w, h)
  G.x, G.y, G.w, G.h = x + AXIS, y + RULER, w - AXIS, h - RULER
  local e = S.e
  box(x, y, w, h, C.well, C.border)
  if not e then
    local words = S.track and "This track has no envelopes yet" or "Select a track"
    label(x, y + h / 2 - 24, words, F.title, C.muted, w, "centre")
    if S.track then label(x, y + h / 2 + 6, "Add one on the left, for its volume, its pan or any control of its effects.", F.body, C.dim, w, "centre") end
    return
  end
  S.items = L.items(e)
  local draw = ImGui.GetWindowDrawList(ctx)
  local lines = L.lines(S.from, S.to, step(), 11 / G.w * (S.to - S.from))
  mouse()
  local sx, sy = U.screen(G.x, y + 1)
  ImGui.DrawList_PushClipRect(draw, sx, sy, sx + G.w - 1, sy + h - 2, true)
  -- Every other bar a little lighter, then the grid
  for _, l in ipairs(lines) do local lx = to_x(l[1]) line(lx, G.y, lx, G.y + G.h, l[2] == 0 and C.border or l[2] == 1 and alpha(C.border, .5) or C.hairline, 1) end
  backdrop()
  local low, high = limits()
  if S.item >= 0 then
    if low > S.from then box(G.x, G.y, to_x(low) - G.x, G.h, alpha(C.workspace, .6), nil, .01) end
    if high < S.to then box(to_x(high), G.y, G.x + G.w - to_x(high), G.h, alpha(C.workspace, .6), nil, .01) end
  end
  for _, one in ipairs(S.items) do
    local a, b = math.max(G.x, to_x(one.from)), math.min(G.x + G.w, to_x(one.to))
    if b > a then
      local ink = one.n == S.item and C.accent or C.warning
      box(a, G.y, b - a, G.h, alpha(ink, .05), alpha(ink, .35), 4) box(a, G.y + G.h - 18, b - a, 18, alpha(ink, .22), nil, 4)
      if b - a > 90 then label(a + 8, G.y + G.h - 16, one.n == S.item and "Editing this automation item" or "Automation item - click to edit", F.small, ink, b - a - 14) end
    end
  end
  if S.section then
    local a, b = math.max(G.x, to_x(S.section.from)), math.min(G.x + G.w, to_x(S.section.to))
    if b > a then box(a, G.y - 18, b - a, G.h + 18, alpha(C.accent, .08), nil, .01) box(a, G.y - 3, b - a, 3, C.accent, nil, 1) line(a, G.y, a, G.y + G.h, alpha(C.accent, .5), 1) line(b, G.y, b, G.y + G.h, alpha(C.accent, .5), 1) end
  end
  local rest = to_y(e.rest) line(G.x, rest, G.x + G.w, rest, alpha(C.dim, .5), 1)
  for _, other in ipairs(S.list) do if S.ghosts[other.guid] and other.guid ~= e.guid then trace(function(t) return L.now(other, t) end, alpha(ghost_colour(other), .55), 1.5) end end
  local ink = e.active and C.accent or C.dim
  -- What is heard, and under the automation items the envelope that is being edited
  trace(function(t) return L.now(e, t) end, ink, 2, nil, nil, alpha(ink, .07))
  if #S.items > 0 then trace(function(t) return V.at(S.points, t) end, alpha(S.item >= 0 and C.accent or C.text, .45), 1.2, S.item >= 0 and low or nil, S.item >= 0 and high or nil) end

  local first, shown = math.max(1, V.before(S.points, S.from)), 0
  local last = V.before(S.points, S.to)
  local crowded = last - first > G.w / 5
  for i = first, last do
    local p = S.points[i]
    local px, py = to_x(p.t), to_y(p.u)
    local big = i == S.pointed or p.selected
    if px >= G.x - 6 and (not crowded or big) then
      dot(px, py, big and 6.5 or 4.8, ink) if not p.selected then dot(px, py, big and 4.2 or 2.8, C.well) end
      shown = shown + 1
    end
  end
  local cursor, play = to_x(r.GetCursorPositionEx(0)), nil
  line(cursor, G.y - 18, cursor, G.y + G.h, alpha(C.text, .45), 1)
  if r.GetPlayState() & 1 == 1 then play = to_x(r.GetPlayPosition2Ex(0)) line(play, G.y, play, G.y + G.h, C.warning, 1.5) end
  ruler(lines)
  if S.section then local a, b = math.max(G.x, to_x(S.section.from)), math.min(G.x + G.w, to_x(S.section.to)) if b > a then box(a, G.y - 19, b - a, 19, alpha(C.accent, .16), nil, .01) end end
  if S.shown then readout(S.shown.t, S.shown.u)
  elseif S.gesture and S.gesture.kind == "bend" then readout(S.points[S.gesture.index].t, S.points[S.gesture.index].u, ("    bend %.0f%%"):format(S.points[S.gesture.index].tension * 100))
  elseif S.gesture and S.gesture.stroke then readout(S.gesture.kind == "draw" and S.gesture.t or S.gesture.stroke[#S.gesture.stroke].t, S.gesture.kind == "draw" and S.gesture.u or S.gesture.stroke[#S.gesture.stroke].u)
  elseif S.pointed then readout(S.points[S.pointed].t, S.points[S.pointed].u)
  elseif S.over then local t = to_t(ImGui.GetMousePos(ctx) - U.screen(0, 0)) readout(t, V.at(S.points, t)) end
  ImGui.DrawList_PopClipRect(draw)

  -- Heights, named the way the control names them
  local marks, last_y = {}, nil
  if e.steps then marks = { 0, 1 }
  elseif e.volume and S.high - S.low > .3 then for i, db in ipairs { "-inf", "-36", "-24", "-18", "-12", "-6", "-3", "0", "3", "6", "12", "18" } do local u = L.parse(e, db) if not marks[#marks] or u - marks[#marks] > .02 then marks[#marks + 1] = u end end
  else
    local pieces = G.h > 260 and 8 or 4
    if S.high - S.low < .5 then pieces = pieces * 2 ^ math.ceil(math.log(1.08 / (S.high - S.low), 2)) end
    for k = 0, pieces do marks[k + 1] = k / pieces end
  end
  for _, u in ipairs(marks) do
    local ly = to_y(u)
    if ly >= G.y + 2 and ly <= G.y + G.h - 2 and (not last_y or last_y - ly > 15) then
      local text = L.text(e, u):gsub("^%+", "")
      if e.volume and S.high - S.low > .3 then text = u == 0 and "-inf" or text:gsub("%.%d+ ?dB", " dB") end
      label(x + 2, ly - 8, text, F.small, C.dim, AXIS - 8, "right") last_y = ly
    end
  end
  if not last_y then label(x + 2, G.y + 4, L.text(e, S.high), F.small, C.dim, AXIS - 8, "right") label(x + 2, G.y + G.h - 20, L.text(e, S.low), F.small, C.dim, AXIS - 8, "right") end
  popup("pointmenu", point_menu)
end

-- ------------------------------------------------------------------ the panel ---

local function wave_picture(x, y, w, h, wave, saved, ink)
  local list = V.fill(0, 1, { wave = wave, saved = saved, rounds = (wave == "steps" or wave == "drift") and not saved and 4 or 1, seed = 5 })
  local px, py
  for i = 0, 24 do
    local lx, ly = x + w * i / 24, y + h * (1 - V.at(list, i / 24, i == 24))
    if px then line(px, py, lx, ly, ink, 1.6) end
    px, py = lx, ly
  end
end
local function slider(id, name, x, y, w, share, text, default, help)
  label(x, y, name, F.small, C.muted)
  return U.slider(id, x, y + 17, w, share, text, default, help)
end

local function set_panel(x, y, w)
  local e = S.e
  local marks = e.steps and { { L.text(e, 0), 0 }, { L.text(e, 1), 1 } } or { { L.text(e, 0), 0 }, { L.text(e, e.rest), e.rest }, { L.text(e, 1), 1 } }
  for i, m in ipairs(marks) do if button("mark" .. i, x + (i - 1) * 92, y + 16, 86, 26, m[1], nil, "Set the whole section to " .. m[1]) then set_level(m[2]) finish("Set level") end end
  x, w = x + 290, w - 290
  if e.steps then return end
  local from, to = section()
  local level = S.base and S.base.kind == "set" and S.level or V.at(S.points, (from + to) / 2)
  local lw = math.min(300, w - 270)
  local new, done = slider("level", "Level", x, y, lw, level, L.text(e, level), nil, "Sets the whole section to one level.\nHold Shift for fine control.")
  if new then set_level(new) end
  if done then finish("Set level") end
  label(x + lw + 12, y, "Exactly", F.small, C.muted)
  local text = typed("exact", x + lw + 12, y + 17, 96, L.text(e, level), "Type a value and press Enter")
  if text then local u = L.parse(e, text) if u then set_level(u) finish("Set level") else say("That isn't a value for " .. e.name, true) end end
end

local function redo_section() -- a new ramp for the change that was just made
  if not S.base then return end
  if S.base.kind == "set" and S.level then set_level(S.level) elseif S.base.kind == "fill" then fill() elseif S.base.kind == "adjust" then adjust() end
end

local function fill_panel(x, y, w)
  local o = S.fill
  local function use(wave, saved) o.wave, o.saved, o.saved_name = wave, saved and saved.pattern, saved and saved.name fill() finish("Fill with " .. (saved and saved.name or wave)) end
  local waves = S.e.steps and { WAVES[5], WAVES[6] } or WAVES
  for i, one in ipairs(waves) do
    local wx = x + (i - 1) * 44
    local on = S.base and S.base.kind == "fill" and o.wave == one[1] and not o.saved
    if button("wave" .. one[1], wx, y + 14, 38, 28, "", on and "accent" or nil, one[2]) then if on and (one[1] == "steps" or one[1] == "drift") then o.seed = o.seed + 1 end use(one[1]) end
    wave_picture(wx + 8, y + 21, 22, 14, one[1], nil, on and C.accent or C.text)
  end
  menu_button("saved", x, y + 48, 126, o.saved and o.saved_name or "My shapes", "Shapes you saved from a section", function()
    if #S.shapes == 0 then ImGui.TextDisabled(ctx, "Choose a section you like, then save it here") end
    for i, s in ipairs(S.shapes) do item(s.name .. "##" .. i, function() use(o.wave, s) end, o.saved == s.pattern) end
    ImGui.Separator(ctx)
    item("Save this section...", function()
      local from, to = section()
      local pattern = V.pattern(V.cut(S.points, from, to).inner)
      if #pattern > 400 then pattern = V.pattern(V.thin(V.flat(V.cut(S.points, from, to).inner), .01)) end
      local ok, name = r.GetUserInputs("Save shape", 1, "Name,extrawidth=160", "")
      if ok and name ~= "" then S.shapes[#S.shapes + 1] = { name = (name:gsub("[|;\n]", " ")), pattern = pattern } L.save_shapes(S.shapes) say("Saved " .. name) end
    end)
    if #S.shapes > 0 and ImGui.BeginMenu(ctx, "Forget") then for i, s in ipairs(S.shapes) do item(s.name .. "##f" .. i, function() table.remove(S.shapes, i) L.save_shapes(S.shapes) end) end ImGui.EndMenu(ctx) end
  end, S.base and S.base.kind == "fill" and o.saved and "accent" or nil)
  local function changed() if S.base and S.base.kind == "fill" then fill() finish("Change shape") end end
  menu_button("rate", x + 134, y + 48, 168, RATES[o.rate][1], "How long each round lasts. Follows the project's tempo.", function()
    for i, rate in ipairs(RATES) do item(rate[1], function() o.rate = i changed() end, o.rate == i) end
  end)
  x, w = x + 322, w - 322
  local list = {
    { "depth", "Depth", 0, 1, S.top, function(v) return ("%.0f%%"):format(v * 100) end, "How far it moves" },
    { "centre", "Centre", 0, 1, S.top / 2, function(v) return L.text(S.e, v) end, "The middle of the shape" },
    { "phase", "Phase", 0, 1, 0, function(v) return ("%.0f°"):format(v * 360) end, "Where in the shape the section starts" },
    { "grow", "Fade", -1, 1, 0, function(v) return math.abs(v) < .005 and "even" or v < 0 and ("fades %.0f%%"):format(-v * 100) or ("grows %.0f%%"):format(v * 100) end, "Makes the depth grow from nothing, or fade away, across the section" },
    { "width", "Width", .02, .98, .5, function(v) return ("%.0f%%"):format(v * 100) end, "How long a square stays high" },
  }
  if o.wave ~= "square" or o.saved then list[5] = nil end
  local across = #list > 4 and 3 or 2
  local each = (w + 8) / across
  for i, s in ipairs(list) do
    local key, low, high = s[1], s[3], s[4]
    local column, row = (i - 1) % across, (i - 1) // across
    local new, done = slider("fill" .. key, s[2], x + column * each, y - 2 + row * 42, each - 8, (o[key] - low) / (high - low), s[6](o[key]), (s[5] - low) / (high - low), s[7])
    if new then o[key] = low + new * (high - low) if key == "grow" and math.abs(o[key]) < .03 then o[key] = 0 end if S.base and S.base.kind == "fill" then fill() end end
    if done and S.base and S.base.kind == "fill" then finish("Change shape") end
  end
end

local function adjust_panel(x, y, w)
  base("adjust")
  local a = S.adjust
  if button("invert", x, y + 15, 80, 26, "Invert", a.scale < 0 and "accent" or nil, "Turns it upside down, within the range it covers") then a.scale = -a.scale adjust() finish("Invert") end
  if button("reverse", x, y + 48, 80, 26, "Reverse", a.reverse and "accent" or nil, "Plays it backwards") then a.reverse = not a.reverse adjust() finish("Reverse") end
  x, w = x + 98, w - 98
  local list = {
    { "scale", "Scale", function(v) return math.abs(v) / 2 end, function(s) return s * 2 * (a.scale < 0 and -1 or 1) end, function(v) return ("%.0f%%"):format(math.abs(v) * 100) end, 1, "More or less of the same movement" },
    { "offset", "Offset", function(v) return v / 2 + .5 end, function(s) return (s - .5) * 2 end, function(v) return ("%+.0f%%"):format(v * 100) end, 0, "Moves all of it up or down" },
    { "stretch", "Stretch in time", function(v) return math.log(v, 4) / 2 + .5 end, function(s) return 4 ^ ((s - .5) * 2) end, function(v) return ("%.0f%%"):format(v * 100) end, 1, "Longer or shorter from where the section starts.\nLonger covers what comes after it." },
    { "smooth", "Smooth", function(v) return v end, function(s) return s end, function(v) return v == 0 and "off" or ("%.0f%%"):format(v * 100) end, 0, "Rounds off small movements" },
    { "thin", "Fewer points", function(v) return v end, function(s) return s end, function(v) return v == 0 and "off" or ("%.0f%%"):format(v * 100) end, 0, "Removes points that hardly change the curve, such as in recorded automation" },
  }
  local each = (w + 8) / 3
  for i, s in ipairs(list) do
    local column, row = (i - 1) % 3, (i - 1) // 3
    local new, done = slider("adjust" .. s[1], s[2], x + column * each, y - 2 + row * 42, each - 8, s[3](a[s[1]]), s[5](a[s[1]]), s[3](s[6]), s[7])
    if new then a[s[1]] = s[4](new) adjust() end
    if done then finish(s[2]) end
  end
  local from, to = section()
  if from then label(x + 2 * each, y + 60, ("%d points here"):format(math.max(0, V.before(S.points, to) - V.before(S.points, from - 1e-6))), F.small, C.dim, each - 8) end
end

local function panel(x, y, w)
  box(x, y, w, PANEL, C.panel, C.border)
  x, w = x + 14, w - 28
  local from, to = section()
  local list = selected()
  if from then
    local tabs = { { "set", "Set level" }, { "fill", "Fill" }, { "adjust", "Adjust" } }
    if S.e.steps then tabs = { tabs[1], tabs[2] } if S.tab == "adjust" then S.tab = "set" end end
    for i, t in ipairs(tabs) do if button("tab" .. t[1], x + (i - 1) * 82, y + 10, 78, 26, t[2], S.tab == t[1] and "accent" or nil) then S.tab = t[1] end end
    local bars = L.quarters(from, to) / L.bar_length(from)
    if w > 860 then label(x + 258, y + 15, L.time_text(from) .. "  to  " .. L.time_text(to) .. ("    %.4g %s"):format(math.floor(bars * 100 + .5) / 100, bars == 1 and "bar" or "bars"), F.small, C.muted, w - 258 - 446) end
    local bx = x + w
    local function right(id, bw, text, help, enabled) bx = bx - bw local hit = button(id, bx, y + 10, bw, 26, text, nil, help, enabled) bx = bx - 6 return hit end
    if right("none", 26, "", "Deselect the section") then later(function() S.section = nil forget() end) end U.cross(x + w - 13, y + 23, C.muted)
    if right("item", 126, "Automation item", "Puts this section in an automation item, to loop and reuse", S.item < 0) then later(make_item) end
    if right("clear", 54, "Clear", "Removes the points, leaving a straight line across") then later(clear_section) end
    if right("fit", 90, "Paste to fit", "Pastes it stretched to the length of this section", S.clip ~= nil) then later(function() paste(true) end) end
    if right("paste", 54, "Paste", "Pastes at the start of this section, as long as it was", S.clip ~= nil) then later(paste) end
    if right("copy", 54, "Copy", "Copies the section. It can be pasted into any envelope.") then later(copy_section) end
    if not S.e.steps then
      local new, done = slider("ramp", "Ramps", x + w - 110, y + 46, 110, (S.ramp / .5) ^ (1 / 3), S.ramp < .0005 and "off" or ("%.0f ms"):format(S.ramp * 1000), (.01 / .5) ^ (1 / 3), "How long jumps take, so that they don't click")
      if new then S.ramp = new ^ 3 * .5 if S.ramp < .0005 then S.ramp = 0 end redo_section() end
      if done then L.setting("ramp", S.ramp) if S.base then finish("Ramps") end end
    end
    local inside = w - (S.e.steps and 0 or 126)
    if S.tab == "set" then set_panel(x, y + 48, inside) elseif S.tab == "fill" then fill_panel(x, y + 48, inside) else adjust_panel(x, y + 48, inside) end
  elseif #list > 0 then
    local p = list[1]
    label(x, y + 12, #list == 1 and "Point" or #list .. " points", F.bold, C.text)
    label(x, y + 42, "Value", F.small, C.muted)
    if S.focus_value then ImGui.SetKeyboardFocusHere(ctx) S.focus_value = nil end
    local text = typed("value", x, y + 60, 110, L.text(S.e, p.u), "Type a value and press Enter, such as -6 dB")
    if text then local u = L.parse(S.e, text) if u then for _, q in ipairs(list) do q.u = u end edit("Set value", S.points) else say("That isn't a value for " .. S.e.name, true) end end
    if #list == 1 then
      label(x + 122, y + 42, "Position", F.small, C.muted)
      local at = typed("time", x + 122, y + 60, 110, L.time_text(p.t), "Bar, beat and hundredths. Press Enter to move it")
      local t = at and L.time_from(at)
      if t then local low, high = limits() select_none() p.selected = true edit("Move point", V.moved(S.points, clamp(t, low, high) - p.t, 0)) end
    end
    label(x + 256, y + 42, "The line after " .. (#list == 1 and "it" or "each"), F.small, C.muted)
    for i, l in ipairs(LINES) do
      local lx, on = x + 256 + (i - 1) * 44, p.shape == l[1]
      if button("shape" .. l[1], lx, y + 58, 38, 28, "", on and "accent" or nil, l[2]) then set_shape(l[1], l[1] == 5 and p.shape ~= 5 and .4 or nil) finish("Line shape") end
      local px, py
      for k = 0, 16 do local qx, qy = lx + 8 + 22 * k / 16, y + 79 - 14 * V.ease(l[1], l[1] == 5 and .6 or 0, k / 16) if px then line(px, py, qx, qy, on and C.accent or C.text, 1.6) end px, py = qx, qy end
      if l[1] == 5 then dot(lx + 22, y + 66, 2.6, C.warning) line(lx + 22, y + 66, lx + 27, y + 76, alpha(C.warning, .6), 1) end
    end
    if p.shape == 5 then
      local new, done = slider("tension", "Bend", x + 532, y + 42, math.min(180, w - 532 - 100), p.tension / 2 + .5, ("%.0f%%"):format(p.tension * 100), .5, "You can also hold Alt and drag the line itself")
      if new then set_shape(5, new * 2 - 1) end
      if done then finish("Bend line") end
    end
    if button("delete", x + w - 80, y + 58, 80, 28, "Delete", nil, "Or press Delete") then later(delete_selected) end
  else
    label(x, y + 34, S.item >= 0 and "Editing one automation item. All its repeats and copies change with it." or "Double-click to add a point. Drag across an empty part, or the ruler, to choose a section.", F.body, C.muted, w - 130)
    label(x, y + 58, S.tool == "draw" and "Draw freehand over the curve." or S.tool == "line" and "Drag to draw a straight line." or "Hold Alt and drag a line to bend it. Hold Shift to ignore the grid.", F.small, C.dim, w - 130)
    if S.clip and button("pastehere", x + w - 116, y + 42, 116, 28, "Paste at cursor", nil, "Pastes the copied section at the edit cursor") then later(paste) end
  end
end

-- ------------------------------------------------------------------ the window ---

local function toolbar(x, y, w)
  for i, t in ipairs { { "edit", "Edit", "Move points and choose sections" }, { "draw", "Draw", "Draw freehand" }, { "line", "Line", "Draw straight lines" } } do
    if button("tool" .. t[1], x + (i - 1) * 58, y, 54, 26, t[2], S.tool == t[1] and "accent" or nil, t[3] .. "  (" .. i .. ")") then S.tool = t[1] end
  end
  if button("snap", x + 186, y, 54, 26, "Snap", S.snap and "accent" or nil, "Keeps to the grid. Hold Shift to ignore it for a moment.") then S.snap = not S.snap L.setting("snap", S.snap and 1 or 0) end
  menu_button("grid", x + 246, y, 124, GRIDS[S.grid][1], "The size of the grid", function() for i, g in ipairs(GRIDS) do item(g[1], function() S.grid = i end, S.grid == i) end end)
  if S.item >= 0 then if button("back", x + 382, y, 154, 26, "Back to the envelope", "accent", "Stop editing this automation item") then later(function() open_item(-1) end) end
  elseif S.e and not S.e.active then if button("on", x + 382, y, 154, 26, "It's off. Turn it on", "warning", "REAPER ignores this envelope while it's off") then local e = S.e later(function() L.set_active(e, true) L.undo("Turn on envelope") S.change = -1 end) end end
  if S.message then
    label(x + 382, y - 0 + 5, S.item < 0 and (not S.e or S.e.active) and S.message or "", F.small, S.problem and C.warning or C.accent, w - 382 - 346)
    if r.time_precise() - S.said > 6 then S.message = nil end
  end
  local names = { nothing = "Behind: nothing" }
  local _, other = nil, nil
  if S.behind_track then _, other = r.GetTrackName(S.behind_track) end
  menu_button("behind", x + w - 336, y, 158, S.behind == "nothing" and names.nothing or "Behind: " .. (other or "this track"), "Which track's notes or sound to show behind the curve", function()
    item("This track", function() S.behind, S.behind_track, S.scene = nil, nil, nil end, S.behind ~= "nothing" and not S.behind_track)
    item("Nothing", function() S.behind = "nothing" end, S.behind == "nothing")
    ImGui.Separator(ctx)
    for i = 0, r.CountTracks(0) - 1 do
      local t = r.GetTrack(0, i)
      if t ~= S.track and r.CountTrackMediaItems(t) > 0 then local _, name = r.GetTrackName(t) item(name .. "##" .. i, function() S.behind, S.behind_track, S.scene = nil, t, nil end, S.behind_track == t) end
    end
  end)
  if button("link", x + w - 172, y, 112, 26, "Follow arrange", S.link and "accent" or nil, "Scrolls and zooms together with REAPER's arrange view") then S.link = not S.link S.arrange_from = nil L.setting("link", S.link and 1 or 0) end
  if button("fit_view", x + w - 54, y, 54, 26, "Fit", nil, "Shows the section, or the whole song") then
    S.low, S.high = -.04, 1.04
    if S.section then local pad = (S.section.to - S.section.from) * .06 view(math.max(0, S.section.from - pad), S.section.to + pad) else view(0, song_end()) end
  end
end

local function keys()
  if S.keys_busy or not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) or S.gesture then return end
  local function hit(name) return ImGui.IsKeyPressed(ctx, ImGui["Key_" .. name], false) end
  local command = ImGui.IsKeyDown(ctx, ImGui.Mod_Ctrl)
  if command then
    if hit("Z") then later(function() r.Main_OnCommand(ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and 40030 or 40029, 0) S.change = -1 end)
    elseif not S.e then return
    elseif hit("C") then copy_section() elseif hit("V") then paste()
    elseif hit("X") then copy_section(true) clear_section()
    elseif hit("A") then S.section = nil forget() for _, p in ipairs(S.points) do p.selected = true end end
    return
  end
  if hit("Space") then r.Main_OnCommandEx(40044, 0, 0) end
  for i, t in ipairs { "edit", "draw", "line" } do if hit(tostring(i)) then S.tool = t end end
  if not S.e then return end
  local chosen = #selected() > 0
  if hit("Delete") or hit("Backspace") then if section() then clear_section() elseif chosen then delete_selected() end end
  if chosen and not S.section then
    local fine = ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and .001 or .01
    local up = (ImGui.IsKeyPressed(ctx, ImGui.Key_UpArrow) and fine or 0) - (ImGui.IsKeyPressed(ctx, ImGui.Key_DownArrow) and fine or 0)
    if up ~= 0 then put(V.moved(S.points, 0, S.e.steps and (up > 0 and 1 or -1) or up)) S.nudged = true
    elseif S.nudged and not ImGui.IsKeyDown(ctx, ImGui.Key_UpArrow) and not ImGui.IsKeyDown(ctx, ImGui.Key_DownArrow) then S.nudged = nil finish("Move points") end
  end
end

local function window(w, h)
  S.keys_busy = false
  local _, name = nil, nil
  if S.track then _, name = r.GetTrackName(S.track) end
  U.header(w, "ENVELOPE / EDITOR", S.e and name .. "  -  " .. S.e.full or name or "No track selected", false, { 8, 18, 12, 21 })
  local x, y = SIDE + 24, 70
  sidebar(12, y, h - y - 12)
  toolbar(x, y, w - x - 12)
  local tall = h - y - 34 - 12
  graph(x, y + 34, w - x - 12, S.e and tall - PANEL - 8 or tall)
  if S.e then panel(x, h - 12 - PANEL, w - x - 12) end
end

local function loop()
  rescan() follow()
  if S.e and not L.valid(S.e) then S.e, S.change, S.gesture = nil, -1, nil rescan() end
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1180, 680, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 1010, 460, 6000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    keys()
    ImGui.End(ctx)
  end
  U.pop_style()
  if S.later then local job = S.later S.later = nil job() end -- once nothing is being drawn from it any more
  if ENVELOPE_PROBE then ENVELOPE_PROBE(S, { V = V, L = L, G = G, ctx = ctx, ImGui = ImGui, to_x = to_x, to_y = to_y, screen = function() return S.ox, S.oy end }) end
  if open and visible and ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) and not S.keys_busy then
    if S.section or #selected() > 0 then S.section = nil select_none() forget() elseif S.item >= 0 then open_item(-1) end
  end
  if open then r.defer(loop) end
end
r.defer(loop)
