-- @noindex
-- The look shared by the suite's ReaImGui windows: colours, fonts and drawn controls.
-- Load with: local U = dofile(script_dir .. "Suite_ui.lua")("Window title")
-- Returns nil if the window was open and now closes, or, after telling the user, if ReaImGui isn't installed.

local r = reaper

-- Colours from the CurveSuite Dark REAPER theme (reaperthemes/palette.json).
local C = {
  workspace = 0x15171EFF, well = 0x191D25FF, panel = 0x1C2029FF, control = 0x252B36FF, raised = 0x303846FF,
  border = 0x394351FF, hairline = 0x232831FF, text = 0xDEE3EBFF, muted = 0xA5AFBFFF, dim = 0x778496FF,
  accent = 0x62E6CFFF, accent_dark = 0x254748FF, accent_hover = 0x2F5B5AFF, warning = 0xE8BD69FF, warning_dark = 0x51402BFF,
  error = 0xF16D83FF, mute = 0xF0855AFF, mute_dark = 0x4F2F22FF, blue = 0x6FAEF2FF,
}
local COLOURS = {
  Text = C.text, TextDisabled = C.dim, WindowBg = C.workspace, ChildBg = 0, PopupBg = C.panel, Border = C.border,
  FrameBg = C.well, FrameBgHovered = C.control, FrameBgActive = C.control, TitleBg = C.workspace, TitleBgActive = C.panel, TitleBgCollapsed = C.workspace,
  Button = C.control, ButtonHovered = C.raised, ButtonActive = C.accent_dark, Header = C.accent_dark, HeaderHovered = C.raised, HeaderActive = C.accent_dark,
  ScrollbarBg = 0, ScrollbarGrab = C.border, ScrollbarGrabHovered = C.dim, ScrollbarGrabActive = C.accent,
  ResizeGrip = 0, ResizeGripHovered = C.accent, ResizeGripActive = C.accent, TextSelectedBg = C.accent, CheckMark = C.accent,
}

return function(title)
  if not r.ImGui_GetBuiltinPath then
    r.MB(title .. " needs ReaImGui 0.9 or newer.\n\nInstall it with ReaPack: Extensions > ReaPack > Browse packages > search \"ReaImGui\".", title, 0)
    return nil
  end
  if not dofile(debug.getinfo(1, "S").source:match("^@?(.*[/\\])") .. "Toggle_lib.lua")(title) then return nil end
  package.path = r.ImGui_GetBuiltinPath() .. "/?.lua;" .. package.path
  local ImGui = require "imgui" "0.9" -- here Mod_Shortcut is Cmd on a Mac and Ctrl elsewhere. Mod_Ctrl is the Ctrl key itself, also on a Mac.
  local ctx = ImGui.CreateContext(title)
  local U = { ImGui = ImGui, ctx = ctx, C = C }

  function U.alpha(colour, a) return (colour & 0xFFFFFF00) | math.floor(a * 255 + .5) end
  local alpha = U.alpha

  -- Funnel Sans, or ImGui's own font where it isn't installed.
  local function font(name, size) local f = ImGui.CreateFont(name, size) ImGui.Attach(ctx, f) return f end
  local F = { body = font("Funnel Sans", 14), small = font("Funnel Sans", 12), bold = font("Funnel Sans SemiBold", 14), title = font("Funnel Sans SemiBold", 19) }
  U.F, U.font = F, font -- a window that needs other sizes makes them before its first frame

  local overrides = { ResizeGripHovered = alpha(C.accent, .5), TextSelectedBg = alpha(C.accent, .27) }
  function U.push_style()
    for name, colour in pairs(COLOURS) do ImGui.PushStyleColor(ctx, ImGui["Col_" .. name], overrides[name] or colour) end
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameRounding, 5)
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_PopupRounding, 8)
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_ScrollbarSize, 11)
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 0, 0)
    ImGui.PushFont(ctx, F.body)
  end
  function U.pop_style()
    ImGui.PopFont(ctx)
    ImGui.PopStyleVar(ctx, 4)
    local n = 0 for _ in pairs(COLOURS) do n = n + 1 end
    ImGui.PopStyleColor(ctx, n)
  end

  -- Drawing. Positions count from the start of the current window or child.
  local draw, ox, oy
  function U.begin_drawing() draw = ImGui.GetWindowDrawList(ctx) ox, oy = ImGui.GetCursorScreenPos(ctx) end
  function U.screen(x, y) return ox + x, oy + y end
  -- Runs a function that draws into a child window, then carries on in this one.
  function U.child(id, x, y, w, h, contents)
    ImGui.SetCursorScreenPos(ctx, ox + x, oy + y)
    if ImGui.BeginChild(ctx, id, w, h) then
      local keep_draw, keep_x, keep_y = draw, ox, oy
      U.begin_drawing()
      local total = contents()
      ImGui.SetCursorScreenPos(ctx, ox, oy) ImGui.Dummy(ctx, 10, total)
      draw, ox, oy = keep_draw, keep_x, keep_y
      ImGui.EndChild(ctx)
    end
  end
  -- Draws inside a child window that is already open. contents returns the width and height it filled.
  function U.nested(contents)
    local keep_draw, keep_x, keep_y = draw, ox, oy
    U.begin_drawing()
    local w, h = contents()
    ImGui.SetCursorScreenPos(ctx, ox, oy) ImGui.Dummy(ctx, w, h)
    draw, ox, oy = keep_draw, keep_x, keep_y
  end
  function U.box(x, y, w, h, fill, line, rounding)
    if fill then ImGui.DrawList_AddRectFilled(draw, ox + x, oy + y, ox + x + w, oy + y + h, fill, rounding or 6) end
    if line then ImGui.DrawList_AddRect(draw, ox + x + .5, oy + y + .5, ox + x + w - .5, oy + y + h - .5, line, rounding or 6) end
  end
  function U.line(x1, y1, x2, y2, colour, thickness) ImGui.DrawList_AddLine(draw, ox + x1, oy + y1, ox + x2, oy + y2, colour, thickness or 1.5) end
  function U.arc(x, y, radius, from, to, colour, thickness)
    ImGui.DrawList_PathClear(draw) ImGui.DrawList_PathArcTo(draw, ox + x, oy + y, radius, from, to) ImGui.DrawList_PathStroke(draw, colour, 0, thickness or 1.5)
  end
  function U.dot(x, y, radius, colour) ImGui.DrawList_AddCircleFilled(draw, ox + x, oy + y, radius, colour) end
  function U.arrow(x, y, colour) U.line(x, y, x + 18, y, colour, 1.6) U.line(x + 13, y - 5, x + 18, y, colour, 1.6) U.line(x + 13, y + 5, x + 18, y, colour, 1.6) end
  function U.cross(x, y, colour) U.line(x - 4, y - 4, x + 4, y + 4, colour) U.line(x - 4, y + 4, x + 4, y - 4, colour) end
  function U.chevron(x, y, colour, up) local d = up and -2 or 2 U.line(x - 4, y - d, x, y + d, colour) U.line(x, y + d, x + 4, y - d, colour) end

  function U.measure(text, f) ImGui.PushFont(ctx, f) local w, h = ImGui.CalcTextSize(ctx, text) ImGui.PopFont(ctx) return w, h end
  -- Cut to a width, with dots, without splitting a character.
  function U.fitted(text, f, width)
    if U.measure(text, f) <= width then return text end
    while #text > 0 and U.measure(text .. "...", f) > width do
      local last = utf8.len(text) and utf8.offset(text, -1) or #text
      text = text:sub(1, last - 1)
    end
    return text .. "..."
  end
  function U.label(x, y, text, f, colour, width, align)
    if width then text = U.fitted(text, f, width) end
    local w = align and U.measure(text, f) or 0
    if align == "right" then x = x + width - w elseif align == "centre" then x = x + (width - w) / 2 end
    ImGui.PushFont(ctx, f) ImGui.DrawList_AddText(draw, ox + x, oy + y, colour, text) ImGui.PopFont(ctx)
  end
  function U.tip(text)
    if text and ImGui.IsItemHovered(ctx, ImGui.HoveredFlags_DelayNormal) then
      ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 9, 7) ImGui.SetTooltip(ctx, text) ImGui.PopStyleVar(ctx)
    end
  end
  function U.area(id, x, y, w, h) ImGui.SetCursorScreenPos(ctx, ox + x, oy + y) return ImGui.InvisibleButton(ctx, id, w, h) end

  -- kind: nil, "accent", "warning" or "mute"
  function U.button(id, x, y, w, h, text, kind, help, enabled)
    if enabled == false then ImGui.BeginDisabled(ctx) end
    local clicked = U.area(id, x, y, w, h)
    local hover = ImGui.IsItemHovered(ctx)
    U.tip(help)
    if enabled == false then ImGui.EndDisabled(ctx) end
    local fill, line, ink = hover and C.raised or C.control, C.border, C.text
    if kind == "accent" then fill, line, ink = hover and C.accent_hover or C.accent_dark, alpha(C.accent, .7), C.accent
    elseif kind == "warning" then fill, line, ink = C.warning_dark, alpha(C.warning, hover and 1 or .6), C.warning
    elseif kind == "mute" then fill, line, ink = C.mute_dark, C.mute, C.mute end
    if enabled == false then fill, line, ink = C.panel, C.hairline, C.dim end
    U.box(x, y, w, h, fill, line, 5)
    local f = h < 26 and F.small or F.body
    local _, th = U.measure(text, f)
    U.label(x + 4, y + (h - th) / 2, text, f, ink, w - 8, "centre")
    return clicked and enabled ~= false
  end

  -- A horizontal value control. share and default are from 0 to 1.
  -- Returns a new share while it is dragged or reset, and true once a change is finished.
  local dragging
  function U.slider(id, x, y, w, share, text, default, help)
    U.area(id, x, y, w, 24)
    local hover, new, finished = ImGui.IsItemHovered(ctx), nil, false
    if hover or ImGui.IsItemActive(ctx) then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeEW) end
    if hover and default and ImGui.IsMouseDoubleClicked(ctx, 0) then new, finished, dragging = default, true, nil
    elseif ImGui.IsItemActivated(ctx) then dragging = { id = id, from = share, moved = false }
    elseif ImGui.IsItemActive(ctx) and dragging and dragging.id == id then
      local dx = ImGui.GetMouseDragDelta(ctx, 0, 0, 0, 2)
      if dx ~= 0 then
        new = math.min(1, math.max(0, dragging.from + dx * (ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and .2 or 1) / w))
        dragging.moved = true
      end
    end
    if ImGui.IsItemDeactivated(ctx) and dragging and dragging.id == id then finished, dragging = dragging.moved, nil end
    U.tip(help)
    U.box(x, y, w, 24, C.well, hover and C.dim or C.border, 5)
    local shown = math.min(1, math.max(0, new or share))
    if shown > 0 then U.box(x + 1, y + 1, (w - 2) * shown, 22, C.accent_dark, nil, 4) end
    U.label(x + 4, y + 4, text, F.small, C.text, w - 8, "centre")
    return new, finished
  end

  -- The bar across the top of a window. bars: heights for the icon, the second one in amber.
  function U.header(w, name, note, warning, bars)
    U.box(0, 0, w, 58, C.panel, nil, 0.01)
    U.box(0, 57, w, 1, C.border, nil, 0.01)
    U.box(18, 12, 34, 34, C.accent_dark, alpha(C.accent, .5))
    for i, height in ipairs(bars) do U.box(20 + i * 6, 29 - height / 2, 3.5, height, i == 2 and C.warning or C.accent, nil, 1.7) end
    U.label(64, 9, name, F.title, C.text)
    U.label(64, 33, note, F.small, warning and C.warning or C.muted)
  end
  -- A field to search with, and a cross to empty it. Returns the text, and true when the cross was clicked.
  function U.search(id, x, y, w, hint, text, focus)
    -- The cross comes first, because the first of two things in one place gets the click.
    local shown, cleared, over = text ~= "", false, false
    if shown then
      cleared = U.area(id .. "clear", x + w - 30, y + 2, 28, 26)
      over = ImGui.IsItemHovered(ctx)
      U.tip("Clear")
      if cleared then text = "" end
    end
    if focus then ImGui.SetKeyboardFocusHere(ctx) end
    ImGui.SetCursorScreenPos(ctx, ox + x, oy + y)
    ImGui.SetNextItemWidth(ctx, w)
    ImGui.PushStyleVar(ctx, ImGui.StyleVar_FramePadding, 10, 8) ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameBorderSize, 1)
    local _, new = ImGui.InputTextWithHint(ctx, id, hint, text)
    ImGui.PopStyleVar(ctx, 2)
    if cleared then return "", true end
    if shown then
      if over then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) end
      U.box(x + w - 28, y + 3, 26, 24, over and C.raised or C.well, nil, 4)
      U.cross(x + w - 15, y + 15, over and C.text or C.muted)
    end
    return new, false
  end
  -- Is the mouse over the row that was just made? Also while something on top of the row, such as its star, is held down.
  function U.row_hovered(dragging)
    return ImGui.IsItemHovered(ctx, ImGui.HoveredFlags_AllowWhenOverlappedByItem | (dragging and 0 or ImGui.HoveredFlags_AllowWhenBlockedByActiveItem))
  end

  -- Does the text hold every word of the search?
  function U.matches(text, search)
    for word in search:lower():gmatch("%S+") do if not text:lower():find(word, 1, true) then return false end end
    return true
  end
  -- Runs another window of the suite, or closes it if it is open. False if it isn't there.
  function U.open_script(path)
    local command = r.file_exists(path) and r.AddRemoveReaScript(true, 0, path, true) or 0
    if command > 0 then r.Main_OnCommand(command, 0) end
    return command > 0
  end
  function U.track_colour(track)
    local native = r.GetTrackColor(track)
    if native == 0 then return C.dim end
    local red, green, blue = r.ColorFromNative(native & 0xffffff)
    return (red << 24) | (green << 16) | (blue << 8) | 0xff
  end
  return U
end
