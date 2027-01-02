-- @description Chords and Scales: one chord and scale track for the song, which Note FX, Chord Pads and Rhythm Patterns follow
-- @author Graham
-- @version 0.3
-- @about
--   Requires ReaImGui 0.9 or newer.
--   Shows and edits the song's chords and scales by bars, finds chords in MIDI items, and suggests scales from the chords.
-- @provides
--   Song_lib.lua
--   Harmony_lib.lua
--   Key_lib.lua
--   MIDI_lib.lua
--   Suite_ui.lua
--   Toggle_lib.lua

local r = reaper
local TITLE = "Chords and Scales"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local Song = dofile(dir .. "Song_lib.lua")
local K = dofile(dir .. "Key_lib.lua")
local M = dofile(dir .. "MIDI_lib.lua")
local H = Song.H
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip, line = U.alpha, U.box, U.label, U.button, U.area, U.tip, U.line
local floor, max, min, abs = math.floor, math.max, math.min, math.abs
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

local GUTTER, RULER, REGIONS, HEIGHT = 74, 24, 22, { chords = 54, scales = 40 }
local INK, FILL = { chords = C.accent, scales = C.blue }, { chords = C.accent_dark, scales = 0x24384EFF }
local SHORT = { ["harmonic minor"] = "Harm. minor", ["melodic minor"] = "Mel. minor", ["major pentatonic"] = "Major pent.", ["minor pentatonic"] = "Minor pent.", ["phrygian dominant"] = "Phryg. dom." }
local S = { left = 0, zoom = 26, said = 0, frame = 0 } -- left: the beat at the left edge. zoom: pixels to a beat
local project, song = 0, nil

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end
local function later(job) S.later = job end
local function capital(s) return (s:gsub("^%l", string.upper)) end
local function home() return K.read(project) end
local function key_at(place) local p = Song.at(song.scales, place) return p and p.key or home() end
local function count_bars(from, to) local n = #Song.bars(project, from + .01, to) return n == 1 and "1 bar" or n .. " bars" end

-- --------------------------------------------------------------- selection ---

local function chosen()
  if not S.lane then return nil end
  for _, p in ipairs(song[S.lane]) do if p.item == S.item then return p end end
  for _, p in ipairs(song[S.lane]) do if abs(p.from - (S.from or -1)) < 1e-3 then S.item = p.item return p end end -- an undo makes new items
end
local function pick(part, typing)
  S.lane, S.item, S.from = part and part.lane, part and part.item, part and part.from
  S.focus = typing or nil
end
local function pick_item(lane, item, from, typing) S.lane, S.item, S.from, S.focus = lane, item, from, typing or nil end
local function neighbour(part, step)
  local list = song[part.lane]
  for i, p in ipairs(list) do if p.item == part.item then return list[i + step] end end
end
local function good_before(list, place) local found for _, p in ipairs(list) do if p.from < place - 1e-6 and p.good then found = p end end return found end
local function chords_in(from, to)
  local out = {}
  for _, c in ipairs(song.chords) do if c.good and not c.muted and c.to > from + 1e-6 and c.from < to - 1e-6 then out[#out + 1] = { from = max(c.from, from), to = min(c.to, to), root = c.root, name = c.name, mask = c.mask, bass = c.bass } end end
  return out
end

-- ----------------------------------------------------------------- editing ---

local function add(lane, from, to, text, typing)
  local items = Song.add(project, lane, { { from = from, to = to, text = text } }, "Add " .. text)
  pick_item(lane, items[1], from, typing)
end
-- The empty stretch around a place, no more than a bar of chord, or four bars of scale
local function gap(lane, place)
  local from, to = 0, math.huge
  for _, p in ipairs(song[lane]) do if p.to <= place + 1e-6 then from = max(from, p.to) elseif p.from > place then to = min(to, p.from) end end
  local bars = Song.bars(project, place, place + .01)
  from = max(from, bars[1].from)
  local far = bars[1].to
  if lane == "scales" then for _ = 2, 4 do far = Song.bars(project, far + .01, far + .02)[1].to end end
  return from, min(to, far)
end
local function add_here(lane, place)
  local from, to = gap(lane, place)
  if to - from < .05 then return end
  if lane == "chords" then
    local key = key_at(from) or { root = 0, mask = 0xab5 }
    add(lane, from, to, H.chord_name(H.suggest_chords(good_before(song.chords, from), key, 1)[1].chord, key), true)
  else
    local best = H.suggest_scales(chords_in(from, to), home(), 1)[1]
    add(lane, from, to, H.scale_name(best and best.key or home() or { root = 0, mask = 0xab5 }), false)
  end
end
-- "Am F C G" gives this chord and the next ones, each as long as this one
local function type_text(part, text)
  text = text:match("^%s*(.-)%s*$")
  if text == "" or text == part.text then return end
  if part.lane == "chords" and not H.read_chord(text) then
    local list, at, length = {}, part.from, part.to - part.from
    for word in text:gsub("|", " "):gsub("%s%-+%s", " "):gmatch("%S+") do
      if not H.read_chord(word) then list = {} break end
      list[#list + 1] = { from = at, to = at + length, text = H.chord_name(H.read_chord(word), key_at(at)) } at = at + length
    end
    if #list > 1 then
      local items = Song.add(project, "chords", list, "Add " .. #list .. " chords")
      pick_item("chords", items[#items], list[#list].from)
      return
    end
    say(text .. " isn't a chord. Try Am7, Ebmaj7 or C/G.", true)
    return
  end
  local c = part.lane == "chords" and H.read_chord(text)
  Song.rename(project, part, c and H.chord_name(c, key_at(part.from)) or text)
end
local function set_chord(part, change)
  local c = part.good and H.chord(part.root, part.name, part.bass) or H.chord(0, "")
  for k, v in pairs(change) do c[k] = v end
  if change.bass == false or c.bass == c.root then c.bass = nil end
  Song.rename(project, part, H.chord_name(c, key_at(part.from)))
end
local function set_scale(part, change)
  local k = part.key or { root = 0, mask = 0xab5 }
  Song.rename(project, part, H.scale_name({ root = change.root or k.root, mask = change.mask or k.mask }))
end
local function remove(part)
  local next_one = neighbour(part, 1) or neighbour(part, -1)
  Song.remove(project, { part })
  if next_one then pick(next_one) else pick(nil) end
end

local function fit()
  local first, last = math.huge, 0
  for _, lane in ipairs(Song.LANES) do for _, p in ipairs(song[lane]) do first, last = min(first, p.from), max(last, p.to) end end
  if last == 0 then first, last = 0, 64 end
  first = Song.bars(project, first + .01, first + .02)[1].from
  S.zoom = max(1.5, min(90, (S.wide or 800) / (last - first + 4))) S.left = first
end
-- So that a stretch of the song fills the window
local function show(from, to) S.zoom = max(1.5, min(90, (S.wide or 800) / max(1, to - from + .5))) S.left = max(0, from - .2) S.follow = nil end
local function in_view(from, to) return abs(S.left - max(0, from - .2)) < .01 and abs(S.zoom - max(1.5, min(90, (S.wide or 800) / max(1, to - from + .5)))) < .01 end
-- A long song opens on the part where the edit cursor is, big enough to read
local function first_view()
  fit()
  local last = 0
  for _, lane in ipairs(Song.LANES) do for _, p in ipairs(song[lane]) do last = max(last, p.to) end end
  if last <= S.left + 100 then return end
  local at = min(Song.cursor(project), last - 1)
  local from = Song.bars(project, at + .01, at + .02)[1].from
  for _, g in ipairs(Song.regions(project)) do if g.from <= at + 1e-3 and g.to > at + 1e-3 and g.to - g.from <= 72 and g.to - g.from >= 12 then show(g.from, g.to) return end end
  show(from, from + 64)
end
local function fit_button()
  local s = S.sel
  if s and not in_view(s.from, s.to) then show(s.from, s.to) else fit() end
end
local function loop_it(from, to)
  r.GetSet_LoopTimeRange2(project, true, true, r.TimeMap2_QNToTime(project, from), r.TimeMap2_QNToTime(project, to), false)
  r.GetSetRepeatEx(project, 1)
  if r.GetPlayStateEx(project) & 1 == 0 then r.SetEditCurPos2(project, r.TimeMap2_QNToTime(project, from), false, true) r.OnPlayButtonEx(project) end
end
local function find_chords()
  local found, why = Song.chords_in_items(project, M)
  if not found then say(why, true) return end
  local parts = {}
  for i, c in ipairs(found) do parts[i] = { from = c.from, to = c.to, text = H.chord_name(c.chord, key_at(c.from)) } end
  if #parts > 1500 then say("That is too many chords", true) return end
  local scale = H.divide((function() local l = {} for i, c in ipairs(found) do l[i] = { from = c.from, to = c.to, root = c.chord.root, mask = c.chord.mask, bass = c.chord.bass } end return l end)(), home())[1]
  if not key_at(found[1].from) and scale then for i, c in ipairs(found) do parts[i].text = H.chord_name(c.chord, scale.key) end end -- spelled as the key would
  Song.add(project, "chords", parts, "Chords from MIDI items")
  song = Song.read(project)
  fit() pick(nil)
  say(#parts == 1 and "Found one chord" or "Found " .. #parts .. " chords")
end
local function find_scales()
  local list = chords_in(-1, math.huge)
  if #list == 0 then say("Add some chords first, and the scales can come from them", true) return end
  local parts = {}
  for i, p in ipairs(H.divide(list, home())) do parts[i] = { from = p.from, to = p.to, text = H.scale_name(p.key) } end
  Song.add(project, "scales", parts, "Scales from the chords")
  pick(nil)
  say(#parts == 1 and parts[1].text .. " all the way" or #parts .. " scales, one for each change of key")
end
local function transpose(by)
  Song.edit(project, by > 0 and "Song's chords and scales up a semitone" or "Song's chords and scales down a semitone", function()
    local function text(p)
      if p.key then return H.scale_name({ root = (p.key.root + by) % 12, mask = p.key.mask }) end
      local k = key_at(p.from)
      return H.chord_name(H.chord(p.root + by, p.name, p.bass and (p.bass + by) % 12), k and { root = (k.root + by) % 12, mask = k.mask })
    end
    for _, lane in ipairs(Song.LANES) do for _, p in ipairs(song[lane]) do if p.good then Song.set_text(p.item, text(p)) end end end
  end)
  local k = home()
  if k then K.write(project, { root = (k.root + by) % 12, mask = k.mask }) end
end

-- ------------------------------------------------------------------ popups ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function entry(text, action, ticked, enabled) if ImGui.MenuItem(ctx, text, nil, ticked or false, enabled ~= false) then later(action) end end
local function stretch_menu()
  local s = S.sel
  if not s then ImGui.CloseCurrentPopup(ctx) return end
  ImGui.TextDisabled(ctx, s.name or count_bars(s.from, s.to))
  entry("Zoom to it", function() show(s.from, s.to) end)
  entry("Play it over and over", function() loop_it(s.from, s.to) end)
  entry("Stop repeating", function() r.GetSetRepeatEx(project, 0) r.GetSet_LoopTimeRange2(project, true, true, 0, 0, false) end, false, r.GetSetRepeatEx(project, -1) == 1)
  entry("Nothing selected", function() S.sel = nil end)
end
local function menu_button(id, x, y, w, text, help, contents)
  if button(id, x, y, w, 28, "", nil, help) then ImGui.OpenPopup(ctx, id .. "menu") end
  label(x + 10, y + 7, text, F.small, C.text, w - 30)
  U.chevron(x + w - 14, y + 14, C.muted)
  popup(id .. "menu", contents)
end
local function home_menu()
  local now = home()
  ImGui.TextDisabled(ctx, "Where there is no scale")
  for root = 0, 11 do
    if root % 6 ~= 0 then ImGui.SameLine(ctx) end
    if ImGui.Selectable(ctx, H.spell(root) .. "##root", now and now.root == root or false, ImGui.SelectableFlags_DontClosePopups, 26, 18) then later(function() K.write(project, { root = root, mask = now and now.mask or 0xab5 }) end) end
  end
  ImGui.Separator(ctx)
  for _, s in ipairs(H.SCALES) do entry(capital(s[1]), function() K.write(project, { root = now and now.root or 0, mask = s[2] }) end, now and now.mask == s[2]) end
end
local function more_menu()
  local some = #song.chords + #song.scales > 0
  entry("Everything up a semitone", function() transpose(1) end, false, some)
  entry("Everything down a semitone", function() transpose(-1) end, false, some)
  ImGui.Separator(ctx)
  entry("Remove every chord", function() Song.remove(project, song.chords) pick(nil) end, false, #song.chords > 0)
  entry("Remove every scale", function() Song.remove(project, song.scales) pick(nil) end, false, #song.scales > 0)
end

-- ---------------------------------------------------------------- timeline ---

local function snap(place, bars)
  for _, b in ipairs(bars) do
    if place < b.to then local unit = 4 / b.bottom return max(0, min(b.to, b.from + floor((place - b.from) / unit + .5) * unit)) end
  end
  return max(0, floor(place + .5))
end
local function limits(part, d) -- where a dragged part goes
  if d.how == "move" then
    local from = snap(part.from + d.by, S.bars)
    return from, from + part.to - part.from
  end
  if d.how == "from" then return min(snap(part.from + d.by, S.bars), part.to - .25), part.to end
  return part.from, max(snap(part.to + d.by, S.bars), part.from + .25)
end
local function draw_part(p, x1, x2, y, h, picked, over)
  local ink, fill = INK[p.lane], FILL[p.lane]
  local problem
  if not p.good then ink, fill, problem = C.error, 0x4A2530FF, "This isn't a " .. (p.lane == "chords" and "chord" or "scale") .. ", so it does nothing"
  elseif p.lane == "chords" then
    local key = key_at(p.from)
    local out = key and H.chord_notes(p) & ~H.notes(key) or 0
    if out ~= 0 then
      local names = {}
      for n = 0, 11 do if out >> n & 1 == 1 then names[#names + 1] = H.spell_in(p, n, key) end end
      ink, fill, problem = C.warning, C.warning_dark, table.concat(names, " and ") .. (#names > 1 and " aren't in " or " isn't in ") .. H.scale_name(key)
    end
  end
  if p.muted or song[p.lane .. "_off"] then ink, fill, problem = C.dim, C.control, "Muted" end
  local w = max(3, x2 - x1 - 2)
  box(x1 + 1, y, w, h, fill, picked and C.text or alpha(ink, over and 1 or .6), 5)
  if picked then box(x1 + 2, y + 1, w - 2, h - 2, nil, alpha(ink, .9), 4) end
  if w > 14 then
    local text = p.text == "" and "?" or p.text
    if p.lane == "scales" and p.good then text = H.spell(p.key.root, p.key) .. " " .. (H.scale_word(p.key.mask) or "own scale") end
    local f = p.lane == "chords" and U.measure(text, F.title) < w - 12 and F.title or F.bold
    local _, th = U.measure(text, f)
    label(max(x1, GUTTER) + 8, y + (h - th) / 2, text, f, picked and C.text or ink, x2 - max(x1, GUTTER) - 12)
  end
  return problem
end
local function timeline(x, y, w)
  local regions = Song.regions(project)
  local strip = #regions > 0 and REGIONS or 0
  local h = RULER + strip + HEIGHT.chords + HEIGHT.scales + 22
  box(x, y, w, h, C.panel, C.border)
  S.wide = w - GUTTER - 8
  local playing = r.GetPlayStateEx(project) & 1 == 1
  local play = playing and r.TimeMap2_timeToQN(project, r.GetPlayPositionEx(project))
  U.child("timeline", x + 1, y + 1, w - 2, h - 2, function()
    local right = w - 8
    if play and not S.drag and not S.sweep and S.follow ~= false then -- turns the page
      local at = (play - S.left) * S.zoom
      if at < 0 or at > S.wide then S.left = max(0, play - 2) end
    end
    local function px(b) return GUTTER + (b - S.left) * S.zoom end
    S.bars = Song.bars(project, S.left, S.left + S.wide / S.zoom + 4)
    local screen_x, screen_y = U.screen(0, 0)
    local mx, my = ImGui.GetMousePos(ctx)
    mx, my = mx - screen_x, my - screen_y
    local under = S.left + (mx - GUTTER) / S.zoom
    local tops = { chords = RULER + strip + 4, scales = RULER + strip + 4 + HEIGHT.chords + 6 }
    for _, lane in ipairs(Song.LANES) do box(GUTTER, tops[lane], S.wide, HEIGHT[lane], C.well, nil, 4) end
    ImGui.PushClipRect(ctx, screen_x + GUTTER, screen_y, screen_x + right, screen_y + h, true)
    -- The ruler: a number where there is room for it
    local every = 1
    if S.bars[1] then while (S.bars[1].to - S.bars[1].from) * S.zoom * every < 34 do every = every * 2 end end
    for _, b in ipairs(S.bars) do
      local at, strong = px(b.from), (b.number - 1) % every == 0
      if strong then
        line(at, RULER - 5, at, tops.scales + HEIGHT.scales, C.hairline, 1)
        label(at + 4, 5, tostring(b.number), F.small, C.dim)
      end
      if every == 1 and S.zoom >= 14 then for beat = b.from + 4 / b.bottom, b.to - .01, 4 / b.bottom do line(px(beat), RULER, px(beat), RULER + 3, C.border, 1) end end
    end
    local over_region
    for _, g in ipairs(regions) do
      local a, b = max(px(g.from), GUTTER), min(px(g.to), right)
      if b - a > 2 then
        local over = mx >= a and mx < b and my >= RULER and my < RULER + strip and ImGui.IsWindowHovered(ctx)
        if over then over_region = g end
        local is = S.sel and abs(S.sel.from - g.from) + abs(S.sel.to - g.to) < .01
        box(a + 1, RULER + 1, b - a - 2, strip - 4, alpha(g.colour or C.dim, (is or over) and .55 or .32), is and C.text or alpha(g.colour or C.dim, .7), 3)
        if b - a > 20 then label(a + 7, RULER + 3, g.name, F.small, C.text, b - a - 12) end
      end
    end
    if S.sel then
      local a, b = px(S.sel.from), px(S.sel.to)
      box(a, 0, b - a, RULER - 2, alpha(C.accent, .18), alpha(C.accent, .7), 2)
      for _, at in ipairs { a, b } do line(at, RULER, at, tops.scales + HEIGHT.scales, alpha(C.accent, .45), 1) end
    end
    -- Input first, over the whole of it. What is under the mouse decides.
    ImGui.SetCursorScreenPos(ctx, screen_x + GUTTER, screen_y)
    ImGui.InvisibleButton(ctx, "lanes", S.wide, h - 4, ImGui.ButtonFlags_MouseButtonLeft | ImGui.ButtonFlags_MouseButtonRight)
    local hovered, over, edge, over_lane = ImGui.IsItemHovered(ctx), nil, nil, nil
    if hovered or S.drag then
      for _, lane in ipairs(Song.LANES) do if my >= tops[lane] and my < tops[lane] + HEIGHT[lane] then over_lane = lane end end
      if over_lane and not S.drag then
        for _, p in ipairs(song[over_lane]) do if under >= p.from and under < p.to then over = p end end
        if over then
          local a, b = px(over.from), px(over.to)
          local grip = min(7, (b - a) / 4)
          edge = mx < a + grip and "from" or mx > b - grip and "to" or nil
        end
      end
    end
    if edge or S.drag and S.drag.how ~= "move" and S.drag.far then ImGui.SetMouseCursor(ctx, ImGui.MouseCursor_ResizeEW) end
    if ImGui.IsItemClicked(ctx, ImGui.MouseButton_Left) then
      local shift = ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and S.sel
      if my < RULER then
        local b = Song.bars(project, max(0, under), max(0, under) + .01)[1]
        if shift then S.sweep = { from = min(S.sel.from, b.from), to = max(S.sel.to, b.to), x = mx, far = true }
        else S.sweep = { from = b.from, to = b.to, x = mx, click = max(0, snap(under, S.bars)) } end
      elseif over_region then
        if shift then S.sel = { from = min(S.sel.from, over_region.from), to = max(S.sel.to, over_region.to) }
        else S.sel = { from = over_region.from, to = over_region.to, name = over_region.name } end
      elseif over then pick(over) S.drag = { item = over.item, lane = over.lane, how = edge or "move", x = mx, by = 0 }
      elseif over_lane then local lane, place = over_lane, max(0, under) later(function() add_here(lane, place) end) end
    elseif ImGui.IsItemClicked(ctx, ImGui.MouseButton_Right) then
      if over then pick(over) ImGui.OpenPopup(ctx, "part menu")
      elseif my < RULER + strip then
        if over_region then S.sel = { from = over_region.from, to = over_region.to, name = over_region.name } end
        if S.sel then ImGui.OpenPopup(ctx, "stretch menu") end
      end
    end
    if hovered and over_region and ImGui.IsMouseDoubleClicked(ctx, 0) then show(over_region.from, over_region.to) end
    popup("stretch menu", stretch_menu)
    if S.sweep then -- bars are selected whole
      local s = S.sweep
      s.far = s.far or abs(mx - s.x) > 4
      if s.far then
        local b = Song.bars(project, max(0, under), max(0, under) + .01)[1]
        if b then S.sel = { from = min(s.from, b.from), to = max(s.to, b.to) } end
        if mx > right then S.left = S.left + 8 / S.zoom elseif mx < GUTTER then S.left = max(0, S.left - 8 / S.zoom) end
      end
      if ImGui.IsMouseReleased(ctx, 0) then
        if not s.far then S.sel = nil r.SetEditCurPos2(project, r.TimeMap2_QNToTime(project, s.click), false, true) end
        S.sweep = nil
      end
    end
    if over and ImGui.IsMouseDoubleClicked(ctx, 0) and over.lane == "chords" then S.focus = true S.drag = nil end
    popup("part menu", function()
      local p = chosen()
      if not p then ImGui.CloseCurrentPopup(ctx) return end
      ImGui.TextDisabled(ctx, p.text)
      local after = neighbour(p, 1)
      entry("Last until the next one", function() Song.move(project, p, p.from, after.from) end, false, after ~= nil and after.from > p.to + 1e-6)
      entry("Play from here", function() r.SetEditCurPos2(project, r.TimeMap2_QNToTime(project, p.from), false, true) r.OnPlayButtonEx(project) end)
      entry(p.muted and "Unmute" or "Mute", function() Song.edit(project, "Mute " .. p.text, function() r.SetMediaItemInfo_Value(p.item, "B_MUTE", p.muted and 0 or 1) end) end)
      entry("Remove", function() remove(p) end)
    end)
    local d, problem = S.drag, nil
    if d then
      d.by = (mx - d.x) / S.zoom
      d.far = d.far or abs(mx - d.x) > 4
      if ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then S.drag, d = nil, nil end
    end
    for _, lane in ipairs(Song.LANES) do
      if #song[lane] == 0 then
        label(GUTTER + 14, tops[lane] + HEIGHT[lane] / 2 - 8, lane == "chords" and "Click here to add a chord" or "Click here to add a scale", F.small, hovered and over_lane == lane and C.muted or C.dim)
      elseif hovered and over_lane == lane and not over and not d then
        local from, to = gap(lane, max(0, under))
        if to - from > .05 then box(px(from) + 1, tops[lane], (to - from) * S.zoom - 2, HEIGHT[lane], alpha(INK[lane], .07), alpha(INK[lane], .35), 5) label(px(from), tops[lane] + HEIGHT[lane] / 2 - 9, "+", F.bold, alpha(INK[lane], .8), (to - from) * S.zoom, "centre") end
      end
      local moving
      for _, p in ipairs(song[lane]) do
        if d and d.far and p.item == d.item then moving = p
        elseif px(p.to) > GUTTER and px(p.from) < right then
          local w_ = draw_part(p, px(p.from), px(p.to), tops[lane], HEIGHT[lane], p.item == S.item, p == over)
          if p == over then problem = w_ end
        end
      end
      if moving then local a, b = limits(moving, d) draw_part(moving, px(a), px(b), tops[lane], HEIGHT[lane], true, true) end
    end
    if d and ImGui.IsMouseReleased(ctx, 0) then
      S.drag = nil
      if d.far then
        for _, p in ipairs(song[d.lane]) do
          if p.item == d.item then
            local a, b = limits(p, d)
            if abs(a - p.from) + abs(b - p.to) > 1e-4 then later(function() Song.move(project, p, a, b, d.how == "move" and "Move " .. p.text or "Length of " .. p.text) S.from = a end) end
          end
        end
      end
    end
    if over and not d then U.tip(problem or count_bars(over.from, over.to) .. ". Drag it, or drag an edge.") elseif hovered and my < RULER then U.tip("Click to move the edit cursor, or drag to select bars") elseif over_region then U.tip(over_region.name .. ", " .. count_bars(over_region.from, over_region.to) .. ". Click to select it, Shift-click for more, double-click to zoom in.") end
    local cursor = px(Song.cursor(project))
    line(cursor, 2, cursor, tops.scales + HEIGHT.scales, alpha(C.text, .45), 1)
    if play then line(px(play), 2, px(play), tops.scales + HEIGHT.scales, C.warning, 1.6) end
    ImGui.PopClipRect(ctx)
    for _, lane in ipairs(Song.LANES) do label(12, tops[lane] + HEIGHT[lane] / 2 - 8, lane == "chords" and "Chords" or "Scales", F.bold, INK[lane]) end
    label(12, 5, "Bar", F.small, C.dim)
    if hovered and not d then
      local wheel, side = ImGui.GetMouseWheel(ctx)
      if wheel ~= 0 and ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) then
        local was = S.zoom
        S.zoom = max(1.5, min(90, S.zoom * 1.12 ^ wheel)) S.left = max(0, under - (under - S.left) * was / S.zoom)
      elseif wheel ~= 0 or side ~= 0 then S.left = max(0, S.left - (wheel + side) * 40 / S.zoom) if play then S.follow = false end end
    end
    if not play then S.follow = nil end
    return h - 4
  end)
  return h
end

-- ------------------------------------------------------------------ detail ---

local function grid(id, x, y, w, columns, items, height, space) -- items: { text, on, action, tip }
  space = space or 6
  local each = (w + space) / columns
  for i, it in ipairs(items) do
    local col, row = (i - 1) % columns, (i - 1) // columns
    if button(id .. i, x + col * each, y + row * (height + 6), each - space, height, it[1], it[2] and "accent" or nil, it[4]) then later(it[3]) end
  end
  return y + math.ceil(#items / columns) * (height + 6)
end
local function ideas(x, y, w, h, title, note, list)
  box(x, y, w, h, C.panel, C.border)
  label(x + 14, y + 12, title, F.bold, C.text)
  local tw = U.measure(title, F.bold)
  if note then label(x + 24 + tw, y + 13, note, F.small, C.dim, w - tw - 38, "right") end
  if #list == 0 then return end
  local room = h - 46
  local each = min(30, room / min(#list, max(1, floor(room / 26))))
  for i, it in ipairs(list) do
    local top = y + 40 + (i - 1) * each
    if top + each > y + h - 4 then break end
    local clicked = area("idea" .. i, x + 10, top, w - 20, each - 4)
    local over = ImGui.IsItemHovered(ctx)
    tip(it.tip)
    box(x + 10, top, w - 20, each - 4, it.on and C.accent_dark or over and C.raised or C.control, it.on and alpha(C.accent, .6) or nil, 4)
    box(x + 10, top, 3, each - 4, it.ink, nil, 1)
    label(x + 22, top + (each - 4) / 2 - 8, it.name, F.bold, it.on and C.accent or C.text, w * .46)
    label(x + 22 + w * .46, top + (each - 4) / 2 - 7, it.why, F.small, C.muted, w * .54 - 42, "right")
    if clicked then later(it.action) end
  end
end
local function chord_detail(p, x, y, w, h)
  local wide = floor(w * .68)
  box(x, y, wide, h, C.panel, C.border)
  local key = key_at(p.from)
  -- The text itself
  ImGui.SetCursorScreenPos(ctx, U.screen(x + 14, y + 12))
  ImGui.SetNextItemWidth(ctx, 176)
  if S.focus then ImGui.SetKeyboardFocusHere(ctx) S.focus = nil end
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_FramePadding, 10, 7) ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameBorderSize, 1)
  local entered, text = ImGui.InputText(ctx, "##chord" .. p.from, p.text, ImGui.InputTextFlags_EnterReturnsTrue | ImGui.InputTextFlags_AutoSelectAll)
  ImGui.PopStyleVar(ctx, 2)
  S.typing = ImGui.IsItemActive(ctx)
  if entered then S.draft = nil later(function() type_text(p, text) end)
  elseif S.typing then S.draft = { part = p, text = text, frame = S.frame }
  elseif S.draft and S.draft.part.from == p.from then S.draft = nil end -- Escape
  tip("Type a chord, such as F#m7, G13b9 or C/G.\nSeveral, such as Am F C G, go one after another.")
  if p.good then
    local names = {}
    local t = H.type(p.name)
    for i = 2, #t do names[#names + 1] = H.spell_in(p, p.root + t[i], key) end
    label(x + 204, y + 20, table.concat(names, "  "), F.body, C.muted, wide - 204 - 250)
  end
  menu_button("bass", x + wide - 232, y + 12, 128, p.bass and "Bass " .. H.spell(p.bass, key) or "No bass note", "The lowest note, if it isn't the root: C/G", function()
    entry("No bass note", function() set_chord(p, { bass = false }) end, not p.bass)
    for n = 0, 11 do if n ~= p.root then entry(H.spell(n, key), function() set_chord(p, { bass = n }) end, p.bass == n) end end
  end)
  if button("remove", x + wide - 96, y + 12, 82, 28, "Remove") then later(function() remove(p) end) end
  local roots = {}
  for n = 0, 11 do roots[n + 1] = { H.spell(n, key), p.root == n, function() set_chord(p, { root = n }) end } end
  local aside = 66
  label(x + 14, y + 58, "Root", F.small, C.muted)
  local at = grid("root", x + 14 + aside, y + 52, wide - 28 - aside, 12, roots, 26, 4) + 4
  local from = p.good and p or H.chord(0, "")
  local high = max(18, min(30, (y + h - 12 - at + 6) / #H.FAMILIES - 6))
  for _, f in ipairs(H.FAMILIES) do
    local kinds = {}
    for i = 2, #f do
      local t, notes = H.type(f[i]), {}
      for k = 2, #t do notes[k - 1] = H.spell_in({ root = from.root, mask = t.mask }, from.root + t[k], key) end
      kinds[i - 1] = { f[i] == "" and "Major" or f[i] == "m" and "Minor" or f[i], p.good and p.name == f[i], function() set_chord(p, { name = f[i] }) end, table.concat(notes, "  ") }
    end
    label(x + 14, at + high / 2 - 7, f[1], F.small, C.muted)
    at = grid("kind" .. f[1], x + 14 + aside, at, wide - 28 - aside, 9, kinds, high, 4)
  end

  local before = good_before(song.chords, p.from)
  local list = {}
  for i, s in ipairs(H.suggest_chords(before, key or { root = 0, mask = 0xab5 }, 8)) do
    list[i] = { name = H.chord_name(s.chord, key), why = s.why, ink = s.inside and C.accent or C.warning, on = p.good and p.root == s.chord.root and p.name == s.chord.name, action = function() set_chord(p, { root = s.chord.root, name = s.chord.name, bass = false }) end }
  end
  ideas(x + wide + 12, y, w - wide - 12, h, before and "After " .. before.text or "To start", "in " .. (key and H.scale_name(key) or "C major"), list)
end
local function scale_detail(p, x, y, w, h)
  local wide = floor(w * .58)
  box(x, y, wide, h, C.panel, C.border)
  local key = p.key
  label(x + 14, y + 16, key and H.spell(key.root, key) .. " " .. (H.scale_word(key.mask) or "own scale") or p.text == "" and "No name" or p.text, F.title, key and C.text or C.error, wide - 130)
  label(x + 230, y + 21, "Click a chord to change it", F.small, C.dim, wide - 230 - 106, "right")
  if button("remove", x + wide - 96, y + 12, 82, 28, "Remove") then later(function() remove(p) end) end
  local roots, scales = {}, {}
  for n = 0, 11 do roots[n + 1] = { H.spell(n, key), key and key.root == n, function() set_scale(p, { root = n }) end } end
  local at = grid("root", x + 14, y + 52, wide - 28, 12, roots, 26) + 6
  for i, s in ipairs(H.SCALES) do scales[i] = { SHORT[s[1]] or capital(s[1]), key and key.mask == s[2], function() set_scale(p, { mask = s[2] }) end, SHORT[s[1]] and capital(s[1]) } end
  grid("scale", x + 14, at, wide - 28, 4, scales, max(20, min(30, (y + h - 12 - at + 6) / 4 - 6)))

  local under = chords_in(p.from, p.to)
  local list = {}
  for i, s in ipairs(H.suggest_scales(under, home(), 8)) do
    list[i] = { name = H.scale_name(s.key), why = s.why, ink = s.outside == 0 and C.accent or C.warning, on = key and key.root == s.key.root and key.mask == s.key.mask, action = function() set_scale(p, s.key) end }
  end
  local sx, sw = x + wide + 12, w - wide - 12
  ideas(sx, y, sw, h, "Suits the chords", #under > 0 and (#under == 1 and "1 chord" or #under .. " chords") or nil, list)
  if #under == 0 then label(sx + 14, y + 44, "Add chords above it, and scales", F.small, C.muted) label(sx + 14, y + 61, "that suit them are listed here.", F.small, C.muted) end
end
local function no_detail(x, y, w, h)
  box(x, y, w, h, C.panel, C.border)
  local empty = #song.chords + #song.scales == 0
  local steps = empty and {
    { "Chords", "Click in the timeline and type them, press Songs for an existing song, or select MIDI items and press Chords from items." },
    { "Scales", "Press Scales from chords, or click in the lower row. Between scales, the project's key counts." },
    { "Follow", "Note FX and Chord Pads follow on their own. In Rhythm Patterns, choose Follows the Chords track." },
  } or {
    { "Change", "Click a chord to choose from " .. #H.TYPES .. " kinds, or click a scale. Drag to move it, or drag an edge to make it longer." },
    { "Zoom in", "Click a region, or drag along the bar numbers, and press Fit selection. Right-click to play it over and over." },
    { "Amber", "A chord with notes outside its scale. Point at it to see which." },
    { "In REAPER", "They are items on two tracks, so you can copy, move and type into them there too." },
  }
  for i, s in ipairs(steps) do
    local top = y + 20 + (i - 1) * 36
    if top + 24 > y + h then break end
    label(x + 18, top, s[1], F.bold, C.accent)
    label(x + 110, top + 1, s[2], F.body, C.muted, w - 128)
  end
end

local function keys()
  if not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) or S.typing or ImGui.IsPopupOpen(ctx, "", ImGui.PopupFlags_AnyPopup) then return end
  local function hit(name) return ImGui.IsKeyPressed(ctx, ImGui["Key_" .. name], false) end
  local command, shift = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut), ImGui.IsKeyDown(ctx, ImGui.Mod_Shift)
  local p = chosen()
  if command and hit("Z") then later(function() r.Main_OnCommandEx(shift and 40030 or 40029, 0, project) end)
  elseif hit("Space") then later(function() r.Main_OnCommandEx(40044, 0, project) end)
  elseif p and (hit("Delete") or hit("Backspace")) then later(function() remove(p) end)
  elseif p and hit("LeftArrow") then pick(neighbour(p, -1) or p)
  elseif p and hit("RightArrow") then pick(neighbour(p, 1) or p)
  elseif p and p.lane == "chords" and hit("Enter") then S.focus = true
  elseif hit("F") and not command then fit_button()
  elseif hit("Escape") and not S.drag then if chosen() then pick(nil) else S.sel = nil end end
end

local function here_words()
  local place = r.GetPlayStateEx(project) & 1 == 1 and r.TimeMap2_timeToQN(project, r.GetPlayPositionEx(project)) or Song.cursor(project)
  local chord, scale = Song.at(song.chords, place), key_at(place)
  if song.chords_off then chord = nil end
  return (chord and H.chord_name(chord, scale) .. (scale and " in " or "") or "") .. (scale and H.scale_name(scale) or chord and "" or "No key yet")
end
local function window(w, h)
  if S.message and r.time_precise() - S.said > 6 then S.message = nil end
  U.header(w, "CHORDS / SCALES", S.message or here_words(), S.message and S.problem, { 10, 20, 26, 14 })
  local right = w - 14
  local function place(width) right = right - width local x = right right = right - 8 return x end
  local shown = Song.shown(project)
  menu_button("more", place(74), 15, 74, "More", nil, more_menu)
  if button("show", place(98), 15, 98, 28, shown and "Hide tracks" or "Show tracks", nil, "The two tracks in REAPER. Hidden, they work just the same.", shown ~= nil) then later(function() Song.show(project, not shown) end) end
  if button("songs", place(66), 15, 66, 28, "Songs", nil, "Opens the Song Library, to load the chords of an existing song") then
    later(function() if not U.open_script(dir .. "Song_Library.lua") then say("The Song Library isn't installed", true) end end)
  end
  local k = home()
  menu_button("home", place(172), 15, 172, k and "Key: " .. H.scale_name(k) or "Choose a key", "The project's key. It counts wherever there is no scale.", home_menu)
  if button("find", 14, 70, 150, 28, "Chords from items", nil, "Finds the chords in the selected MIDI items") then later(find_chords) end
  if button("divide", 172, 70, 150, 28, "Scales from chords", nil, "Finds the key of every part of the song, from its chords", #song.chords > 0) then later(find_scales) end
  local part = S.sel and not in_view(S.sel.from, S.sel.to)
  if button("fit", w - 14 - 104, 70, 104, 28, part and "Fit selection" or "Fit all", part and "accent" or nil, "Shows all of what is selected, or all of the song.\nSelect with a click on a region, or a drag along the bar numbers.\nScroll to move along, and hold Cmd to zoom.") then fit_button() end
  if S.sel then label(330, 77, (S.sel.name or "Selected") .. ", " .. count_bars(S.sel.from, S.sel.to), F.small, C.accent, w - 330 - 130, "right") end
  if S.fresh then S.wide = w - 28 - GUTTER - 8 S.fresh = nil first_view() end
  local y = 108 + timeline(14, 108, w - 28) + 12
  local p = chosen()
  S.typing = false
  if not p then no_detail(14, y, w - 28, h - y - 14) elseif p.lane == "chords" then chord_detail(p, 14, y, w - 28, h - y - 14) else scale_detail(p, 14, y, w - 28, h - y - 14) end
  if S.draft and S.draft.frame < S.frame then -- a click somewhere else finishes the typing
    local d = S.draft
    S.draft = nil
    if d.text ~= d.part.text then later(function() local lane, item, from = S.lane, S.item, S.from type_text(d.part, d.text) S.lane, S.item, S.from = lane, item, from end) end
  end
  keys()
end

S.fresh = true
local function loop()
  local now = r.EnumProjects(-1)
  if now ~= project then project = now pick(nil) S.drag, S.sel, S.sweep, S.fresh = nil, nil, nil, true end
  song, S.frame = Song.read(project), S.frame + 1
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1040, 590, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 900, 584, 6000, 1200)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    ImGui.End(ctx)
  end
  U.pop_style()
  if S.later then local job = S.later S.later, S.message = nil, nil job() end -- once nothing is being drawn from it any more
  if SONG_PROBE then SONG_PROBE(S, { Song = Song, K = K, H = H, ctx = ctx, screen = U.screen, song = function() return song end }) end
  if open then r.defer(loop) end
end
r.defer(loop)
