-- @description Envelope Editor: draw and shape any envelope of any track
-- @author Graham
-- @version 0.2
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
  list = {}, groups = {}, folded = {}, find_env = "", all = L.setting("tracks") ~= "selected", item = -1, points = {}, from = 0, to = 16, low = -.04, high = 1.04, tool = "edit", tab = "set", grid = 1, ghosts = {}, chosen = {},
  snap = L.setting("snap") ~= "0", link = L.setting("link") == "1", ramp = tonumber(L.setting("ramp")) or .01, change = -1, shapes = L.shapes(),
  fill = { wave = "sine", rate = 9, rate_at = 9, depth = 1, centre = .5, phase = 0, grow = 0, width = .5, seed = 1 },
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
  S.track = e and e.track or S.picked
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

local function gather() -- S.groups: the tracks in the list. S.list: their envelopes
  if S.all then S.groups = L.tracks(S.picked)
  else S.groups = S.picked and { { track = S.picked, guid = r.GetTrackGUID(S.picked), name = select(2, r.GetTrackName(S.picked)), list = L.list(S.picked) } } or {} end
  S.list = {}
  for _, g in ipairs(S.groups) do
    g.colour = U.track_colour(g.track)
    for _, e in ipairs(g.list) do e.owner = g.name S.list[#S.list + 1] = e end
  end
end
-- With all tracks in the list, choosing a track in REAPER only scrolls to it. Otherwise it is the one that is edited.
local function rescan()
  local project = r.EnumProjects(-1)
  local picked = r.GetSelectedTrack2(0, 0, true)
  if project ~= S.project then S.picked, S.track, S.e = nil, nil, nil S.project, S.ghosts, S.section, S.behind_track, S.change, S.clip_item = project, {}, nil, nil, -1, nil if not S.link then S.from, S.to = r.GetSet_ArrangeView2(0, false, 0, 0) end end
  if S.behind_track and not r.ValidatePtr2(0, S.behind_track, "MediaTrack*") then S.behind_track = nil end
  local change, now = r.GetProjectStateChangeCount(0), r.time_precise()
  local changed = picked ~= S.picked or change ~= S.change
  if changed or now - (S.read or 0) > .5 then
    if picked ~= S.picked then
      S.picked = picked
      if not S.all then S.e = nil end
      S.scroll_to = picked and r.GetTrackGUID(picked)
    end
    if not S.e then S.track = picked end
    S.read = now
    gather()
    if changed then S.regions, S.scene = L.regions(), nil end
    S.change = change
    local wanted, found, first = S.want or S.e and S.e.guid or picked and S.chosen[r.GetTrackGUID(picked)], nil, nil
    for _, e in ipairs(S.list) do
      if e.guid == wanted then found = e end
      if e.track == picked then first = first or e end
    end
    if not S.gesture then
      if S.want then S.want = nil if found then show(found) end end
      if not found then show(first)
      elseif not S.e or S.item >= r.CountAutomationItems(found.env) then show(found)
      else
        S.e = found
        local points = L.read(found, S.item)
        if not L.same(points, S.points) then -- changed outside this window, or by undo
          S.points = points
          forget()
          local c = S.carried
          if c and S.section and L.same(points, c.before) then S.section = { from = c.from, to = c.to } S.carried = nil end
        end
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
-- Points that a section covers are shown as selected, and move with it
local function covered(p)
  local from, to = section()
  return from and p.t >= from - 1e-6 and p.t <= to + 1e-6
end
local function select_covered(except)
  for i, p in ipairs(S.points) do p.selected = i ~= except and covered(p) or nil end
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

local function round_length(n, from) -- of RATES, in quarter notes. nil for the whole section
  local rate = RATES[n]
  return rate[3] and rate[2] * L.bar_length(from) or rate[2]
end
local function set_level(u)
  local b = base("set")
  if b then S.level = u put(join(b.cut, V.level(b.cut, u))) end
end
local function fill()
  local b = base("fill")
  if not b then return end
  local o = S.fill
  local quarters = L.quarters(b.from, b.to)
  local length = o.quarters or round_length(o.rate, b.from) or quarters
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
  edit("Clear section", V.cleared(cut, S.e.steps))
end
local function delete_selected() edit("Delete points", V.without_selected(S.points)) end
local function selected() local list = {} for _, p in ipairs(S.points) do if p.selected then list[#list + 1] = p end end return list end
local function select_none() for _, p in ipairs(S.points) do p.selected = nil end end
local function section_of_points() -- the section that the selected points cover
  local list = selected()
  if #list < 2 or list[#list].t - list[1].t < 1e-4 then return end
  S.section = { from = list[1].t, to = list[#list].t }
  forget() select_none()
end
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
  local track = S.add_to
  if not track or not r.ValidatePtr2(0, track, "MediaTrack*") then ImGui.CloseCurrentPopup(ctx) return end
  ImGui.TextDisabled(ctx, "Add to " .. (track == r.GetMasterTrack(0) and "Master" or select(2, r.GetTrackName(track))))
  for _, kind in ipairs(L.missing(L.list(track))) do item(kind[1], function() S.want = L.add(track, kind) S.change = -1 end) end
  local function parameter(fx, param) S.want = L.add_parameter(track, fx, param) S.change = -1 end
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
  local counts, all = V.lines_after(S.points)
  if all > 0 then
    ImGui.TextDisabled(ctx, all == 1 and "The highlighted line" or "The " .. all .. " highlighted lines")
    for _, l in ipairs(LINES) do item(l[2] .. (counts[l[1]] and counts[l[1]] < all and "  (" .. counts[l[1]] .. ")" or "") .. "##line" .. l[1], function() set_shape(l[1], l[1] == 5 and 0 or nil) finish("Line shape") end, counts[l[1]] ~= nil) end
  end
  if #list > 1 then item("Use as section", section_of_points) end
  ImGui.Separator(ctx)
  item("To the middle", function() for _, p in ipairs(S.points) do if p.selected then p.u = S.e.rest end end edit("Move points", S.points) end)
  item(#list == 1 and "Delete point" or "Delete points", delete_selected)
end

-- -------------------------------------------------------------- the envelopes ---

local GHOSTS = { 0x6FAEF2FF, 0xE8BD69FF, 0xC792EAFF, 0xF0855AFF, 0x8BC98BFF, 0xF16D83FF }
local function ghost_colour(e) local n = 0 for i, x in ipairs(S.list) do if x.guid == e.guid then n = i end end return GHOSTS[(n - 1) % #GHOSTS + 1] end

local function envelope_row(e, ry, at)
  local on = S.e and e.guid == S.e.guid
  if area("env" .. e.guid, 6, ry, SIDE - 48, 42) and not on then later(function() if L.valid(e) then show(e) end end) end
  local hover = ImGui.IsItemHovered(ctx)
  if on or hover then box(6, ry, SIDE - 20, 42, on and C.accent_dark or C.control, on and alpha(C.accent, .6)) end
  local ghost = S.ghosts[e.guid]
  label(16, ry + 5, e.name, F.bold, not e.active and C.dim or on and C.accent or C.text, SIDE - 70)
  label(16, ry + 23, e.active and e.place .. "  " .. L.text(e, L.now(e, at)) or e.place .. "  off", F.small, on and C.muted or C.dim, SIDE - 70)
  if on then return end
  if area("ghost" .. e.guid, SIDE - 44, ry + 8, 26, 26) then S.ghosts[e.guid] = not ghost or nil end
  local over = ImGui.IsItemHovered(ctx)
  tip(ghost and "Stop showing it behind" or "Show it faintly behind the envelope you're editing")
  local ink = ghost and ghost_colour(e) or over and C.muted or C.border
  U.arc(SIDE - 31, ry + 26, 9, math.pi * 1.2, math.pi * 1.8, ink, 1.6) U.arc(SIDE - 31, ry + 16, 9, math.pi * .2, math.pi * .8, ink, 1.6) dot(SIDE - 31, ry + 21, 2.6, ink)
end
local function track_row(g, ry, folded, count)
  if area("track" .. g.guid, 6, ry, SIDE - 48, 24) then S.folded[g.guid] = not folded or nil end
  local ink = (ImGui.IsItemHovered(ctx) or g.track == S.picked) and C.text or C.muted
  tip(folded and "Show its envelopes" or "Fold its envelopes away")
  box(8, ry + 4, 4, 16, g.colour, nil, 2)
  label(18, ry + 4, g.name, F.bold, ink, SIDE - 92)
  if count == 0 then label(18 + math.min(SIDE - 92, (U.measure(g.name, F.bold))) + 8, ry + 5, "none yet", F.small, C.dim)
  elseif folded then label(SIDE - 80, ry + 5, tostring(count), F.small, C.dim, 24, "right") end
  if area("addto" .. g.guid, SIDE - 42, ry + 1, 22, 22) then S.add_to, S.open_add = g.track, true end
  local over = ImGui.IsItemHovered(ctx)
  tip("Add an envelope to this track")
  line(SIDE - 36, ry + 12, SIDE - 26, ry + 12, over and C.accent or C.dim, 1.6) line(SIDE - 31, ry + 7, SIDE - 31, ry + 17, over and C.accent or C.dim, 1.6)
end
local function sidebar(x, y, h)
  box(x, y, SIDE, h, C.panel, C.border)
  label(x + 14, y + 12, "Envelopes", F.bold, C.text)
  if button("add", x + SIDE - 70, y + 8, 58, 24, "+ Add", nil, "Add an envelope for the selected track or one of its effects", S.picked ~= nil) then S.add_to, S.open_add = S.picked, true end
  for i, choice in ipairs { { true, "All tracks", "Every envelope in the project, track by track" }, { false, "Selected track", "Only the track that is selected in REAPER" } } do
    if button("scope" .. i, x + 10 + (i - 1) * 84, y + 40, i == 1 and 80 or 104, 24, choice[2], S.all == choice[1] and "accent" or nil, choice[3]) and S.all ~= choice[1] then
      S.all = choice[1]
      L.setting("tracks", S.all and "all" or "selected")
      if not S.all then S.left_at = S.e and S.e.guid if S.e and S.e.track ~= S.picked then S.e = nil end elseif not S.e then S.want = S.left_at end
      S.change, S.scroll_to = -1, S.track and r.GetTrackGUID(S.track)
    end
  end
  local top = 72
  if S.all then
    local was = S.find_env
    S.find_env = U.search("##findenv", x + 10, y + 70, SIDE - 20, "Find a track or control", S.find_env)
    if ImGui.IsItemActive(ctx) then S.keys_busy = true end
    if was ~= S.find_env then S.back_to_top = true end
    top = 110
  end
  local at = r.GetPlayState() & 1 == 1 and r.GetPlayPosition2Ex(0) or r.GetCursorPositionEx(0)
  U.child("envelopes", x + 1, y + top, SIDE - 2, h - top - 4, function()
    local scroll, room, ry, searching = ImGui.GetScrollY(ctx), ImGui.GetWindowHeight(ctx), 0, S.all and S.find_env:find("%S")
    if S.back_to_top then ImGui.SetScrollY(ctx, 0) S.back_to_top = nil end
    local function seen(tall) return ry + tall > scroll and ry < scroll + room end -- asking REAPER for hundreds of values takes time
    local any = false
    for _, g in ipairs(S.groups) do
      local rows = {}
      for _, e in ipairs(g.list) do if not searching or U.matches(g.name .. " " .. e.name .. " " .. e.place, S.find_env) then rows[#rows + 1] = e end end
      if #rows > 0 or not searching then
        any = true
        local folded = S.folded[g.guid] and not searching
        if S.all then
          if S.scroll_to == g.guid then ImGui.SetScrollY(ctx, ry) S.scroll_to = nil end
          if seen(24) then track_row(g, ry, folded, #rows) end
          ry = ry + 27
        end
        if not folded then for _, e in ipairs(rows) do if seen(42) then envelope_row(e, ry, at) end ry = ry + 45 end end
        if S.all then ry = ry + 6 end
      end
    end
    if not any then label(14, 6, searching and "Nothing by that name" or "No envelopes yet", F.small, C.dim, SIDE - 30) end
    return ry
  end)
  if S.open_add then ImGui.OpenPopup(ctx, "addmenu") S.open_add = nil end
  popup("addmenu", add_menu)
end

-- ------------------------------------------------------------------ the graph ---

local G = {} -- where the graph is: x, y, w, h
local function to_x(t) return G.x + (t - S.from) / (S.to - S.from) * G.w end
local function to_t(x) return S.from + (x - G.x) / G.w * (S.to - S.from) end
local function to_y(u) return G.y + G.h * (1 - (u - S.low) / (S.high - S.low)) end
local function to_u(y) return S.low + (1 - (y - G.y) / G.h) * (S.high - S.low) end

-- The curve that f gives, as a line across the graph
-- points: whose places the line must go through, or a fast shape would lose its tips
local function trace(f, colour, thickness, from, to, fill, points)
  local draw = ImGui.GetWindowDrawList(ctx)
  local left, right = math.max(G.x, from and to_x(from) or G.x), math.min(G.x + G.w, to and to_x(to) or G.x + G.w)
  if right <= left then return end
  ImGui.DrawList_PathClear(draw)
  local bottom, x = select(2, U.screen(0, G.y + G.h)), left
  local n = points and V.before(points, to_t(left)) + 1
  while true do
    while n and points[n] and to_x(points[n].t) < x do
      if n == 1 or points[n].t - points[n - 1].t > 1e-9 then -- a new stroke, as a sharp corner would stick out
        local px, py = U.screen(to_x(points[n].t), to_y(f(points[n].t)))
        ImGui.DrawList_PathLineTo(draw, px, py) ImGui.DrawList_PathStroke(draw, colour, 0, thickness) ImGui.DrawList_PathLineTo(draw, px, py)
      end
      n = n + 1
    end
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

-- A small picture of a line's shape
local function line_picture(x, y, w, h, shape, ink)
  local px, py
  for k = 0, 16 do
    local qx, qy = x + w * k / 16, y + h * (1 - V.ease(shape, shape == 5 and .6 or 0, k / 16))
    if px then line(px, py, qx, qy, ink, 1.6) end
    px, py = qx, qy
  end
  if shape == 1 then line(x + w, y + h, x + w, y, ink, 1.6) end
  if shape == 5 then dot(x + w * .64, y, 2.4, C.warning) line(x + w * .64, y, x + w * .86, y + h * .75, alpha(C.warning, .6), 1) end
end
local function shape_name(p) for _, l in ipairs(LINES) do if l[1] == p.shape then return p.shape == 5 and ("Bezier %.0f%%"):format(p.tension * 100) or l[2] end end return "" end
-- p: the point whose line is described too
local function readout(t, u, extra, p)
  local text = L.time_text(t) .. "    " .. L.text(S.e, u) .. (extra or "")
  local first, name = U.measure(text, F.small), p and shape_name(p)
  local w = first + 16 + (p and 44 + U.measure(name, F.small) or 0)
  local x, y = clamp(to_x(t) + 12, G.x + 4, G.x + G.w - w - 4), clamp(to_y(u) - 34, G.y + 4, G.y + G.h - 28)
  box(x, y, w, 24, C.panel, C.border, 5)
  label(x + 8, y + 5, text, F.small, C.text)
  if p then line(x + first + 18, y + 5, x + first + 18, y + 19, C.border, 1) line_picture(x + first + 27, y + 7, 16, 10, p.shape, C.accent) label(x + first + 50, y + 5, name, F.small, C.muted) end
end

-- The handles of the lines on both sides of the selected points: { line, which, x, y, from x and y, real }. A line that isn't a bezier becomes one
-- when its handle is dragged.
local function handles()
  local list, chosen, have = {}, 0, {}
  if S.e.steps or S.tool ~= "edit" or section() then return list end
  for _, p in ipairs(S.points) do if p.selected then chosen = chosen + 1 end end
  if chosen == 0 or chosen > 8 then return list end
  local function add(n, which)
    local p, q = S.points[n], S.points[n + 1]
    if not p or not q or p.shape == 1 or have[n * 2 + which] then return end
    local x1, y1, x2, y2 = to_x(p.t), to_y(p.u), to_x(q.t), to_y(q.u)
    if x2 - x1 < 16 or math.abs(y2 - y1) < 4 then return end -- a level line has nothing to bend
    have[n * 2 + which] = true
    local a, b, c, d = V.handles(p.shape == 5 and p.tension or 0)
    if which == 2 then a, b = c, d end
    list[#list + 1] = { n = n, which = which, x = x1 + (x2 - x1) * a, y = y1 + (y2 - y1) * b, px = which == 1 and x1 or x2, py = which == 1 and y1 or y2, real = p.shape == 5 }
  end
  for i, p in ipairs(S.points) do if p.selected then add(i, 1) add(i - 1, 2) end end
  return list
end
local function handle_at(mx, my, point)
  local best, off = nil, 9
  if point then local p = S.points[point] off = math.min(9, math.sqrt((to_x(p.t) - mx) ^ 2 + (to_y(p.u) - my) ^ 2)) end
  for _, h in ipairs(S.handles or {}) do
    local d = math.sqrt((h.x - mx) ^ 2 + (h.y - my) ^ 2)
    if d < off then best, off = h, d end
  end
  return best
end

-- The mouse on the graph and its ruler
local function mouse()
  area("graph", G.x, G.y - RULER, G.w, G.h + RULER)
  local hover = ImGui.IsItemHovered(ctx)
  local ox, oy = U.screen(0, 0)
  local mx, my = ImGui.GetMousePos(ctx)
  mx, my = mx - ox, my - oy
  local g, e = S.gesture, S.e
  S.pointed, S.over, S.handle = nil, nil, nil
  if hover then
    local wheel, sideways = ImGui.GetMouseWheel(ctx)
    local length = S.to - S.from
    if sideways ~= 0 then view(S.from - sideways * length * .06, S.to - sideways * length * .06) end
    if wheel ~= 0 then
      if ImGui.IsKeyDown(ctx, ImGui.Mod_Alt) or ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) then view(S.from - wheel * length * .06, S.to - wheel * length * .06)
      elseif ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) then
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
    local from, to = nil, nil
    if my >= G.y - RULER + 20 and e then from, to = section() end
    local edge = from and (math.abs(mx - to_x(from)) < 5 and to or math.abs(mx - to_x(to)) < 5 and from)
    local inside = from and t > from and t < to
    if edge then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeEW) elseif inside then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) end
    if ImGui.IsMouseClicked(ctx, 0) then
      if inside and not edge then S.gesture = { kind = "carry", before = S.points, from = from, to = to, x = mx, at = snapped(t), copy = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) }
      else S.gesture = { kind = "section", from = edge or snapped(t), at = snapped(t), x = mx, ruler = true, t = t } end
    end
    return
  end
  if not e then return end

  if hover and not g then
    local near, segment = nil, nil
    if S.tool == "edit" then near, segment = nearest(mx, my) S.handle = handle_at(mx, my, near) if S.handle then near, segment = nil, nil end end
    local from, to = section()
    local inside = from and (S.tool == "edit" or S.tool == "section") and (near and covered(S.points[near]) or not near and t > from and t < to and not (segment and ImGui.IsKeyDown(ctx, ImGui.Mod_Alt))) -- dragging there carries the section
    S.pointed, S.over = near, segment
    -- The strip along the bottom of an automation item opens it
    if my > G.y + G.h - 18 then for _, one in ipairs(S.items or {}) do if t >= one.from and t < one.to and one.n ~= S.item then
      ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand)
      if ImGui.IsMouseClicked(ctx, 0) then later(function() open_item(one.n) end) return end
    end end end
    if near or S.handle or inside then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) elseif segment then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeNS) end
    if ImGui.IsMouseClicked(ctx, 1) then
      if near or segment then
        if inside and near then select_covered()
        elseif not S.points[near or segment].selected then select_none() S.points[near or segment].selected = true end
        ImGui.OpenPopup(ctx, "pointmenu")
      elseif S.tool == "edit" then S.gesture = { kind = "box", button = 1, before = S.points, x = mx, y = my, t = t, u = to_u(my), add = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) or ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) } end
    elseif ImGui.IsMouseDoubleClicked(ctx, 0) and S.tool == "edit" then
      S.gesture = nil
      if near then S.focus_value = true
      elseif S.handle then local list = V.copy(S.points) list[S.handle.n].shape, list[S.handle.n].tension = 0, 0 forget() edit("Straighten line", list)
      else
        local at = snapped(t)
        local low, high = limits()
        if at >= low and at <= high then S.section = nil forget() edit("Add point", V.added(S.points, at, segment and V.at(S.points, at) or u, e.steps and 1 or nil)) end
      end
    elseif ImGui.IsMouseClicked(ctx, 0) then
      if S.tool == "draw" then forget() S.gesture = { kind = "draw", before = S.points, stroke = {}, t = t, u = u }
      elseif S.tool == "line" then forget() S.gesture = { kind = "line", before = S.points, t = snapped(t), u = u }
      elseif inside then S.gesture = { kind = "carry", before = S.points, from = from, to = to, x = mx, y = my, index = near, more = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) }
        S.gesture.copy = S.gesture.more
      elseif S.tool == "section" then S.gesture = { kind = "section", from = snapped(t), x = mx, t = t }
      elseif S.handle then local h = S.handle S.gesture = { kind = "handle", before = V.copy(S.points), index = h.n, which = h.which, x = mx, y = my, dx = h.x - mx, dy = h.y - my }
      elseif near then
        local p, more = S.points[near], ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut)
        if more then p.selected = not p.selected or nil elseif not p.selected then select_none() p.selected = true end
        if p.selected then S.gesture = { kind = "move", before = V.copy(S.points), index = near, x = mx, y = my, t = p.t, u = p.u } end
      elseif segment then
        local p, q = S.points[segment], S.points[segment + 1]
        local together = p.selected and q and q.selected and #selected() > 2 and not ImGui.IsKeyDown(ctx, ImGui.Mod_Alt) -- a line among selected points moves them all
        if not together then select_none() p.selected = true end
        local before = V.copy(S.points)
        if ImGui.IsKeyDown(ctx, ImGui.Mod_Alt) and q then S.gesture = { kind = "bend", before = before, index = segment, y = my, tension = p.shape == 5 and p.tension or 0, up = q.u >= p.u }
        else
          if q and p.shape ~= 1 and not together then before[segment + 1].selected = true q.selected = true end
          S.gesture = { kind = "move", before = before, index = segment, x = mx, y = my, t = p.t, u = p.u, flat = not together }
        end
      else S.gesture = { kind = "box", button = 0, before = S.points, x = mx, y = my, t = t, u = to_u(my), add = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) or ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) } end
    end
    g = S.gesture
  end
  if not g then return end

  if ImGui.IsMouseDown(ctx, g.button or 0) then
    local far = math.abs(mx - (g.x or mx)) + math.abs(my - (g.y or my)) > 3
    if g.kind == "section" then
      if math.abs(mx - g.x) > 4 then g.moved = true end
      if g.moved then
        local to = snapped(t)
        S.section = { from = math.min(g.from, to), to = math.max(g.from, to) }
      end
    elseif g.kind == "box" and (g.moved or far) then
      if not g.moved then S.section = nil forget() end
      g.moved, g.to_t, g.to_u = true, t, clamp(to_u(my), S.low, S.high)
      S.points = V.boxed(g.before, g.t, t, g.u, g.to_u, g.add)
    elseif g.kind == "carry" and (g.moved or math.abs(mx - g.x) > 4 or g.index and far) then
      if ImGui.IsKeyPressed(ctx, ImGui.Key_Escape, false) then
        S.points, S.section, S.gesture, S.stopped = g.before, { from = g.from, to = g.to }, nil, true
        L.write(e, S.item, S.points)
        return
      end
      g.moved = true
      g.sideways = g.sideways or math.abs(mx - g.x) > 4
      local low, high = limits()
      local at = g.sideways and math.max(low, snapped(g.from + (mx - g.x) / G.w * (S.to - S.from))) or g.from
      local quarters = at > g.from and L.quarters(g.from, at) or -L.quarters(at, g.from)
      if high < math.huge then quarters = math.min(quarters, L.quarters(g.to, high)) end
      if math.abs(quarters) < 1e-6 then quarters = 0 end
      -- Once it copies it goes on copying, as the key is often let go just before the mouse button
      g.copy, g.quarters = g.copy or ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut), quarters
      g.rise = 0 -- held by a point, it also moves up and down
      if g.index then
        g.rise = (g.y - my) / G.h * (S.high - S.low)
        if e.steps then g.rise = math.floor(g.before[g.index].u + g.rise + .5) - g.before[g.index].u end
      end
      local place = L.shifted(quarters)
      S.points = quarters == 0 and g.rise == 0 and g.before or V.carried(g.before, g.from, g.to, place, { copy = g.copy, steps = e.steps, ramp = S.ramp, rise = g.rise })
      L.write(e, S.item, S.points)
      S.section = { from = place(g.from), to = place(g.to) }
    elseif g.kind == "handle" and (g.moved or far) then
      g.moved = true
      local list = V.copy(g.before)
      local p, q = list[g.index], list[g.index + 1]
      local w, h = to_x(q.t) - to_x(p.t), to_y(q.u) - to_y(p.u)
      p.shape, p.tension = 5, V.tension_at(g.which, (mx + g.dx - to_x(p.t)) / w, (my + g.dy - to_y(p.u)) / h, w, h)
      S.points = list L.write(e, S.item, list)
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
      if g.moved and S.section.to - S.section.from > 1e-4 then select_none() forget()
      elseif g.ruler then r.SetEditCurPos2(0, g.at or g.from, false, false)
      else S.section = nil select_none() forget() end
      if S.section and S.section.to - S.section.from <= 1e-4 then S.section = nil end
    elseif g.kind == "box" then
      if not g.moved and g.button == 0 then S.section = nil select_none() forget() end
    elseif g.kind == "carry" then
      if not g.moved then
        if g.at then r.SetEditCurPos2(0, g.at, false, false)
        elseif g.index then -- a click on one of its points goes on with the points
          if g.more then select_covered(g.index) else select_none() S.points[g.index].selected = true end
          S.section = nil forget()
        else S.section = nil select_none() forget() end
      elseif g.quarters ~= 0 or g.rise ~= 0 then S.carried = not g.copy and g or nil forget() finish(g.copy and g.quarters ~= 0 and "Copy section" or "Move section") end
    elseif g.moved then
      forget()
      finish(g.kind == "move" and "Move points" or (g.kind == "bend" or g.kind == "handle") and "Bend line" or "Draw")
      if g.kind == "draw" or g.kind == "line" then select_none() end
    end
  end
end

local function graph(x, y, w, h)
  G.x, G.y, G.w, G.h = x + AXIS, y + RULER, w - AXIS, h - RULER
  local e = S.e
  box(x, y, w, h, C.well, C.border)
  if not e then
    local words = S.track and "This track has no envelopes yet" or #S.list > 0 and "Choose an envelope on the left" or "Select a track"
    label(x, y + h / 2 - 24, words, F.title, C.muted, w, "centre")
    if S.track then label(x, y + h / 2 + 6, S.all and #S.list > 0 and "Add one on the left, or choose one from another track." or "Add one on the left, for its volume, its pan or any control of its effects.", F.body, C.dim, w, "centre") end
    return
  end
  S.items = L.items(e)
  S.handles = handles()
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
  trace(function(t) return L.now(e, t) end, ink, 2, nil, nil, alpha(ink, .07), #S.items == 0 and S.points or nil)
  if #S.items > 0 then trace(function(t) return V.at(S.points, t) end, alpha(S.item >= 0 and C.accent or C.text, .45), 1.2, S.item >= 0 and low or nil, S.item >= 0 and high or nil) end

  -- The line under the mouse, and the lines that the panel below is about
  if S.over and S.points[S.over + 1] then trace(function(t) return V.at(S.points, t) end, alpha(C.text, .6), 2.4, S.points[S.over].t, S.points[S.over + 1].t, nil, S.points) end
  local i = S.section and #S.points or math.max(1, V.before(S.points, S.from))
  while i < #S.points and S.points[i].t < S.to do
    local n = i
    while n < #S.points and S.points[n].selected do n = n + 1 end
    if n > i then trace(function(t) return V.at(S.points, t) end, C.text, 2.4, S.points[i].t, S.points[n].t, nil, S.points) end
    i = math.max(n, i + 1)
  end
  S.handles = handles()
  for _, h in ipairs(S.handles) do
    local hot = S.handle and S.handle.n == h.n and S.handle.which == h.which or S.gesture and S.gesture.kind == "handle" and S.gesture.index == h.n
    local colour = (h.real or hot) and C.warning or alpha(C.warning, .5)
    line(h.px, h.py, h.x, h.y, alpha(colour, hot and .9 or .5), 1.2)
    dot(h.x, h.y, hot and 5.6 or 4.4, colour) if not h.real and not hot then dot(h.x, h.y, 2.8, C.well) end
  end

  local first, shown = math.max(1, V.before(S.points, S.from)), 0
  local last = V.before(S.points, S.to)
  local crowded = last - first > G.w / 5
  for i = first, last do
    local p = S.points[i]
    local px, py = to_x(p.t), to_y(p.u)
    local big, lit = i == S.pointed or p.selected, p.selected or covered(p)
    if px >= G.x - 6 and (not crowded or big) then
      dot(px, py, big and 6.5 or lit and 5.4 or 4.8, ink) if not lit then dot(px, py, big and 4.2 or 2.8, C.well) end
      shown = shown + 1
    end
  end
  local cursor, play = to_x(r.GetCursorPositionEx(0)), nil
  line(cursor, G.y - 18, cursor, G.y + G.h, alpha(C.text, .45), 1)
  if r.GetPlayState() & 1 == 1 then play = to_x(r.GetPlayPosition2Ex(0)) line(play, G.y, play, G.y + G.h, C.warning, 1.5) end
  ruler(lines)
  if S.section then local a, b = math.max(G.x, to_x(S.section.from)), math.min(G.x + G.w, to_x(S.section.to)) if b > a then
    box(a, G.y - 19, b - a, 19, alpha(C.accent, .16), nil, .01)
    if b - a > 40 then for k = -1, 1 do line((a + b) / 2 + k * 4, G.y - 14, (a + b) / 2 + k * 4, G.y - 6, alpha(C.accent, .9), 1.4) end end -- something to hold
  end end
  local g = S.gesture
  if g and g.kind == "box" and g.moved then
    local x1, x2, y1, y2 = to_x(math.min(g.t, g.to_t)), to_x(math.max(g.t, g.to_t)), to_y(math.max(g.u, g.to_u)), to_y(math.min(g.u, g.to_u))
    box(x1, y1, x2 - x1, y2 - y1, alpha(C.text, .07), alpha(C.text, .6), 2)
    local n = #selected()
    label(x1 + 6, y1 + 4, n == 1 and "1 point" or n .. " points", F.small, C.text)
  end
  if S.shown then readout(S.shown.t, S.shown.u)
  elseif g and (g.kind == "bend" or g.kind == "handle") then readout(S.points[g.index].t, S.points[g.index].u, nil, S.points[g.index])
  elseif g and g.kind == "carry" and g.moved then
    local text = (g.copy and "Copy to " or "Move to ") .. L.time_text(S.section.from) .. (g.copy and "" or r.GetOS():match("^Win") and "    hold Ctrl to copy" or "    hold Cmd to copy")
    local w = U.measure(text, F.small) + 16
    local bx = clamp(to_x(S.section.from) + 8, G.x + 4, G.x + G.w - w - 4)
    box(bx, G.y + 8, w, 24, C.panel, C.border, 5) label(bx + 8, G.y + 13, text, F.small, C.text)
  elseif S.gesture and S.gesture.stroke then readout(S.gesture.kind == "draw" and S.gesture.t or S.gesture.stroke[#S.gesture.stroke].t, S.gesture.kind == "draw" and S.gesture.u or S.gesture.stroke[#S.gesture.stroke].u)
  elseif S.pointed then readout(S.points[S.pointed].t, S.points[S.pointed].u, nil, S.points[S.pointed + 1] and S.points[S.pointed])
  elseif S.over then local t = to_t(ImGui.GetMousePos(ctx) - U.screen(0, 0)) readout(t, V.at(S.points, t), nil, S.points[S.over + 1] and S.points[S.over]) end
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
      local hertz = tonumber(text:match("^([%d%.]+) ?Hz$"))
      if hertz and hertz >= 1000 then text = ("%.3g kHz"):format(hertz / 1000) end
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
  menu_button("saved", x, y + 48, 98, o.saved and o.saved_name or "Saved", "Shapes you saved from a section", function()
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
  -- The slider goes through the same lengths as the list, from long to short, without those that don't fit in the section
  local from, to = section()
  local all, stops, at = L.quarters(from, to), { 1 }, 1
  for i = 2, #RATES do if round_length(i, from) < all - 1e-6 then stops[#stops + 1] = i end end
  for i, n in ipairs(stops) do if n <= o.rate_at then at = i + (stops[i + 1] and (o.rate_at - n) / (stops[i + 1] - n) or 0) end end
  local new, done = U.slider("rate", x + 104, y + 49, 172, #stops > 1 and (at - 1) / (#stops - 1) or 0, "Rate   " .. (o.quarters and ("%.2f x 1/4"):format(o.quarters) or RATES[o.rate][1]), nil, "How long each round lasts, in time with the song.\nHold Shift for lengths in between.")
  if new then
    local was, place = o.quarters or o.rate, 1 + new * (#stops - 1)
    local n = math.floor(place)
    local a, b = stops[n], stops[n + 1]
    if ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and b and place - n > .02 then
      local long, short = round_length(a, from) or all, round_length(b, from)
      o.rate, o.rate_at, o.quarters = a, a + (b - a) * (place - n), long * (short / long) ^ (place - n)
    else o.rate = stops[math.floor(place + .5)] o.rate_at, o.quarters = o.rate, nil end
    if S.base and S.base.kind == "fill" and was ~= (o.quarters or o.rate) then fill() end
  end
  if done and S.base and S.base.kind == "fill" then finish("Change shape") end
  if button("ratelist", x + 280, y + 48, 26, 26, "", nil, "Choose the length from a list") then ImGui.OpenPopup(ctx, "rates") end
  U.chevron(x + 293, y + 61, C.muted)
  popup("rates", function() for i, rate in ipairs(RATES) do item(rate[1], function() o.rate, o.rate_at, o.quarters = i, i, nil changed() end, o.rate == i and not o.quarters) end end)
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
    local same = true
    for _, q in ipairs(list) do same = same and math.abs(q.u - p.u) < 1e-6 end
    local text = typed("value", x, y + 60, 110, same and L.text(S.e, p.u) or "several", #list == 1 and "Type a value and press Enter, such as -6 dB" or "Type a value and press Enter to give it to all of them")
    if text and text ~= "several" then local u = L.parse(S.e, text) if u then for _, q in ipairs(list) do q.u = u end edit("Set value", S.points) else say("That isn't a value for " .. S.e.name, true) end end
    if #list == 1 then
      label(x + 122, y + 42, "Position", F.small, C.muted)
      local at = typed("time", x + 122, y + 60, 110, L.time_text(p.t), "Bar, beat and hundredths. Press Enter to move it")
      local t = at and L.time_from(at)
      if t then local low, high = limits() select_none() p.selected = true edit("Move point", V.moved(S.points, clamp(t, low, high) - p.t, 0)) end
    end
    local counts, all = V.lines_after(S.points)
    local bent, kinds, bends = nil, 0, true
    for _ in pairs(counts) do kinds = kinds + 1 end
    for i = 1, #S.points - 1 do local q = S.points[i] if q.selected and q.shape == 5 then bent = bent or q bends = bends and math.abs(q.tension - bent.tension) < 1e-3 end end
    label(x + 256, y + 42, all == 0 and "No line follows the last point" or all == 1 and "The highlighted line" or kinds == 1 and "The " .. all .. " highlighted lines" or "The " .. all .. " highlighted lines are of " .. kinds .. " kinds", F.small, C.muted)
    for i, l in ipairs(LINES) do
      -- Lit when every line has it. With several kinds, each has a frame and says how many.
      local lx, n = x + 256 + (i - 1) * 44, counts[l[1]] or 0
      local on = n > 0 and n == all
      if button("shape" .. l[1], lx, y + 58, 38, 28, "", on and "accent" or nil, l[2] .. (n > 0 and not on and ("\n%d of %d lines. Click to make them all so."):format(n, all) or ""), all > 0) then set_shape(l[1], l[1] == 5 and not bent and .4 or nil) finish("Line shape") end
      if n > 0 and not on then box(lx, y + 58, 38, 28, nil, alpha(C.accent, .8), 5) end
      line_picture(lx + 8, y + 65, 22, 14, l[1], all == 0 and C.dim or n > 0 and C.accent or C.text)
      if n > 0 and not on then local tw = U.measure(tostring(n), F.small) + 8 box(lx + 42 - tw, y + 79, tw, 15, C.accent_dark, alpha(C.accent, .8), 7) label(lx + 46 - tw, y + 79, tostring(n), F.small, C.accent) end
    end
    if bent then
      local new, done = slider("tension", "Bend", x + 532, y + 42, math.min(180, w - 532 - 100), bent.tension / 2 + .5, bends and ("%.0f%%"):format(bent.tension * 100) or "several", .5, "You can also drag the handles, or hold Alt and drag the line itself")
      if new then
        local points = V.copy(S.points)
        for _, q in ipairs(points) do if q.selected and q.shape == 5 then q.tension = new * 2 - 1 end end
        put(points)
      end
      if done then finish("Bend line") end
    end
    if #list > 1 and button("assection", x + w - 120, y + 10, 120, 26, "Use as section", nil, "Fill, scale, move or copy the part these points cover") then later(section_of_points) end
    if button("delete", x + w - 80, y + 58, 80, 28, "Delete", nil, "Or press Delete") then later(delete_selected) end
  else
    label(x, y + 34, S.item >= 0 and "Editing one automation item. All its repeats and copies change with it." or "Double-click to add a point, and drag to select several. Drag along the ruler to choose a section.", F.body, C.muted, w - 130)
    label(x, y + 58, S.tool == "draw" and "Draw freehand over the curve." or S.tool == "line" and "Drag to draw a straight line." or S.tool == "section" and "Drag across the graph to choose a section. Drag the section to move it." or "Select a point and drag its handles to bend the lines beside it. Hold Shift to ignore the grid.", F.small, C.dim, w - 130)
    if S.clip and button("pastehere", x + w - 116, y + 42, 116, 28, "Paste at cursor", nil, "Pastes the copied section at the edit cursor") then later(paste) end
  end
end

-- ------------------------------------------------------------------ the window ---

local function toolbar(x, y, w)
  for i, t in ipairs { { "edit", "Edit", "Select and move points. Drag a box around several." }, { "draw", "Draw", "Draw freehand" }, { "line", "Line", "Draw straight lines" }, { "section", "Section", "Choose a section by dragging across the graph. The ruler does the same with any tool." } } do
    if button("tool" .. t[1], x + (i - 1) * 50, y, i == 4 and 60 or 46, 26, t[2], S.tool == t[1] and "accent" or nil, t[3] .. "  (" .. i .. ")") then S.tool = t[1] end
  end
  if button("snap", x + 222, y, 48, 26, "Snap", S.snap and "accent" or nil, "Keeps to the grid. Hold Shift to ignore it for a moment.") then S.snap = not S.snap L.setting("snap", S.snap and 1 or 0) end
  menu_button("grid", x + 274, y, 112, GRIDS[S.grid][1], "The size of the grid", function() for i, g in ipairs(GRIDS) do item(g[1], function() S.grid = i end, S.grid == i) end end)
  if S.item >= 0 then if button("back", x + 394, y, 142, 26, "Back to the envelope", "accent", "Stop editing this automation item") then later(function() open_item(-1) end) end
  elseif S.e and not S.e.active then if button("on", x + 394, y, 142, 26, "It's off. Turn it on", "warning", "REAPER ignores this envelope while it's off") then local e = S.e later(function() L.set_active(e, true) L.undo("Turn on envelope") S.change = -1 end) end end
  local names = { nothing = "Behind: nothing" }
  local _, other = nil, nil
  if S.behind_track then _, other = r.GetTrackName(S.behind_track) end
  menu_button("behind", x + w - 318, y, 148, S.behind == "nothing" and names.nothing or "Behind: " .. (other or "this track"), "Which track's notes or sound to show behind the curve", function()
    item("This track", function() S.behind, S.behind_track, S.scene = nil, nil, nil end, S.behind ~= "nothing" and not S.behind_track)
    item("Nothing", function() S.behind = "nothing" end, S.behind == "nothing")
    ImGui.Separator(ctx)
    for i = 0, r.CountTracks(0) - 1 do
      local t = r.GetTrack(0, i)
      if t ~= S.track and r.CountTrackMediaItems(t) > 0 then local _, name = r.GetTrackName(t) item(name .. "##" .. i, function() S.behind, S.behind_track, S.scene = nil, t, nil end, S.behind_track == t) end
    end
  end)
  if button("link", x + w - 164, y, 112, 26, "Follow arrange", S.link and "accent" or nil, "Scrolls and zooms together with REAPER's arrange view") then S.link = not S.link S.arrange_from = nil L.setting("link", S.link and 1 or 0) end
  if button("fit_view", x + w - 46, y, 46, 26, "Fit", nil, "Shows the section, or the whole song") then
    S.low, S.high = -.04, 1.04
    if S.section then local pad = (S.section.to - S.section.from) * .06 view(math.max(0, S.section.from - pad), S.section.to + pad) else view(0, song_end()) end
  end
end

local function keys()
  if S.keys_busy or not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) or S.gesture then return end
  local function hit(name) return ImGui.IsKeyPressed(ctx, ImGui["Key_" .. name], false) end
  local command = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut)
  if command then
    if hit("Z") then later(function() r.Main_OnCommand(ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and 40030 or 40029, 0) S.change = -1 end)
    elseif not S.e then return
    elseif hit("C") then copy_section() elseif hit("V") then paste()
    elseif hit("X") then copy_section(true) clear_section()
    elseif hit("A") then S.section = nil forget() for _, p in ipairs(S.points) do p.selected = true end end
    return
  end
  if hit("Space") then r.Main_OnCommandEx(40044, 0, 0) end
  for i, t in ipairs { "edit", "draw", "line", "section" } do if hit(tostring(i)) then S.tool = t end end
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
  if S.message and r.time_precise() - S.said > 6 then S.message = nil end
  U.header(w, "ENVELOPE / EDITOR", S.message or S.e and name .. "  -  " .. S.e.full or name or "No track selected", S.message and S.problem, { 8, 18, 12, 21 })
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
  ImGui.SetNextWindowSizeConstraints(ctx, 1100, 480, 6000, 4000)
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
  if open and visible and not S.gesture and not S.stopped and not S.keys_busy and ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then
    if S.section or #selected() > 0 then S.section = nil select_none() forget() elseif S.item >= 0 then open_item(-1) end
  end
  S.stopped = nil
  if open then r.defer(loop) end
end
r.defer(loop)
