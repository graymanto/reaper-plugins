-- @description Modulation Inspector: see, switch, edit and remove everything that moves a parameter
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   Lists every parameter in the project driven by an LFO, audio, a link, MIDI or CurveShaper.

local r = reaper
local TITLE = "Modulation Inspector"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local L = dofile(dir .. "Modulation_lib.lua")
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip = U.alpha, U.box, U.label, U.button, U.area, U.tip

local S = { rows = {}, change = -1, scanned = 0, pause = 0, find = "", kind = "all", open = {}, project = r.EnumProjects(-1) }

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end
local function later(job) S.later = job end

local function rescan()
  local project, change, now = r.EnumProjects(-1), r.GetProjectStateChangeCount(0), r.time_precise()
  if project ~= S.project then S.project, S.open, S.force = project, {}, true end
  -- Moving any control changes the project, so a big one is read less often.
  if S.force or (change ~= S.change and now - S.scanned > S.pause) or now - S.scanned > 2 + S.pause then
    S.rows, S.change, S.force = L.scan(), change, false
    S.scanned = r.time_precise()
    S.pause = math.min(2, (S.scanned - now) * 10)
  end
end

-- ------------------------------------------------------------- settings ---

local ROW, GAP, LINE = 60, 8, 34

-- What can be set in the window: { field, name, low, high, default, text, curve }. The rest is in REAPER's own window.
local function percent(v) return L.trim(v * 100, 0) .. "%" end
local function ms(v) return L.trim(v, 0) .. " ms" end
local function db(v) return L.trim(v, 1) .. " dB" end
local SETTINGS = {
  lfo = { { "strength", "Strength", 0, 1, 1, percent }, { "speed", "Speed", nil, nil, 1 }, { "phase", "Phase", 0, 1, 0, function(v) return L.trim(v * 360, 0) .. "°" end } },
  acs = { { "strength", "Strength", 0, 1, 1, percent }, { "attack", "Attack", 0, 1000, 300, ms, 2 }, { "release", "Release", 0, 1000, 300, ms, 2 }, { "dblo", "From", -60, 11, -24, db }, { "dbhi", "To", -59, 12, 0, db } },
  plink = { { "scale", "Scale", -1, 1, 1, percent }, { "offset", "Offset", -1, 1, 0, percent } },
}
local PART_NAMES = { lfo = "LFO", acs = "Audio", plink = "Link" }
local DIRECTIONS = { [-1] = "Down", [0] = "Both ways", [1] = "Up" }

local function sections(row)
  local list = {}
  if not row.curve then for _, part in ipairs(L.PARTS) do if row[part] then list[#list + 1] = part end end end
  return list
end
local function row_height(row)
  return ROW + #row.problems * 28 + (S.open[row.id] and not row.curve and (#sections(row) + 1) * LINE + 10 or 0)
end

local function setting(row, part, s, x, y, w)
  local field, name, low, high, default, text, curve = table.unpack(s, 1, 7)
  local value = row[part][field]
  local shown = text and text(value) or ""
  if field == "speed" then
    shown = L.speed_text(row.lfo)
    if row.lfo.temposync ~= 0 then low, high, default = 1 / 32, 32, 1 else low, high, default = 0.01, 20, 1 end
  end
  local logarithmic = field == "speed"
  local function share(v)
    if logarithmic then return math.log(math.max(low, v) / low) / math.log(high / low) end
    return math.max(0, math.min(1, (v - low) / (high - low))) ^ (1 / (curve or 1))
  end
  label(x, y + 4, name, F.small, C.dim)
  local nw = U.measure(name, F.small) + 8
  local new, finished = U.slider(part .. field .. row.id, x + nw, y, w - nw, share(value), shown, share(default), "Drag, hold Shift for fine control, double-click to reset.")
  if new then
    local v = logarithmic and low * (high / low) ^ new or low + (high - low) * new ^ (curve or 1)
    if logarithmic and row.lfo.temposync ~= 0 then v = 2 ^ (math.floor(math.log(v, 2) + .5)) end -- whole divisions
    if field == "dblo" then v = math.min(v, row.acs.dbhi - 1) elseif field == "dbhi" then v = math.max(v, row.acs.dblo + 1) end
    L.set(row, part, field, v)
  end
  if finished then L.undo_point(PART_NAMES[part] .. " " .. name:lower()) end
end

local function choice(row, part, field, value, text, x, y, w, help)
  if button(part .. field .. row.id, x, y, w, 24, text, nil, help) then
    L.set(row, part, field, value) L.undo_point(PART_NAMES[part] .. " " .. field)
  end
end

local function draw_settings(row, y, w)
  local x0, x1 = 100, w - 48
  label(24, y + 4, "Baseline", F.bold, C.muted)
  local low, high = L.limits(row)
  local new, finished = U.slider("baseline" .. row.id, x0, y, 180, (row.baseline - low) / (high - low), L.baseline_text(row), nil, "Where the parameter rests. The modulation is added to it.")
  if new then L.set(row, "mod", "baseline", low + (high - low) * new) end
  if finished then L.undo_point("baseline") end
  if button("native" .. row.id, x0 + 190, y, 130, 24, "REAPER's window", nil, row.kept and "Turn it on to use REAPER's window" or "Open REAPER's own modulation window for every setting, such as the audio curve and MIDI message.", not row.kept) then L.open_native(row) end
  if row.plink and row.plink.source and button("source" .. row.id, x0 + 330, y, 130, 24, "Open source", nil, "Open " .. row.plink.source.name) then L.open_source(row) end
  y = y + LINE

  for _, part in ipairs(sections(row)) do
    local values = row[part]
    local midi = part == "plink" and row.plink.midi
    label(24, y + 4, midi and "MIDI" or PART_NAMES[part], F.bold, C.muted)
    local x = x0
    if part == "lfo" then
      choice(row, part, "shape", (values.shape + 1) % 6, L.SHAPES[math.floor(values.shape)] or "?", x, y, 78, "Shape. Click for the next one.")
      choice(row, part, "temposync", values.temposync ~= 0 and 0 or 1, values.temposync ~= 0 and "Tempo" or "Free", x + 84, y, 56, "Follow the project's tempo, or run at a speed in Hz")
      x = x + 146
    end
    if part ~= "plink" then
      choice(row, part, "dir", values.dir >= 1 and -1 or values.dir + 1, DIRECTIONS[math.floor(values.dir)] or "?", x, y, 72, "Move up from the baseline, down from it, or both ways")
      x = x + 84
    end
    local each = math.min(210, (x1 - x) / #SETTINGS[part])
    for i, s in ipairs(SETTINGS[part]) do setting(row, part, s, x + (i - 1) * each, y, each - 12) end
    if #sections(row) > 1 then
      if button("part" .. part .. row.id, w - 40, y, 28, 24, "", nil, "Remove only this") then later(function()
        local ok, why = L.remove(row, part)
        if not ok then say(why, true) end
      end) end
      U.cross(w - 26, y + 12, C.muted)
    end
    y = y + LINE
  end
end

-- ------------------------------------------------------------------ rows ---

local function switch(id, x, y, on, help)
  local clicked = area(id, x, y, 32, 18)
  local hover = ImGui.IsItemHovered(ctx)
  tip(help)
  box(x, y, 32, 18, on and C.accent_dark or C.well, on and alpha(C.accent, hover and 1 or .7) or hover and C.dim or C.border, 9)
  U.dot(on and x + 23 or x + 9, y + 9, 5.5, on and C.accent or C.dim)
  return clicked
end

local function link_text(id, x, y, w, title, detail, strong, action, help)
  local hover = false
  if action then
    if area(id, x - 4, y + 6, w, 46) then action() end
    hover = ImGui.IsItemHovered(ctx)
    if hover then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_Hand) end
    tip(help)
  end
  label(x, y + 11, title, F.bold, hover and C.accent or strong and C.text or C.dim, w - 10)
  label(x, y + 32, detail, F.small, C.dim, w - 10)
end

local function draw_row(row, y, w)
  local id, h = row.id, row_height(row)
  local broken, opened = #row.problems > 0, S.open[row.id]
  local on = row.enabled
  if row.curve then on = not row.curve.bypassed end
  box(0, y, w, h, C.panel, broken and alpha(C.warning, .45) or C.border)

  if switch("on" .. id, 14, y + 21, on, row.curve and "Bypass this CurveShaper" or on and "Turn this modulation off. Its settings are kept, and the parameter goes back to its baseline." or "Turn this modulation on") then
    later(function() L.set_enabled(row, not on) end)
  end

  local half = (w - 60 - 330) / 2
  local title, detail = L.describe(row)
  local source = row.curve or row.plink and row.plink.source
  link_text("from" .. id, 62, y, half - 20, title, detail, on, source and function() L.open_source(row) end, "Open the plugin this comes from")
  U.arrow(62 + half - 14, y + 30, not on and C.border or broken and C.warning or C.accent)
  local tx = 62 + half + 20
  box(tx, y + 12, 3, 36, row.o and L.valid(row.o) and row.o.track ~= r.GetMasterTrack(0) and U.track_colour(row.o.track) or C.dim, nil, 1.5)
  link_text("to" .. id, tx + 12, y, half - 12, row.param_name, row.fx_name .. "  -  " .. row.place, on, row.o and function() L.open_target(row) end, "Open " .. row.fx_name)

  -- The parameter as it moves, with a mark at its baseline
  local value, text = L.value(row)
  if value then
    local x, bar = w - 256, 150
    label(x, y + 14, text ~= "" and text or percent(value), F.small, C.muted, bar)
    box(x, y + 35, bar, 5, C.control, nil, 2.5)
    if value > .005 then box(x, y + 35, math.max(5, bar * math.min(1, value)), 5, on and C.accent or C.dim, nil, 2.5) end
    if not row.curve then
      local low, high = L.limits(row)
      box(x + math.min(1, math.max(0, (row.baseline - low) / (high - low))) * (bar - 2), y + 31, 2, 13, C.warning, nil, 1)
    end
  end

  if not row.curve then
    if button("more" .. id, w - 78, y + 18, 28, 24, "", nil, opened and "Hide settings" or "Show settings") then S.open[id] = not opened or nil end
    U.chevron(w - 64, y + 30, C.muted, opened)
  end
  local can, why = L.can_remove(row)
  if button("remove" .. id, w - 40, y + 18, 28, 24, "", nil, can and "Remove this modulation" or nil, can) then later(function()
    local ok, reason = L.remove(row)
    if ok then say("Removed. Undo brings it back.") else say(reason, true) end
  end) end
  if not can then area("why" .. id, w - 40, y + 18, 28, 24) tip(why) end
  U.cross(w - 26, y + 30, can and C.muted or C.border)

  local py = y + ROW - 6
  for _, problem in ipairs(row.problems) do
    U.dot(66, py + 9, 3.5, C.warning) label(77, py + 1, problem, F.body, C.warning, w - 100)
    py = py + 28
  end
  if opened and not row.curve then draw_settings(row, y + h - (#sections(row) + 1) * LINE - 6, w) end
end

-- ---------------------------------------------------------------- window ---

local KINDS = { { "all", "All" }, { "lfo", "LFO" }, { "acs", "Audio" }, { "link", "Links" }, { "midi", "MIDI" }, { "problem", "To look at" } }

local function toolbar(w)
  local count = {}
  for _, k in ipairs(KINDS) do count[k[1]] = 0 end
  for _, row in ipairs(S.rows) do for _, k in ipairs(KINDS) do if L.is(row, k[1]) then count[k[1]] = count[k[1]] + 1 end end end
  if S.kind ~= "all" and count[S.kind] == 0 then S.kind = "all" end
  local n, faults = count.all, count.problem
  U.header(w, "MODULATION / INSPECTOR", (n == 0 and "Nothing is modulated in this project" or ("%d modulated parameter%s"):format(n, n == 1 and "" or "s")) .. (faults > 0 and (", %d to look at"):format(faults) or ""), faults > 0, { 7, 13, 19, 11 })
  if n > 0 then S.find = U.search("##find", w - 238, 13, 220, "Find a parameter or track", S.find) end

  local x = 18
  for _, k in ipairs(KINDS) do
    if k[1] == "all" or count[k[1]] > 0 then
      local text = k[2] .. "  " .. count[k[1]]
      local bw = U.measure(text, F.small) + 24
      if button("kind" .. k[1], x, 72, bw, 24, text, S.kind == k[1] and "accent" or k[1] == "problem" and "warning" or nil) then S.kind = k[1] end
      x = x + bw + 6
    end
  end
  if S.message then
    label(x + 10, 77, S.message, F.small, S.problem and C.warning or C.accent, w - x - 220)
    if r.time_precise() - S.said > 8 then S.message = nil end
  end
  if button("add", w - 188, 72, 170, 24, "Modulate last touched", nil, "Move a control in any plugin, then click this to open REAPER's modulation window for it.") then
    local touched = L.last_touched()
    if touched then L.open_native(touched) say(touched.name) else say("Move a control in a plugin first.", true) end
  end
end

local function list(w, h)
  local shown, total = {}, 0
  for _, row in ipairs(S.rows) do
    if (not row.o or L.valid(row.o)) and (not row.curve or L.valid(row.curve.o)) and L.is(row, S.kind) then
      local title, detail = L.describe(row)
      if #S.rows == 0 or U.matches(table.concat({ title, detail, row.param_name, row.fx_name, row.place }, " "), S.find) then shown[#shown + 1] = row total = total + row_height(row) + GAP end
    end
  end
  if #shown == 0 then
    local middle = 104 + (h - 104) / 2
    label(0, middle - 24, #S.rows > 0 and "Nothing matches" or "Nothing is modulated yet", F.title, C.muted, w, "centre")
    if #S.rows == 0 then label(0, middle + 4, "LFOs, audio control, parameter links, MIDI links and CurveShaper targets appear here.", F.body, C.dim, w, "centre") end
    return
  end
  U.child("list", 18, 108, w - 22, h - 114, function()
    local y, top, view = 0, ImGui.GetScrollY(ctx), h - 114
    for _, row in ipairs(shown) do
      local height = row_height(row)
      if y + height >= top and y <= top + view then draw_row(row, y, w - 36) end -- only what can be seen
      y = y + height + GAP
    end
    return total
  end)
end

local function loop()
  rescan()
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1000, 620, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 860, 320, 4000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    local w, h = ImGui.GetContentRegionAvail(ctx)
    toolbar(w) list(w, h)
    ImGui.End(ctx)
  end
  U.pop_style()
  -- Changes to the project wait until the window is drawn, because they make the list out of date.
  if S.later then local job = S.later S.later = nil job() S.force = true end
  if open then r.defer(loop) end
end

r.defer(loop)
