-- @description Sidechain Manager: connect, meter and repair sidechains on any plugin
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Choose a trigger track and a plugin. The Manager makes the send, sets up channels and
--   plugin pins, and switches the plugin to its sidechain where it can.

local r = reaper
local TITLE = "Sidechain Manager"
if not r.ImGui_GetBuiltinPath then
  r.MB(TITLE .. " needs ReaImGui 0.9 or newer.\n\nInstall it with ReaPack: Extensions > ReaPack > Browse packages > search \"ReaImGui\".", TITLE, 0)
  return
end
package.path = r.ImGui_GetBuiltinPath() .. "/?.lua;" .. package.path
local ImGui = require "imgui" "0.9"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local L = dofile(dir .. "Sidechain_lib.lua")
local ctx = ImGui.CreateContext(TITLE)

-- ------------------------------------------------------------------ look ---
-- Colours from the CurveSuite Dark REAPER theme (reaperthemes/palette.json).
local C = {
  workspace = 0x15171EFF, well = 0x191D25FF, panel = 0x1C2029FF, control = 0x252B36FF, raised = 0x303846FF,
  border = 0x394351FF, hairline = 0x232831FF, text = 0xDEE3EBFF, muted = 0xA5AFBFFF, dim = 0x778496FF,
  accent = 0x62E6CFFF, accent_dark = 0x254748FF, accent_hover = 0x2F5B5AFF, warning = 0xE8BD69FF, warning_dark = 0x51402BFF,
  error = 0xF16D83FF, mute = 0xF0855AFF, mute_dark = 0x4F2F22FF, blue = 0x6FAEF2FF,
}
local function alpha(colour, a) return (colour & 0xFFFFFF00) | math.floor(a * 255 + .5) end

-- Funnel Sans, or ImGui's own font where it isn't installed.
local function font(name, size) local f = ImGui.CreateFont(name, size) ImGui.Attach(ctx, f) return f end
local F = { body = font("Funnel Sans", 14), small = font("Funnel Sans", 12), bold = font("Funnel Sans SemiBold", 14), title = font("Funnel Sans SemiBold", 19) }

local COLOURS = {
  Text = C.text, TextDisabled = C.dim, WindowBg = C.workspace, ChildBg = 0, PopupBg = C.panel, Border = C.border,
  FrameBg = C.well, FrameBgHovered = C.control, FrameBgActive = C.control, TitleBg = C.workspace, TitleBgActive = C.panel, TitleBgCollapsed = C.workspace,
  Button = C.control, ButtonHovered = C.raised, ButtonActive = C.accent_dark, Header = C.accent_dark, HeaderHovered = C.raised, HeaderActive = C.accent_dark,
  ScrollbarBg = 0, ScrollbarGrab = C.border, ScrollbarGrabHovered = C.dim, ScrollbarGrabActive = C.accent,
  ResizeGrip = 0, ResizeGripHovered = alpha(C.accent, .5), ResizeGripActive = C.accent, TextSelectedBg = alpha(C.accent, .27),
}
local function push_style()
  for name, colour in pairs(COLOURS) do ImGui.PushStyleColor(ctx, ImGui["Col_" .. name], colour) end
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameRounding, 5)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_PopupRounding, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ScrollbarSize, 11)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 0, 0)
  ImGui.PushFont(ctx, F.body)
end
local function pop_style()
  ImGui.PopFont(ctx)
  ImGui.PopStyleVar(ctx, 4)
  local n = 0 for _ in pairs(COLOURS) do n = n + 1 end
  ImGui.PopStyleColor(ctx, n)
end

-- Drawing. Positions are inside the current window; draw() converts them to the screen.
local draw, ox, oy
local function begin_drawing() draw = ImGui.GetWindowDrawList(ctx) ox, oy = ImGui.GetCursorScreenPos(ctx) end
local function box(x, y, w, h, fill, line, rounding)
  if fill then ImGui.DrawList_AddRectFilled(draw, ox + x, oy + y, ox + x + w, oy + y + h, fill, rounding or 6) end
  if line then ImGui.DrawList_AddRect(draw, ox + x + .5, oy + y + .5, ox + x + w - .5, oy + y + h - .5, line, rounding or 6) end
end
local function measure(text, f) ImGui.PushFont(ctx, f) local w, h = ImGui.CalcTextSize(ctx, text) ImGui.PopFont(ctx) return w, h end
-- Cut to a width, with dots, without splitting a character.
local function fitted(text, f, width)
  if measure(text, f) <= width then return text end
  while #text > 0 and measure(text .. "...", f) > width do
    local last = utf8.len(text) and utf8.offset(text, -1) or #text
    text = text:sub(1, last - 1)
  end
  return text .. "..."
end
local function label(x, y, text, f, colour, width, align)
  if width then text = fitted(text, f, width) end
  local w = align and measure(text, f) or 0
  if align == "right" then x = x + width - w elseif align == "centre" then x = x + (width - w) / 2 end
  ImGui.PushFont(ctx, f) ImGui.DrawList_AddText(draw, ox + x, oy + y, colour, text) ImGui.PopFont(ctx)
end
local function tip(text) if text and ImGui.IsItemHovered(ctx, ImGui.HoveredFlags_DelayNormal) then
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 9, 7) ImGui.SetTooltip(ctx, text) ImGui.PopStyleVar(ctx) end end
local function area(id, x, y, w, h) ImGui.SetCursorScreenPos(ctx, ox + x, oy + y) return ImGui.InvisibleButton(ctx, id, w, h) end

-- kind: nil, "accent", "warning" or "mute"
local function button(id, x, y, w, h, text, kind, help, enabled)
  if enabled == false then ImGui.BeginDisabled(ctx) end
  local clicked = area(id, x, y, w, h)
  local hover = ImGui.IsItemHovered(ctx)
  tip(help)
  if enabled == false then ImGui.EndDisabled(ctx) end
  local fill, line, ink = hover and C.raised or C.control, C.border, C.text
  if kind == "accent" then fill, line, ink = hover and C.accent_hover or C.accent_dark, alpha(C.accent, .7), C.accent
  elseif kind == "warning" then fill, line, ink = C.warning_dark, alpha(C.warning, hover and 1 or .6), C.warning
  elseif kind == "mute" then fill, line, ink = C.mute_dark, C.mute, C.mute end
  if enabled == false then fill, line, ink = C.panel, C.hairline, C.dim end
  box(x, y, w, h, fill, line, 5)
  local f = h < 26 and F.small or F.body
  local _, th = measure(text, f)
  label(x + 4, y + (h - th) / 2, text, f, ink, w - 8, "centre")
  return clicked and enabled ~= false
end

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

local function matches(text, search)
  for word in search:lower():gmatch("%S+") do if not text:lower():find(word, 1, true) then return false end end
  return true
end
local function track_colour(track)
  local native = r.GetTrackColor(track)
  if native == 0 then return C.dim end
  local red, green, blue = r.ColorFromNative(native & 0xffffff)
  return (red << 24) | (green << 16) | (blue << 8) | 0xff
end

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
  local cx, cy = ox + x + w - 17, oy + y + 24
  ImGui.DrawList_AddLine(draw, cx - 4, cy - 2, cx, cy + 2, C.muted, 1.5) ImGui.DrawList_AddLine(draw, cx, cy + 2, cx + 4, cy - 2, C.muted, 1.5)
  if clicked then ImGui.OpenPopup(ctx, id) end
  ImGui.SetNextWindowPos(ctx, ox + x, oy + y + 50, ImGui.Cond_Appearing)
end

-- ------------------------------------------------------------------ rows ---

local LOW, HIGH = -48, 12 -- the level control's range in dB; the bottom is off

local function level_control(row, id, x, y, w)
  local volume = L.send_value(row, "D_VOL")
  local db = volume > 0 and 20 * math.log(volume, 10) or -150
  area("level" .. id, x, y, w, 24)
  if ImGui.IsItemHovered(ctx) or ImGui.IsItemActive(ctx) then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeEW) end
  if ImGui.IsItemHovered(ctx) and ImGui.IsMouseDoubleClicked(ctx, 0) then
    L.set_send(row, "D_VOL", 1) L.undo_point("trigger level") S.dragging = nil
  elseif ImGui.IsItemActivated(ctx) then S.dragging = { id = id, from = math.max(LOW, db), moved = false }
  elseif ImGui.IsItemActive(ctx) and S.dragging and S.dragging.id == id then
    local dx = ImGui.GetMouseDragDelta(ctx, 0, 0, 0, 2)
    if dx ~= 0 then
      local fine = ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and .2 or 1
      db = math.min(HIGH, math.max(LOW, S.dragging.from + dx * fine * (HIGH - LOW) / w))
      S.dragging.moved = true
      L.set_send(row, "D_VOL", db <= LOW and 0 or 10 ^ (db / 20))
    end
  end
  if ImGui.IsItemDeactivated(ctx) and S.dragging then if S.dragging.moved then L.undo_point("trigger level") end S.dragging = nil end
  tip("How loud the trigger is where it arrives. Drag, hold Shift for fine control, double-click for 0 dB.")
  local share = math.min(1, math.max(0, (db - LOW) / (HIGH - LOW)))
  box(x, y, w, 24, C.well, ImGui.IsItemHovered(ctx) and C.dim or C.border, 5)
  if share > 0 then box(x + 1, y + 1, (w - 2) * share, 22, C.accent_dark, nil, 4) end
  label(x + 4, y + 4, db <= LOW and "off" or math.abs(db) < .05 and "0.0 dB" or ("%+.1f dB"):format(db), F.small, C.text, w - 8, "centre")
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
  local ax, ay = ox + 24 + half, oy + y + 33
  local ink = muted and C.border or broken and C.warning or C.accent
  ImGui.DrawList_AddLine(draw, ax - 6, ay, ax + 12, ay, ink, 1.6)
  ImGui.DrawList_AddLine(draw, ax + 7, ay - 5, ax + 12, ay, ink, 1.6) ImGui.DrawList_AddLine(draw, ax + 7, ay + 5, ax + 12, ay, ink, 1.6)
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
  local cx, cy = ox + w - 26, oy + y + 33
  ImGui.DrawList_AddLine(draw, cx - 4, cy - 4, cx + 4, cy + 4, C.muted, 1.5) ImGui.DrawList_AddLine(draw, cx - 4, cy + 4, cx + 4, cy - 4, C.muted, 1.5)

  for i, problem in ipairs(row.problems) do
    local py = y + ROW + (i - 1) * 32 - 6
    ImGui.DrawList_AddCircleFilled(draw, ox + 27, oy + py + 13, 3.5, C.warning)
    label(38, py + 5, problem.text .. (problem.help and ". " .. problem.help or ""), F.body, C.warning, w - 130)
    if problem.fix and button("fix" .. i .. id, w - 74, py + 1, 62, 24, "Fix", "warning", "Repair this sidechain's routing") then S.later = function()
      local ok, why = L.fix(row)
      if ok then say("Fixed.") else say(why, true) end
    end end
  end
end

-- ---------------------------------------------------------------- window ---

local function header(w)
  box(0, 0, w, 58, C.panel, nil, 0.01)
  box(0, 57, w, 1, C.border, nil, 0.01)
  -- One signal pushing another down
  box(18, 12, 34, 34, C.accent_dark, alpha(C.accent, .5))
  for i, height in ipairs({ 14, 5, 9, 14 }) do box(20 + i * 6, 29 - height / 2, 3.5, height, i == 2 and C.warning or C.accent, nil, 1.7) end
  label(64, 9, "SIDECHAIN / MANAGER", F.title, C.text)
  local n, faults = #S.rows, 0
  for _, row in ipairs(S.rows) do if #row.problems > 0 then faults = faults + 1 end end
  label(64, 33, n == 0 and "No sidechains in this project" or ("%d sidechain%s"):format(n, n == 1 and "" or "s") .. (faults > 0 and (", %d to look at"):format(faults) or ""), F.small, faults > 0 and C.warning or C.muted)
  if n > 0 then
    ImGui.SetCursorScreenPos(ctx, ox + w - 238, oy + 13)
    ImGui.SetNextItemWidth(ctx, 220)
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_FramePadding, 10, 8) ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameBorderSize, 1)
    _, S.find = ImGui.InputTextWithHint(ctx, "##find", "Find a track or plugin", S.find)
    ImGui.PopStyleVar(ctx, 2)
  end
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
  local ax, ay = ox + 32 + half + 9, oy + y + 23
  ImGui.DrawList_AddLine(draw, ax, ay, ax + 16, ay, C.accent, 1.6) ImGui.DrawList_AddLine(draw, ax + 11, ay - 5, ax + 16, ay, C.accent, 1.6) ImGui.DrawList_AddLine(draw, ax + 11, ay + 5, ax + 16, ay, C.accent, 1.6)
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
  ImGui.SetCursorScreenPos(ctx, ox + 18, oy + 192)
  if ImGui.BeginChild(ctx, "list", w - 22, h - 198) then
    local keep_draw, keep_x, keep_y = draw, ox, oy
    begin_drawing()
    local y = 0
    for _, row in ipairs(shown) do draw_row(row, y, w - 36) y = y + row_height(row) + GAP end
    ImGui.SetCursorScreenPos(ctx, ox, oy) ImGui.Dummy(ctx, 10, total)
    draw, ox, oy = keep_draw, keep_x, keep_y
    ImGui.EndChild(ctx)
  end
end

local function loop()
  rescan()
  push_style()
  ImGui.SetNextWindowSize(ctx, 1000, 620, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 820, 360, 4000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    begin_drawing()
    local w, h = ImGui.GetContentRegionAvail(ctx)
    header(w) maker(w) list(w, h)
    ImGui.End(ctx)
  end
  pop_style()
  -- Changes to the project wait until the window is drawn, because they make the list out of date.
  if S.later then local job = S.later S.later = nil job() S.force = true end
  if open then r.defer(loop) end
end

use_selection()
r.defer(loop)
