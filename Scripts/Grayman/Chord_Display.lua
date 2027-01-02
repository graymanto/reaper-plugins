-- @description Chord Display: the chord and scale of the moment in large type, on a keyboard or a fretboard
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer.
--   Follows the chords and scales of Chords and Scales as the song plays, and shows which chord comes next.
-- @provides
--   Song_lib.lua
--   Harmony_lib.lua
--   Key_lib.lua
--   Suite_ui.lua
--   Toggle_lib.lua

local r = reaper
local TITLE = "Chord Display"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local Song = dofile(dir .. "Song_lib.lua")
local K = dofile(dir .. "Key_lib.lua")
local H = Song.H
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, line, dot = U.alpha, U.box, U.label, U.button, U.line, U.dot
local floor, max, min = math.floor, math.max, math.min
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

local SIZES, LARGE = { 128, 104, 84, 68, 54, 44, 35, 28, 22, 17 }, {}
for i, size in ipairs(SIZES) do LARGE[i] = U.font("Funnel Sans SemiBold", size) end
local VIEWS = { { "keys", "Keyboard" }, { "guitar", "Guitar" }, { "bass", "Bass guitar" }, { "none", "Only the names" } }
local STRINGS = { guitar = { 64, 59, 55, 50, 45, 40 }, bass = { 43, 38, 33, 28 } } -- the highest at the top, as a tab has it
local PLAYERS = { { 0, "Concert pitch" }, { 2, "B flat instruments" }, { 9, "E flat instruments" }, { 7, "F instruments" } }
local S = {}
local project = 0

local function get(name, default) local v = r.GetExtState("GraymanChordDisplay", name) return v ~= "" and v or default end
local function set(name, value) r.SetExtState("GraymanChordDisplay", name, tostring(value), true) end
local function later(job) S.later = job end

-- The largest type that fits. Returns the font and the size of the text.
local function fitting(text, w, h)
  for i, f in ipairs(LARGE) do
    local tw, th = U.measure(text, f)
    if tw <= w and th <= h or i == #LARGE then return f, min(tw, w), th end
  end
end
local function moved(c, by) return H.chord((c.root + by) % 12, c.name, c.bass and (c.bass + by) % 12 or nil) end

-- What there is to show at a place: { chord, from, to, next, next_from, key, section, bar, beat, top }
local function look()
  project = r.EnumProjects(-1)
  local song = Song.read(project)
  local playing = r.GetPlayStateEx(project) & 1 == 1
  local place = playing and r.TimeMap2_timeToQN(project, r.GetPlayPositionEx(project)) or Song.cursor(project)
  local now = { playing = playing, place = place, any = #song.chords > 0 }
  local part = not song.chords_off and Song.at(song.chords, place) or nil
  if part then now.chord, now.from, now.to = part, part.from, part.to end
  local stop = math.huge
  if playing and r.GetSetRepeatEx(project, -1) == 1 then
    local a, b = r.GetSet_LoopTimeRange2(project, false, true, 0, 0, false)
    if b > a then
      a, b = r.TimeMap2_timeToQN(project, a), r.TimeMap2_timeToQN(project, b)
      if place < b then stop = b now.again = { from = a, to = b } end
    end
  end
  for _, p in ipairs(song.chords) do
    if p.good and not p.muted and p.from > place + 1e-6 and p.from < stop - 1e-6 and not (part and p.root == part.root and p.name == part.name and p.bass == part.bass) then now.next, now.next_from = p, p.from break end
  end
  if not now.next and now.again then now.next, now.next_from = Song.at(song.chords, now.again.from), now.again.to end
  if now.to and now.next_from and now.next_from < now.to then now.to = now.next_from end
  local scale = Song.at(song.scales, place)
  now.key = scale and scale.key or K.read(project)
  for _, g in ipairs(Song.regions(project)) do if g.from <= place + 1e-4 and g.to > place + 1e-4 then now.section = g end end
  local bar = Song.bars(project, place + 1e-5, place + 2e-5)[1]
  if bar then now.bar, now.top, now.unit, now.beat = bar.number, bar.top, 4 / bar.bottom, floor((place - bar.from) / (4 / bar.bottom) + 1e-4) + 1 end
  return now
end

-- ------------------------------------------------------------ instruments ---

-- How to draw a note of 0 to 11: fill, line, ink, size
local function manner(n, chord, key)
  local what = get("show", "both")
  local in_chord = chord and H.chord_notes(chord) >> n & 1 == 1
  if in_chord and what ~= "scale" then
    if n == chord.root then return C.accent, C.accent, C.workspace, 1 end
    return C.accent_dark, C.accent, C.text, 1
  end
  if key and what ~= "chord" and H.has(key, n) then return 0x24384EFF, C.blue, C.blue, what == "scale" and 1 or .78 end
end
local function name_of(n, chord, key)
  if get("names", "notes") == "steps" and chord then return H.step(chord, n) end
  return chord and H.spell_in(chord, n, key) or H.spell(n, key)
end
local function note_mark(x, y, size, n, chord, key)
  local fill, edge, ink, by = manner(n, chord, key)
  if not fill then return end
  local radius = size * by
  local f = radius >= 12 and F.bold or F.small
  local text = name_of(n, chord, key)
  local tw, th = U.measure(text, f)
  if tw > radius * 2 - 6 and f == F.bold then f = F.small tw, th = U.measure(text, f) end
  local half = min(max(radius, tw / 2 + 4), size * 1.15) -- a longer name gets a wider mark
  box(x - half, y - radius, half * 2, radius * 2, fill, edge, radius)
  if tw <= half * 2 then label(x - tw / 2, y - th / 2, text, f, ink) end
end
local BLACK = { [1] = true, [3] = true, [6] = true, [8] = true, [10] = true }
local function keyboard(x, y, w, h, chord, key)
  local count = max(14, min(28, floor(w / 42 / 7 + .5) * 7))
  local wide = w / count
  local low = count >= 28 and 48 or count >= 21 and 48 or 60
  local at, p, blacks = 0, low, {}
  while at < count do
    if BLACK[p % 12] then blacks[#blacks + 1] = { p, x + at * wide }
    else
      box(x + at * wide + 1, y, wide - 2, h, 0xC9D0DBFF, nil, 4)
      at = at + 1
    end
    p = p + 1
  end
  local size = min(wide * .42, 17)
  at, p = 0, low
  while at < count do
    if not BLACK[p % 12] then note_mark(x + (at + .5) * wide, y + h - size - 7, size, p % 12, chord, key) at = at + 1 end
    p = p + 1
  end
  for _, b in ipairs(blacks) do
    local bw = wide * .64
    box(b[2] - bw / 2, y - 1, bw, h * .6, 0x232935FF, C.border, 3)
  end
  for _, b in ipairs(blacks) do note_mark(b[2], y + h * .6 - min(wide * .36, 15) - 6, min(wide * .36, 15), b[1] % 12, chord, key) end
end
local function fretboard(x, y, w, h, chord, key, strings)
  local frets = w > 1000 and 17 or w > 700 and 15 or 12
  local open, numbers = 34, 16
  h = h - numbers
  local each, fret = h / #strings, (w - open) / frets
  box(x + open, y + each * .1, w - open, h - each * .2, 0x2A2421FF, nil, 4)
  for n = 0, frets do line(x + open + n * fret, y + each * .1, x + open + n * fret, y + h - each * .1, n == 0 and C.muted or C.border, n == 0 and 4 or 1.2) end
  for _, n in ipairs { 3, 5, 7, 9, 12, 15, 17 } do if n <= frets then
    local cx = x + open + (n - .5) * fret
    if n == 12 then dot(cx, y + h / 2 - each, 4, 0x4A423DFF) dot(cx, y + h / 2 + each, 4, 0x4A423DFF) else dot(cx, y + h / 2, 4, 0x4A423DFF) end
    label(cx - 20, y + h + 1, tostring(n), F.small, C.dim, 40, "centre")
  end end
  for i, pitch in ipairs(strings) do line(x + open, y + (i - .5) * each, x + w, y + (i - .5) * each, 0x8C8379FF, .8 + i * .25) end
  local size = min(each * .46, fret * .42, 16)
  for i, pitch in ipairs(strings) do
    for n = 0, frets do note_mark(n == 0 and x + open / 2 - 2 or x + open + (n - .5) * fret, y + (i - .5) * each, size, (pitch + n + S.by) % 12, chord, key) end
  end
end

-- ---------------------------------------------------------------- window ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8) ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function entry(text, name, value, default) if ImGui.MenuItem(ctx, text, nil, get(name, default) == tostring(value)) then set(name, value) end end
local function options()
  for _, v in ipairs(VIEWS) do entry(v[2], "view", v[1], "keys") end
  ImGui.Separator(ctx)
  entry("Chord and scale notes", "show", "both", "both") entry("Only the chord's notes", "show", "chord", "both") entry("Only the scale's notes", "show", "scale", "both")
  ImGui.Separator(ctx)
  entry("Names of the notes", "names", "notes", "notes") entry("Steps of the chord, such as b7", "names", "steps", "notes")
  ImGui.Separator(ctx)
  for _, p in ipairs(PLAYERS) do entry(p[2], "pitch", p[1], "0") end
  ImGui.Separator(ctx)
  local top = get("top", "0") == "1"
  if ImGui.MenuItem(ctx, "Stay in front of other windows", nil, top) then set("top", top and 0 or 1) end
end
local function window(w, h)
  local now = look()
  S.by = tonumber(get("pitch", "0")) or 0
  local chord, after = now.chord and moved(now.chord, S.by), now.next and moved(now.next, S.by)
  local key = now.key and { root = (now.key.root + S.by) % 12, mask = now.key.mask, flats = now.key.flats }
  -- The line at the top: where we are, and what to show
  if button("options", w - 12 - 76, 10, 76, 24, "Options") then ImGui.OpenPopup(ctx, "options") end
  popup("options", options)
  local x = 16
  if now.section then
    local name = now.section.name
    local nw = min(200, U.measure(name, F.bold) + 20)
    box(x, 10, nw, 24, alpha(now.section.colour or C.dim, .4), alpha(now.section.colour or C.dim, .8), 5) label(x + 10, 14, name, F.bold, C.text, nw - 16)
    x = x + nw + 12
  end
  if now.any and now.bar then label(x, 15, "Bar " .. now.bar .. (S.by ~= 0 and "   -   for " .. ({ [2] = "B flat", [9] = "E flat", [7] = "F" })[S.by] .. " instruments" or ""), F.small, C.muted, w - x - 100) end
  if not now.any then
    label(0, h / 2 - 40, "No chords in this project yet", F.title, C.text, w, "centre")
    label(0, h / 2 - 12, "Load a song, or write chords of your own.", F.small, C.muted, w, "centre")
    if button("songs", w / 2 - 158, h / 2 + 16, 150, 30, "Song Library", "accent") then later(function() U.open_script(dir .. "Song_Library.lua") end) end
    if button("write", w / 2 + 8, h / 2 + 16, 150, 30, "Chords and Scales") then later(function() U.open_script(dir .. "Chords_and_Scales.lua") end) end
    return
  end
  local view = get("view", "keys")
  local low = view == "none" and 0 or max(84, min(h * .44, view == "keys" and 220 or 260, w * .3))
  if h - low < 170 then low = max(0, h - 170) end
  if low < 60 then low = 0 end
  local room = h - 44 - low - (low > 0 and 14 or 10)
  -- The chord, its notes and the scale
  local side = after and max(110, w * .27) or 0
  local wide = w - 32 - side
  local big = room > 190 -- room for larger words below the chord too
  local words = big and 66 or 42
  local text = chord and H.chord_name(chord, key) or "-"
  local f, _, th = fitting(text, wide, room - words - 12)
  if text ~= S.text then S.text, S.changed = text, r.time_precise() end
  local fresh = now.playing and max(0, 1 - (r.time_precise() - (S.changed or 0)) / .35) or 0
  if fresh > 0 then box(10, 42, wide + 8, room - 4, alpha(C.accent, .14 * fresh), nil, 8) end
  local top = 44 + (room - words - 12 - th) / 2
  label(18, top, text, f, chord and C.text or C.dim)
  local y = 44 + room - words - 4
  if chord then
    local tones = {}
    for n = 0, 11 do local m = (chord.root + n) % 12 if H.notes(chord) >> m & 1 == 1 then tones[#tones + 1] = H.spell_in(chord, m, key) end end
    label(20, y, table.concat(tones, "  "), big and LARGE[9] or F.bold, C.accent, wide)
  end
  if key then
    local name, out = H.scale_name(key), {}
    if chord then for n = 0, 11 do if H.chord_notes(chord) >> n & 1 == 1 and not H.has(key, n) then out[#out + 1] = H.spell_in(chord, n, key) end end end
    local words_font = big and LARGE[9] or F.bold
    label(20, y + (big and 29 or 19), name, words_font, C.blue, wide)
    local nw = U.measure(name, words_font)
    if #out > 0 and nw < wide - 40 then label(20 + nw + 12, y + (big and 34 or 19), "with " .. table.concat(out, " and "), F.bold, C.warning, wide - nw - 12) end
  end
  -- What comes next, and how long that takes
  if after then
    local sx = w - side - 4
    line(sx, 50, sx, 44 + room - 6, C.hairline, 1)
    label(sx + 16, 48, "Next", F.small, C.dim)
    local name = H.chord_name(after, key)
    local g = fitting(name, side - 32, max(24, room * .4))
    label(sx + 16, 66, name, g, C.muted, side - 24)
    local left = now.next_from - now.place
    local unit = now.unit or 1
    local beats = math.ceil(left / unit - 1e-3)
    label(sx + 16, 44 + room - 22, beats > 16 and "in " .. math.ceil(beats / (now.top or 4)) .. " bars" or beats == 1 and "in 1 beat" or "in " .. beats .. " beats", F.small, beats <= 1 and now.playing and C.warning or C.dim, side - 24)
  end
  -- The beats of the chord, filling up
  if chord then
    local unit = now.unit or 1
    local count = floor((now.to - now.from) / unit + .5)
    if count >= 1 and count <= 32 then
      local each = (wide - 10) / count
      for i = 0, count - 1 do
        local part = max(0, min(1, (now.place - now.from) / unit - i))
        box(20 + i * each, 44 + room - 4, each - 4, 4, C.control, nil, 2)
        if part > 0 then box(20 + i * each, 44 + room - 4, max(2, (each - 4) * (now.playing and part or 1)), 4, C.accent, nil, 2) end
      end
    end
  end
  if low > 0 then
    local by = h - low - 4
    if view == "keys" then keyboard(14, by, w - 28, low - 8, chord, key) else fretboard(14, by, w - 28, low - 4, chord, key, STRINGS[view]) end
  end
end
local function keys()
  if not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) or ImGui.IsPopupOpen(ctx, "", ImGui.PopupFlags_AnyPopup) then return end
  if ImGui.IsKeyPressed(ctx, ImGui.Key_Space, false) then later(function() r.Main_OnCommandEx(40044, 0, project) end) end
end

local function loop()
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 820, 460, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 380, 210, 6000, 4000)
  local flags = ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse | (get("top", "0") == "1" and ImGui.WindowFlags_TopMost or 0)
  local visible, open = ImGui.Begin(ctx, TITLE, true, flags)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    keys()
    ImGui.End(ctx)
  end
  U.pop_style()
  if S.later then local job = S.later S.later = nil job() end
  if DISPLAY_PROBE then DISPLAY_PROBE(S, { look = look, H = H, set = set }) end
  if open then r.defer(loop) end
end
r.defer(loop)
