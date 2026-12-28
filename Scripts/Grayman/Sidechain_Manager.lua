-- @description Sidechain Manager: connect, meter and repair sidechains on any plugin
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Choose a trigger track and a plugin. The Manager makes the send, sets up channels and
--   plugin pins, and switches the plugin to its sidechain where it can.

local r = reaper
local TITLE = "Sidechain Manager"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local L = dofile(dir .. "Sidechain_lib.lua")
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, measure, fitted, label = U.alpha, U.box, U.measure, U.fitted, U.label
local tip, area, button, matches, track_colour = U.tip, U.area, U.button, U.matches, U.track_colour

-- ----------------------------------------------------------------- state ---

local S = { rows = {}, change = -1, scanned = 0, src = nil, dst = nil, guid = nil, input = 1, add = nil, search = "", find = "", peaks = {}, project = r.EnumProjects(-1) }
local NEW_PLUGINS = { "ReaComp", "ReaGate" }

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end

local function rescan()
  local project, change, now = r.EnumProjects(-1), r.GetProjectStateChangeCount(0), r.time_precise()
  if project ~= S.project then S.project, S.src, S.dst, S.guid, S.message = project, nil, nil, nil, nil end
  if change ~= S.change or now - S.scanned > 2 or S.force then
    S.rows, S.change, S.scanned, S.force = L.scan(), change, now, false
  end
end

-- The chosen target, looked up again each time because effects move.
local function target()
  if not (S.dst and L.valid(S.dst) and S.guid) then return nil end
  for _, e in ipairs(L.listeners(S.dst)) do
    if e.guid == S.guid then return e, e.inputs[S.input] or e.inputs[1] end
  end
end

local function use_selection()
  local first, second = r.GetSelectedTrack(0, 0), r.GetSelectedTrack(0, 1)
  S.src, S.dst, S.guid, S.add = nil, nil, nil, nil
  -- An open plugin window is the clearest sign of the target.
  local ok, number, item, _, fx = r.GetTouchedOrFocusedFX(1)
  if ok and item < 0 and number >= 0 then
    local track = r.GetTrack(0, number)
    if track then
      local guid = r.TrackFX_GetFXGUID(track, fx)
      for _, e in ipairs(L.listeners(track)) do if e.guid == guid then S.dst, S.guid, S.input = track, guid, 1 end end
    end
  end
  if S.dst then
    S.src = first ~= S.dst and first or second
  else
    S.src = first
    if second then
      local e = L.listeners(second)[1]
      S.dst, S.input = second, 1
      if e then S.guid = e.guid else S.add = NEW_PLUGINS[1] end
    end
  end
end

local function connect()
  local ok, detail
  if S.add then ok, detail = L.connect_new(S.src, S.dst, S.add)
  else
    local e, input = target()
    if not e then say("Choose a trigger and a plugin first.", true) return end
    ok, detail = L.connect(S.src, e, input)
    if ok then
      local d = L.detector(e.track, e.fx)
      if d and d.careful then detail = nil say(("Connected. Now set %s in %s yourself: it can get very loud."):format(d.name, e.name)) S.force = true return end
      if not d then say(("Connected. If nothing happens, look for a sidechain switch in %s."):format(e.name)) S.force = true return end
    end
  end
  if ok then say(detail and ("Connected, and switched on \"%s\"."):format(detail) or "Connected.") S.add = nil else say(detail or "That didn't work.", true) end
  S.force = true
end

-- --------------------------------------------------------------- pickers ---

local function row_in_list(id, text, note, colour, indent, chosen)
  local x, y = ImGui.GetCursorScreenPos(ctx)
  local width = ImGui.GetContentRegionAvail(ctx)
  local clicked = ImGui.Selectable(ctx, "##" .. id, chosen, 0, width, 26)
  local list = ImGui.GetWindowDrawList(ctx)
  if colour then ImGui.DrawList_AddRectFilled(list, x + 5, y + 5, x + 8, y + 21, colour, 1.5) end
  local noted = note and measure(note, F.small) or 0
  ImGui.DrawList_AddText(list, x + 15 + (indent or 0), y + 5, C.text, fitted(text, F.body, width - 30 - (indent or 0) - noted))
  if note then ImGui.PushFont(ctx, F.small) ImGui.DrawList_AddText(list, x + width - noted - 8, y + 7, C.dim, note) ImGui.PopFont(ctx) end
  return clicked
end

local function begin_picker(id, width)
  ImGui.SetNextWindowSize(ctx, width, 380)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 10, 10)
  local open = ImGui.BeginPopup(ctx, id)
  if open then
    if ImGui.IsWindowAppearing(ctx) then S.search = "" ImGui.SetKeyboardFocusHere(ctx) end
    ImGui.SetNextItemWidth(ctx, -1)
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_FramePadding, 9, 7)
    _, S.search = ImGui.InputTextWithHint(ctx, "##search", "Search", S.search)
    ImGui.PopStyleVar(ctx)
  else ImGui.PopStyleVar(ctx) end
  return open
end
local function end_picker() ImGui.EndPopup(ctx) ImGui.PopStyleVar(ctx) end

local function trigger_picker(width)
  if not begin_picker("trigger", width) then return end
  if ImGui.BeginChild(ctx, "tracks") then
    local any
    for i = 0, r.CountTracks(0) - 1 do
      local track = r.GetTrack(0, i)
      local name = L.track_name(track)
      if track ~= S.dst and matches((i + 1) .. " " .. name, S.search) then
        any = true
        if row_in_list("t" .. i, name, tostring(i + 1), track_colour(track), 0, track == S.src) then S.src = track S.message = nil ImGui.CloseCurrentPopup(ctx) end
      end
    end
    if not any then ImGui.TextDisabled(ctx, "Nothing matches") end
    ImGui.EndChild(ctx)
  end
  end_picker()
end

local function target_picker(width)
  if not begin_picker("target", width) then S.choices = nil return end
  -- Read once each time it opens, because looking through every plugin is slow in a big project.
  if not S.choices then
    S.choices = {}
    for i = -1, r.CountTracks(0) - 1 do
      local track = i < 0 and r.GetMasterTrack(0) or r.GetTrack(0, i)
      if i >= 0 then S.choices[#S.choices + 1] = { track = track, number = i + 1, name = L.track_name(track), listeners = L.listeners(track) } end
    end
  end
  if ImGui.BeginChild(ctx, "plugins") then
    local any
    for _, choice in ipairs(S.choices) do
      if L.valid(choice.track) and choice.track ~= S.src then
        local prefix, shown = choice.number .. " " .. choice.name .. " ", false
        local function heading()
          if not shown then
            shown, any = true, true
            local x, y = ImGui.GetCursorScreenPos(ctx)
            local list = ImGui.GetWindowDrawList(ctx)
            ImGui.DrawList_AddRectFilled(list, x + 5, y + 6, x + 8, y + 20, track_colour(choice.track), 1.5)
            ImGui.PushFont(ctx, F.bold) ImGui.DrawList_AddText(list, x + 15, y + 5, C.muted, choice.name) ImGui.PopFont(ctx)
            ImGui.Dummy(ctx, 10, 24)
          end
        end
        for _, e in ipairs(choice.listeners) do
          for n, input in ipairs(e.inputs) do
            if matches(prefix .. e.name .. " " .. input.name, S.search) then
              heading()
              if row_in_list(e.guid .. n, e.name, input.name, nil, 6, S.guid == e.guid and S.input == n) then
                S.dst, S.guid, S.input, S.add, S.message = choice.track, e.guid, n, nil, nil
                ImGui.CloseCurrentPopup(ctx)
              end
            end
          end
        end
        for _, name in ipairs(NEW_PLUGINS) do
          if (#choice.listeners == 0 or S.search ~= "") and matches(prefix .. "add new " .. name, S.search) then
            heading()
            if row_in_list(choice.number .. name, "+ " .. name, "Add", nil, 6, false) then
              S.dst, S.guid, S.add, S.message = choice.track, nil, name, nil
              ImGui.CloseCurrentPopup(ctx)
            end
          end
        end
      end
    end
    if not any then ImGui.TextDisabled(ctx, "Nothing matches") end
    ImGui.EndChild(ctx)
  end
  end_picker()
end

-- A field that opens a picker under itself.
local function field(id, x, y, w, caption, text, note, colour)
  local clicked = area("field" .. id, x, y, w, 46)
  local hover = ImGui.IsItemHovered(ctx)
  box(x, y, w, 46, hover and C.control or C.well, hover and C.dim or C.border)
  if colour then box(x + 10, y + 10, 3, 26, colour, nil, 1.5) end
  local left = colour and x + 21 or x + 12
  label(left, y + 6, caption, F.small, C.dim)
  local noted = note and measure(note, F.small) or 0
  label(left, y + 22, text, F.bold, colour and C.text or C.muted, w - (left - x) - 34 - (note and noted + 10 or 0))
  if note then label(x + w - 32 - noted, y + 24, note, F.small, C.dim) end
  U.chevron(x + w - 17, y + 24, C.muted)
  if clicked then ImGui.OpenPopup(ctx, id) end
  local px, py = U.screen(x, y + 50)
  ImGui.SetNextWindowPos(ctx, px, py, ImGui.Cond_Appearing)
end

-- ------------------------------------------------------------------ rows ---

local LOW, HIGH = -48, 12 -- the level control's range in dB; the bottom is off

local function level_control(row, id, x, y, w)
  local volume = L.send_value(row, "D_VOL")
  local db = volume > 0 and 20 * math.log(volume, 10) or -150
  local new, finished = U.slider("level" .. id, x, y, w, (db - LOW) / (HIGH - LOW), db <= LOW and "off" or math.abs(db) < .05 and "0.0 dB" or ("%+.1f dB"):format(db),
    -LOW / (HIGH - LOW), "How loud the trigger is where it arrives. Drag, hold Shift for fine control, double-click for 0 dB.")
  if new then L.set_send(row, "D_VOL", new <= 0 and 0 or 10 ^ ((LOW + new * (HIGH - LOW)) / 20)) end
  if finished then L.undo_point("trigger level") end
end

-- Meters fall gently, so short triggers can be seen.
local function falling(key, value, floor)
  local now, last = r.time_precise(), S.peaks[key]
  local shown = math.max(value, last and last.value - (now - last.time) * 40 or floor)
  S.peaks[key] = { value = shown, time = now }
  return shown
end
local function meter(x, y, w, share, colour, caption, text)
  label(x, y, caption, F.small, C.dim)
  label(x, y, text, F.small, C.muted, w, "right")
  box(x, y + 18, w, 5, C.control, nil, 2.5)
  if share > 0.01 then box(x, y + 18, math.max(5, w * math.min(1, share)), 5, colour, nil, 2.5) end
end

local ROW, GAP = 66, 8
local function row_height(row) return ROW + #row.problems * 32 end

local function draw_row(row, y, w)
  local id = tostring(row.src) .. row.receive.index .. (row.e and row.e.guid .. row.input.first or "none") .. tostring(row.dst)
  local h = row_height(row)
  local muted = L.send_value(row, "B_MUTE") ~= 0
  local broken = #row.problems > 0
  box(0, y, w, h, C.panel, broken and alpha(C.warning, .45) or C.border)

  -- Trigger, arrow, plugin
  local right = w - 460
  local half = (right - 58) / 2
  box(12, y + 14, 3, 38, track_colour(row.src), nil, 1.5)
  label(24, y + 13, L.track_name(row.src), F.bold, muted and C.dim or C.text, half - 14)
  label(24, y + 34, "Track " .. L.track_number(row.src), F.small, C.dim, half - 14)
  U.arrow(18 + half, y + 33, muted and C.border or broken and C.warning or C.accent)
  local px = 24 + half + 28
  box(px, y + 14, 3, 38, row.dst == r.GetMasterTrack(0) and C.dim or track_colour(row.dst), nil, 1.5)
  if row.e then
    if area("open" .. id, px + 6, y + 8, half - 4, 50) then r.TrackFX_Show(row.dst, row.e.fx, 3) end
    local hover = ImGui.IsItemHovered(ctx)
    if hover then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) end
    tip("Open the plugin")
    label(px + 12, y + 13, row.e.name, F.bold, hover and C.accent or C.text, half - 14)
  else label(px + 12, y + 13, "No plugin", F.bold, C.dim, half - 14) end
  label(px + 12, y + 34, L.track_name(row.dst) .. (row.input and "  -  " .. row.input.name or "") .. "  -  " .. L.pair_label(row.receive.pair), F.small, C.dim, half - 14)

  -- Level, where it is taken from, mute
  local x = w - 436
  level_control(row, id, x, y + 21, 104)
  local pre = L.send_value(row, "I_SENDMODE")
  if button("tap" .. id, x + 112, y + 21, 46, 24, pre == 0 and "Post" or "Pre", nil,
    pre == 0 and "After the trigger's fader, so its volume changes the effect. Click for before." or "Before the trigger's fader, so mixing doesn't change the effect. Click for after.") then
    L.set_send(row, "I_SENDMODE", pre == 0 and 3 or 0) L.undo_point("pre or post fader")
  end
  if button("mute" .. id, x + 164, y + 21, 28, 24, "M", muted and "mute" or nil, "Mute this trigger") then L.set_send(row, "B_MUTE", muted and 0 or 1) L.undo_point("mute trigger") end

  -- What arrives, and what the plugin does with it
  local level = L.arriving(row)
  local arriving = falling("in" .. id, level or -60, -60)
  meter(x + 208, y + 18, 84, (arriving + 60) / 60, C.accent, "Trigger", not level and "?" or arriving > -60 and ("%.0f dB"):format(arriving) or "-")
  if not level then area("nolevel" .. id, x + 208, y + 16, 84, 28) tip("The trigger's fader is all the way down, so its level can't be shown. The sidechain still works.") end
  local reduction = L.reduction(row)
  if reduction then
    reduction = falling("gr" .. id, reduction, 0)
    meter(x + 306, y + 18, 78, reduction / 24, C.warning, "Ducking", reduction > .05 and ("%.1f"):format(reduction) or "-")
  end
  if button("remove" .. id, w - 40, y + 21, 28, 24, "", nil, "Remove this sidechain") then S.later = function()
    local ok, why = L.disconnect(row, S.rows)
    if ok then say("Removed.") else say(why, true) end
  end end
  U.cross(w - 26, y + 33, C.muted)

  for i, problem in ipairs(row.problems) do
    local py = y + ROW + (i - 1) * 32 - 6
    U.dot(27, py + 13, 3.5, C.warning)
    label(38, py + 5, problem.text .. (problem.help and ". " .. problem.help or ""), F.body, C.warning, w - 130)
    if problem.fix and button("fix" .. i .. id, w - 74, py + 1, 62, 24, "Fix", "warning", "Repair this sidechain's routing") then S.later = function()
      local ok, why = L.fix(row)
      if ok then say("Fixed.") else say(why, true) end
    end end
  end
end

-- ---------------------------------------------------------------- window ---

local function header(w)
  local n, faults = #S.rows, 0
  for _, row in ipairs(S.rows) do if #row.problems > 0 then faults = faults + 1 end end
  U.header(w, "SIDECHAIN / MANAGER", (n == 0 and "No sidechains in this project" or ("%d sidechain%s"):format(n, n == 1 and "" or "s")) .. (faults > 0 and (", %d to look at"):format(faults) or ""), faults > 0, { 14, 5, 9, 14 })
  if n > 0 then S.find = U.search("##find", w - 238, 13, 220, "Find a track or plugin", S.find) end
end

local function maker(w)
  if S.src and not L.valid(S.src) then S.src = nil end
  if S.dst and not L.valid(S.dst) then S.dst, S.guid, S.add = nil, nil, nil end
  box(18, 74, w - 36, 104, C.panel, C.border)
  local fields = w - 36 - 28 - 34 - 220
  local half = fields / 2
  local y = 88
  field("trigger", 32, y, half, "Trigger", S.src and L.track_name(S.src) or "Choose a track", S.src and tostring(L.track_number(S.src)), S.src and track_colour(S.src))
  trigger_picker(math.max(280, half))
  U.arrow(32 + half + 8, y + 23, C.accent)
  if S.guid and (not S.shown or S.shown.guid ~= S.guid or S.change ~= S.shown.change) then
    local e, input = target()
    S.shown = { guid = S.guid, change = S.change, name = e and e.name, input = input and input.name }
    if not e then S.guid = nil end
  end
  local name, note = "Choose a plugin", nil
  if S.add then name = "New " .. S.add .. " on " .. L.track_name(S.dst)
  elseif S.guid then name, note = S.shown.name .. " on " .. L.track_name(S.dst), S.shown.input end
  field("target", 32 + half + 34, y, half, "Ducks or controls", name, note, S.dst and (S.guid or S.add) and track_colour(S.dst))
  target_picker(math.max(320, half))
  local x = w - 18 - 14 - 206
  if button("selection", x, y, 104, 46, "Use selection", nil, "Fill these in from the selected tracks: the first is the trigger, the second the target.\nIf a plugin's window is open in front, that plugin is the target.") then use_selection() S.message = nil end
  local ready = S.src ~= nil and (S.guid ~= nil or S.add ~= nil)
  if button("connect", x + 112, y, 94, 46, "Connect", "accent", nil, ready) then S.later = connect end
  local text, ink = "Makes the send, channels and plugin pins, and switches the plugin to its sidechain where it can.", C.dim
  if S.message then text, ink = S.message, S.problem and C.warning or C.accent end
  label(33, y + 57, text, F.small, ink, w - 70)
  if S.message and r.time_precise() - S.said > 12 then S.message = nil end
end

local function list(w, h)
  local shown, total = {}, 0
  for _, row in ipairs(S.rows) do
    if L.valid(row.src) and L.valid(row.dst) then
      local text = L.track_name(row.src) .. " " .. L.track_name(row.dst) .. " " .. (row.e and row.e.name or "")
      if matches(text, S.find) or #S.rows == 0 then shown[#shown + 1] = row total = total + row_height(row) + GAP end
    end
  end
  if #shown == 0 then
    local middle = 190 + (h - 190) / 2
    label(0, middle - 24, #S.rows > 0 and "Nothing matches" or "No sidechains yet", F.title, C.muted, w, "centre")
    if #S.rows == 0 then label(0, middle + 4, "Choose a trigger and a plugin above, or select two tracks and click Use selection.", F.body, C.dim, w, "centre") end
    return
  end
  U.child("list", 18, 192, w - 22, h - 198, function()
    local y = 0
    for _, row in ipairs(shown) do draw_row(row, y, w - 36) y = y + row_height(row) + GAP end
    return total
  end)
end

local function loop()
  rescan()
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1000, 620, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 820, 360, 4000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    local w, h = ImGui.GetContentRegionAvail(ctx)
    header(w) maker(w) list(w, h)
    ImGui.End(ctx)
  end
  U.pop_style()
  -- Changes to the project wait until the window is drawn, because they make the list out of date.
  if S.later then local job = S.later S.later = nil job() S.force = true end
  if open then r.defer(loop) end
end

use_selection()
r.defer(loop)
