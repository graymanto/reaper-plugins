-- @description Capture MIDI
-- @version 0.1
-- @author Grayman
-- @about
--   Gets back what you just played, even though nothing was recording, and works out its tempo and loop.
--   Needs REAPER 7 and ReaImGui 0.9 or newer.
-- @provides
--   Capture_lib.lua
--   Suite_ui.lua
--   [main] Capture_MIDI_Quick.lua

local r = reaper
local TITLE = "Capture MIDI"
local dir = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
local L = dofile(dir .. "Capture_lib.lua")
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
r.set_action_options(1 | 4) -- running it again closes it, and the action shows as on
r.atexit(function() r.set_action_options(8) end)
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, label, box, button = U.alpha, U.label, U.box, U.button

-- S.phrases, S.at: what was played. S.found: how it was understood. S.how: what happens to the tempo.
local S = { phrases = {}, at = 0, tighten = 0, seen = r.MIDI_GetRecentInputEvent(0), quiet = 0 }

local function phrase() return S.phrases[S.at] end
local function work_out(beat)
  local p = phrase()
  S.found, S.project = nil, L.project()
  if not p then return end
  S.how = p.along and "along" or S.chosen or (S.project.empty and "set" or "fit")
  S.found = L.work_out(p, S.how, S.project.bar, S.project.tempo, beat)
  S.few = not S.found
  if S.few then S.how = "played" S.found = L.work_out(p, "played", S.project.bar, S.project.tempo) end
end
local function look()
  S.phrases, S.note = L.collect()
  S.at, S.done, S.more = #S.phrases, nil, nil
  work_out()
end

local function choose_phrase(by) S.at, S.done = math.max(1, math.min(#S.phrases, S.at + by)), nil work_out() end
local function change_length(by)
  local loop, list, at = S.found.loop, L.LOOPS, nil
  for i, n in ipairs(list) do if n >= loop.bars then at = i break end end
  at = at or #list
  loop.bars = by < 0 and list[at] > loop.bars and list[math.max(1, at - 1)] or list[math.max(1, math.min(#list, at + by))]
  S.done = nil
end

-- One line of small buttons round a value: less, more.
local function stepper(id, x, y, w, name, value, less, more, help, can_less, can_more)
  label(x, y, name, F.small, C.muted)
  if button(id .. "<", x, y + 18, 26, 26, "<", nil, nil, can_less) then less() end
  box(x + 30, y + 18, w - 60, 26, C.well, C.border, 5)
  label(x + 34, y + 23, value, F.bold, C.text, w - 68, "centre")
  if button(id .. ">", x + w - 26, y + 18, 26, 26, ">", nil, nil, can_more) then more() end
  U.area(id .. "tip", x + 30, y + 18, w - 60, 26) U.tip(help)
end

-- The notes, with the loop lit up. Click a bar to start the loop there.
local function picture(x, y, w, h)
  local p, f = phrase(), S.found
  box(x, y, w, h, C.well, C.border, 6)
  if not f then
    label(x, y + h / 2 - 22, S.note or "Nothing has been played yet", F.title, C.muted, w, "centre")
    label(x, y + h / 2 + 8, "Play something on a MIDI keyboard. It appears here when you stop.", F.body, C.dim, w, "centre")
    return
  end
  local function beat(at) return (at - f.zero) / f.beat end
  local first, last, low, high = 0, (f.loop.from + f.loop.bars) * f.bar, 127, 0
  for _, n in ipairs(p) do first, last = math.min(first, beat(n.at)), math.max(last, beat(n.at)) low, high = math.min(low, n.pitch), math.max(high, n.pitch) end
  first, last = math.floor(first / f.bar + .03) * f.bar, math.ceil(last / f.bar - .001) * f.bar
  if high - low < 12 then local mid = (high + low) // 2 low, high = mid - 6, mid + 6 end
  local left, top, wide, tall = x + 8, y + 26, w - 16, h - 36
  local function at_x(b) return left + (b - first) / (last - first) * wide end
  local from, to = f.loop.from * f.bar, (f.loop.from + f.loop.bars) * f.bar
  local loop_x, loop_w = at_x(from), at_x(math.min(to, last)) - at_x(from)
  box(loop_x, y + 1, loop_w, h - 2, alpha(C.accent, .07), nil, 4)
  box(loop_x, y + 1, loop_w, 3, C.accent, nil, 1.5)
  local bars = math.floor((last - first) / f.bar + .5)
  local every = 1 while bars / every > 24 do every = every * 2 end
  for b = 0, bars do
    local bx = at_x(first + b * f.bar)
    if b % every == 0 then
      U.line(bx, y + 20, bx, y + h - 6, C.border, 1)
      local number = math.floor(first / f.bar + .5) + b
      if b < bars then label(bx + 5, y + 7, number < 0 and "before" or tostring(number + 1), F.small, C.dim) end
    end
    if b < bars and wide / bars > 60 then for k = 1, math.ceil(f.bar) - 1 do local kx = at_x(first + b * f.bar + k) U.line(kx, top, kx, y + h - 6, C.hairline, 1) end end
  end
  local row = tall / (high - low + 1)
  for _, n in ipairs(p) do
    local b = beat(n.at)
    if S.tighten > 0 then b = b + (math.floor(b * f.split + .5) / f.split - b) * S.tighten end
    local inside = b >= from - .12 and b < to - .12
    local nx, nw = at_x(b), math.max(2.5, (n.off - n.at) / f.beat / (last - first) * wide - 1)
    if nx < x + w - 8 then box(nx, top + (high - n.pitch) * row, math.min(nw, x + w - 6 - nx), math.max(2.5, math.min(12, row - 1)), alpha(inside and C.accent or C.dim, inside and .45 + n.velocity / 127 * .55 or .5), nil, 2) end
  end
  U.area("picture", x, y, w, h)
  if ImGui.IsItemHovered(ctx) then
    local mouse = ImGui.GetMousePos(ctx) - U.screen(0, 0)
    local bar = math.floor((first + (mouse - left) / wide * (last - first)) / f.bar)
    if bar >= 0 and bar * f.bar < last then
      box(at_x(bar * f.bar), y + 1, f.bar / (last - first) * wide, h - 2, alpha(C.text, .04), nil, 4)
      if ImGui.IsMouseClicked(ctx, 0) then f.loop.from, S.done = bar, nil end
    end
    U.tip("Click a bar to start the loop there")
  end
end

local function insert()
  local item, problem = L.insert(phrase(), S.found, S.how, S.tighten)
  S.done = item and "Added to the track" or problem
  S.failed, S.project = not item, L.project()
end

local function tempo_row(x, y, w)
  local f, p, project = S.found, phrase(), S.project
  if p.along then label(x, y + 4, "Played with the song, so it goes back exactly where you played it.", F.body, C.muted, w) return end
  local bpm = S.how == "played" and project.tempo or L.tidy_tempo(f.beat, f.span)
  label(x, y - 3, ("%.4g"):format(bpm), F.title, C.text) local tw = U.measure(("%.4g"):format(bpm), F.title)
  label(x + tw + 6, y + 4, "bpm", F.small, C.muted)
  local can = S.how ~= "played"
  if button("half", x + 92, y, 40, 26, "/2", nil, "It was played at half this tempo", can and bpm > 45) then work_out(f.beat * 2) S.done = nil return end
  if button("double", x + 136, y, 40, 26, "x2", nil, "It was played at twice this tempo", can and bpm < 240) then work_out(f.beat / 2) S.done = nil return end
  local modes = { { "set", ("Set project to %.4g"):format(L.tidy_tempo(f.beat, f.span)), "Changes the project's tempo to match what you played" }, { "fit", ("Fit to project's %.4g"):format(project.tempo), "Keeps the project's tempo, and stretches what you played to match it" }, { "played", "Leave as played", "Keeps the exact timing, as if it had been recorded" } }
  local mx = x + 196
  local each = (w - 196 - 12) / 3
  for _, m in ipairs(modes) do
    local enabled = not (S.few and m[1] ~= "played") and not (m[1] == "set" and project.markers)
    if m[1] == "set" and S.how == "played" then m[2] = "Set project's tempo" end
    if button(m[1], mx, y, each, 26, m[2], S.how == m[1] and "accent" or nil, m[3], enabled) and S.how ~= m[1] then
      local beat = S.how ~= "played" and m[1] ~= "played" and f.beat or nil
      S.chosen = m[1] work_out(beat) S.done = nil return
    end
    mx = mx + each + 6
  end
end

local function window(w, h)
  U.header(w, "CAPTURE / MIDI", S.found and #phrase() .. " notes" or "Gets back what you just played", false, { 10, 22, 14, 18 })
  if button("again", w - 104, 15, 90, 28, "Look again", S.more and "accent" or nil, S.more and "You have played more since.\nIt waits for you because fetching it clears what you could redo." or "Fetches what has been played since") then look() end
  local bottom = h - 118
  picture(14, 72, w - 28, bottom - 84)
  local f = S.found
  if not f then return end
  tempo_row(14, bottom, w - 28)
  if not S.found then return end
  f = S.found
  local y, x = bottom + 42, 14
  stepper("phrase", x, y, 138, "Phrase", S.at .. " of " .. #S.phrases, function() choose_phrase(-1) end, function() choose_phrase(1) end, "What you played before and after a pause.\nREAPER remembers the earlier ones too.", S.at > 1, S.at < #S.phrases)
  if S.found ~= f then return end
  stepper("start", x + 150, y, 138, "Move bar start", "1 beat", function() L.move_start(f, -1) S.done = nil end, function() L.move_start(f, 1) S.done = nil end, "Moves the first beat of the bar, such as after a pick-up", not phrase().along, not phrase().along)
  stepper("length", x + 300, y, 128, "Loop", f.loop.bars .. (f.loop.bars == 1 and " bar" or " bars"), function() change_length(-1) end, function() change_length(1) end, "How long the item is", f.loop.bars > 1, f.loop.bars < 64)
  label(x + 440, y, "Tighten", F.small, C.muted)
  local new = U.slider("tighten", x + 440, y + 19, math.max(60, w - 28 - 440 - 122), S.tighten, ("%.0f%%"):format(S.tighten * 100), 0, "Moves notes towards the grid")
  if new then S.tighten, S.done = new, nil end
  if S.done then label(w - 14 - 210, y, S.done, F.small, S.failed and C.warning or C.accent, 210, "right") end
  if button("insert", w - 14 - 110, y + 16, 110, 30, "Insert", "accent", "Adds it to " .. (L.target() and "the selected track" or "a new track") .. (phrase().along and "" or ", at the bar the edit cursor is in")) then insert() end
end

-- New notes are fetched once the playing pauses.
local function listen()
  local seq = r.MIDI_GetRecentInputEvent(0)
  if seq ~= S.seen then S.seen, S.quiet = seq, r.time_precise() S.waiting = true
  elseif S.waiting and r.time_precise() - S.quiet > 1.5 and r.GetPlayState() & 4 == 0 and not ImGui.IsAnyItemActive(ctx) then
    -- Looking clears what could be redone, so then it waits for the button
    if r.Undo_CanRedo2(0) then S.more = true else S.waiting = nil look() end
  end
end

look()
local function loop()
  listen()
  local now = L.project()
  if S.found and now.tempo ~= S.project.tempo then S.project = now if S.how == "played" then work_out() end end
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 800, 440, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 700, 330, 4000, 2000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    ImGui.End(ctx)
  end
  U.pop_style()
  if open and not ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then r.defer(loop) end
end
r.defer(loop)
