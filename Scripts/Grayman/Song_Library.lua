-- @description Song Library: the chords of existing songs, loaded into the project as a backing track
-- @author Graham
-- @version 0.3
-- @about
--   Requires ReaImGui 0.9 or newer.
--   Reads songs that people share in the format of iReal Pro. Finds them, shows the chart, and writes the chords, scales, sections, tempo and time signature into the project, in any key.
--   Rhythm Patterns can play the chords and the bass.
-- @provides
--   Song_lib.lua
--   Songbook_lib.lua
--   iReal_lib.lua
--   Backing_lib.lua
--   Bands_lib.lua
--   Harmony_lib.lua
--   Key_lib.lua
--   Suite_ui.lua
--   Toggle_lib.lua

local r = reaper
local TITLE = "Song Library"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local Song = dofile(dir .. "Song_lib.lua")
local K = dofile(dir .. "Key_lib.lua")
local H = Song.H
local I = dofile(dir .. "iReal_lib.lua")(H)
local B = dofile(dir .. "Songbook_lib.lua")(Song, I)
local A = dofile(dir .. "Backing_lib.lua")(Song)
local N = dofile(dir .. "Bands_lib.lua")(B)
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip, line, dot = U.alpha, U.box, U.label, U.button, U.area, U.tip, U.line, U.dot
local floor, max, min, abs = math.floor, math.max, math.min, math.abs
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

local ROW, OPTIONS = 46, 152
local FORUM = "https://forums.irealpro.com"
local songs, mine = B.load_songs()
local bands = N.load()
local S = { search = "", order = "name", said = 0, by = 0, keys = {} } -- keys: the project key that went with each song loaded
local project = r.EnumProjects(-1)

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end
local function later(job) S.later = job end
local function on(name, default) local v = r.GetExtState("GraymanSongLibrary", name) if v == "" then return default end return v == "1" end
local function choose(name, value) r.SetExtState("GraymanSongLibrary", name, type(value) == "boolean" and (value and "1" or "0") or tostring(value), true) end
local function count(n, one, many) return (n >= 1000 and ("%d,%03d"):format(n // 1000, n % 1000) or ("%d"):format(n)) .. " " .. (n == 1 and one or many or one .. "s") end
local function of(song) mine[song.id] = mine[song.id] or {} return mine[song.id] end
local function keep_mine() if not B.save_mine(mine) then say("Your favourites couldn't be saved", true) end end

-- -------------------------------------------------------------- the songs ---

local function refresh()
  local key = table.concat({ S.search, S.style or "", S.key or "", S.list_name or "", S.only and "1" or "", S.order }, "\n")
  if key == S.list_key and not S.stale then return end
  if key ~= S.list_key then S.top = true end
  S.list_key, S.stale = key, nil
  S.list = B.find(songs, { search = S.search, style = S.style, key = S.key, list = S.list_name, favourites = S.only, order = S.order }, mine)
end
local function regroup() -- what there is to choose from
  for name, field in pairs { styles = "style", keys = "key", lists = "list" } do
    local n, out = {}, {}
    for _, s in ipairs(songs) do local v = s[field] if v and v ~= "" then n[v] = (n[v] or 0) + 1 end end
    for v, c in pairs(n) do out[#out + 1] = { v, c } end
    if name == "keys" then table.sort(out, function(a, b) local x, y = H.read_scale(a[1]), H.read_scale(b[1]) if x.mask ~= y.mask then return x.mask > y.mask end return x.root < y.root end)
    else table.sort(out, function(a, b) if a[2] ~= b[2] then return a[2] > b[2] end return a[1] < b[1] end) end
    S[name] = out
  end
  S.stale = true
end
local function pick(song)
  if S.song == song then return end
  local m = mine[song.id] or {}
  S.song, S.chart, S.chart_top = song, I.chart(song.music), true
  S.by = m.by or 0
  S.tempo = m.tempo or B.tempo_of(song)
  S.choruses = m.choruses or song.choruses > 0 and song.choruses or tonumber(r.GetExtState("GraymanSongLibrary", "choruses")) or 3
  S.played = nil
end
local function scales_mode() local v = r.GetExtState("GraymanSongLibrary", "scales") return v ~= "" and v or "key" end
local function played()
  S.played = S.played or B.arrange(S.song, { by = S.by, choruses = S.choruses, scales = scales_mode() })
  return S.played
end
local function index_of(song) for n, s in ipairs(S.list) do if s == song then return n end end end
local function step_row(by)
  local s = S.list[max(1, min(#S.list, (index_of(S.song) or 0) + by))]
  if s then pick(s) S.show = true end
end
local function star(song)
  local m = of(song)
  m.favourite = not m.favourite or nil
  keep_mine()
  S.stale = true
end
local function keep_songs()
  regroup()
  if not B.save_songs(songs) then say("The songs couldn't be saved", true) return false end
  return true
end
local function take_out(which, words) -- which(song) says whether it goes
  local stay, gone = {}, {}
  for _, s in ipairs(songs) do if which(s) then gone[#gone + 1] = s else stay[#stay + 1] = s end end
  songs, S.gone = stay, { list = gone, words = words }
  if S.song and which(S.song) then S.song = nil end
  if S.list_name then S.list_name = nil end
  if keep_songs() then say("Removed " .. words .. ". Add songs can put it back.") end
end
local function put_back()
  for _, s in ipairs(S.gone.list) do songs[#songs + 1] = s end
  say("Put back " .. S.gone.words)
  S.gone = nil
  keep_songs()
end

-- -------------------------------------------------------------- importing ---

local function add_text(text, from)
  local found = I.read(text)
  if #found == 0 then say("There are no iReal Pro songs in " .. from, true) return end
  local new, old = B.add(songs, found, os.time())
  if new > 0 and not keep_songs() then return end
  S.order, S.search, S.style, S.key, S.list_name, S.only = S.order, "", nil, nil, nil, nil
  say(new == 0 and (old == 1 and "You already have this song" or "You already have all of these songs") or "Added " .. count(new, "song") .. (old > 0 and ", and left out " .. count(old, "copy", "copies") or ""))
  if new > 0 and new <= 30 then refresh() pick(found[1]) S.show = true end
end
local function read_file(path) local f = io.open(path, "rb") if not f then return nil end local t = f:read("a") f:close() return t end
local function add_files(paths)
  local texts = {}
  for _, p in ipairs(paths) do texts[#texts + 1] = read_file(p) end
  if #texts == 0 then say("This file can't be opened", true) return end
  add_text(table.concat(texts, "\n"), #paths == 1 and "this file" or "these files")
end
local function choose_file()
  local ok, path = r.GetUserFileNameForRead("", "Choose a web page or text with iReal Pro links", "")
  if ok then add_files { path } end
end
local function fetch(address) -- only from a button
  r.RecursiveCreateDirectory(B.FOLDER, 0)
  local file = B.FOLDER .. "/page.tmp"
  os.remove(file)
  local curl = r.GetOS():find("Win") and "curl.exe" or "/usr/bin/curl"
  local answer = r.ExecProcess(('%s -sSLf --proto =http,https --proto-redir =http,https --max-time 25 --max-filesize 50000000 -o "%s" "%s"'):format(curl, file, address), 30000)
  local text = read_file(file)
  os.remove(file)
  if not answer or answer:match("^(%-?%d+)") ~= "0" or not text then say("That page couldn't be opened. Save it in your browser, and choose the file.", true) return end
  add_text(text, "that page")
end
local function paste()
  local text = ImGui.GetClipboardText(ctx) or ""
  local address = text:match("^%s*(https?://%S+)%s*$")
  if text:find("ireal%a*://") then add_text(text, "what you copied")
  elseif address and not address:find("[^%w%-%._~:/%?#%[%]@!&%(%)%*%+,;=%%]") then
    S.busy = "Opening the page"
    later(function() S.fetch = { address, 3 } end) -- once the window says so
  else say("Copy iReal Pro links, or the address of a page that has them, and press this again", true) end
end

-- ------------------------------------------------------------ the project ---

local function place_from()
  local before = B.placed(project)
  local where = S.where or before and before.from > 0 and "last" or "start"
  if where == "last" and not before then where = "start" end
  return where == "cursor" and B.bar_at(project, Song.cursor(project)) or where == "last" and before.from or 0, where, before
end
local function sets_tempo() if S.set_tempo ~= nil then return S.set_tempo end return S.alone end
local function part_tracks() local t = {} for _, q in ipairs(A.PARTS) do t[q] = A.track(project, q) end return t end
local function band_for(song) return S.band and N.find(bands, S.band) or N.for_style(bands, A.style_of(song, played())) end
local function keep_bands() if not N.save(bands) then say("The bands couldn't be saved", true) return false end return true end
local PART_NAMES = { chords = "Piano", bass = "Bass", drums = "Drums" }
local function limits() return on("limiter", true) end
local function load()
  local song, p = S.song, played()
  local from, _, before = place_from()
  local want = { chords = on("chords", true), bass = on("bass", true), drums = on("drums", true) }
  local problem, own, band = nil, {}, band_for(song)
  if not before then S.key_before = K.read(project) or false end
  B.place(project, song, p, { from = from, tempo = sets_tempo() and S.tempo or nil, regions = on("regions", true), by = S.by, choruses = S.choruses, also = function()
    if p.key then K.write(project, p.key) end
    problem = A.set(project, song, p, from, want, function(track, part)
      local ok, why = N.give(project, track, part, band)
      if not ok then own[#own + 1] = PART_NAMES[part]:lower() end
      return ok, why
    end)
    if limits() and (want.chords or want.bass or want.drums) and S.alone then N.limit(project) end
  end })
  S.keys[project] = S.keys[project] or {}
  S.keys[project][song.id .. " " .. S.by] = p.key
  S.known = song.id .. " " .. S.by
  local m = of(song)
  m.count, m.last, m.by, m.tempo, m.choruses = (m.count or 0) + 1, os.time(), S.by ~= 0 and S.by or nil, S.tempo ~= B.tempo_of(song) and S.tempo or nil, S.choruses
  choose("choruses", S.choruses)
  keep_mine()
  if S.order == "used" then S.stale = true end
  if problem then say(problem, true) else say("Loaded " .. song.title .. (#own > 0 and ". Your own sounds stay on the " .. table.concat(own, " and ") .. "." or ". Space plays it.")) end
  if r.GetPlayStateEx(project) == 0 then r.SetEditCurPos2(project, r.TimeMap2_QNToTime(project, from), true, false) end
end
local function toggle_play() r.Main_OnCommandEx(40044, 0, project) end
local function look() -- at the project, when it has changed
  local now = r.EnumProjects(-1)
  if now ~= project then project, S.seen, S.set_tempo, S.where, S.known, S.key_before = now, nil, nil, nil, nil, nil end
  local changed = r.GetProjectStateChangeCount(project)
  if changed == S.seen then return end
  S.seen, S.placed, S.alone = changed, B.placed(project), B.alone(project)
  local is = S.placed and S.placed.id .. " " .. S.placed.by or ""
  if S.known and S.known ~= is then -- an undo or redo, which leaves the project's key as it is
    local key = S.placed and (S.keys[project] or {})[is]
    if not S.placed and S.key_before ~= nil then key = S.key_before end
    if key then K.write(project, key) elseif key == false then K.clear(project) end
    S.seen = r.GetProjectStateChangeCount(project)
  end
  S.known = is
  S.in_song = nil
  if S.placed then
    for _, s in ipairs(songs) do if s.id == S.placed.id then S.in_song = s break end end
    if S.in_song and not S.song then pick(S.in_song) S.show = true end
    if S.in_song then S.in_bars = I.play(I.chart(S.in_song.music), { choruses = S.placed.choruses, by = 0 }).bars end
  end
end
-- The bar that is playing, as its number in what was loaded
local function playing_bar()
  if not S.in_song or S.in_song ~= S.song or r.GetPlayStateEx(project) & 1 == 0 then return nil end
  local at = r.TimeMap2_timeToQN(project, r.GetPlayPositionEx(project)) - S.placed.from
  if at < 0 or at > S.placed.to - S.placed.from then return nil end
  for n, b in ipairs(S.in_bars) do if at < b.to then return n end end
end
local function go_to(index) -- the same bar, in the chorus that is playing or the first one
  local near = playing_bar() or 1
  local found
  for n, b in ipairs(S.in_bars) do if b.index == index and (not found or n <= near) then found = b end end
  if found then r.SetEditCurPos2(project, r.TimeMap2_QNToTime(project, S.placed.from + found.from), true, true) end
end

-- ----------------------------------------------------------------- popups ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function entry(text, action, ticked, enabled) if ImGui.MenuItem(ctx, text, nil, ticked or false, enabled ~= false) then later(action) end end
local function menu_button(id, x, y, w, text, help, contents, kind, h)
  h = h or 26
  if button(id, x, y, w, h, "", kind, help) then ImGui.OpenPopup(ctx, id .. "menu") end
  label(x + 9, y + h / 2 - 7, text, F.small, kind == "accent" and C.accent or C.text, w - 28)
  U.chevron(x + w - 13, y + h / 2, kind == "accent" and C.accent or C.muted)
  popup(id .. "menu", contents)
end
local function open_forum() if r.CF_ShellExecute then r.CF_ShellExecute(FORUM) else ImGui.SetClipboardText(ctx, FORUM) say("Its address is copied. Paste it in your browser.") end end
local function add_menu()
  entry("Choose a file...", choose_file)
  entry("Paste links, or the address of a page", paste)
  ImGui.Separator(ctx)
  entry("Open the iReal Pro forum", open_forum)
  if S.lists and #S.lists > 0 then
    ImGui.Separator(ctx)
    if ImGui.BeginMenu(ctx, "Remove a playlist") then
      for _, l in ipairs(S.lists) do entry(l[1] .. "  (" .. l[2] .. ")", function() take_out(function(s) return s.list == l[1] end, l[1]) end) end
      ImGui.EndMenu(ctx)
    end
  end
  if S.gone then entry("Put back " .. S.gone.words, put_back) end
end
local function star_shape(x, y, size, colour, full)
  local px, py
  for i = 0, 10 do
    local a, d = -math.pi / 2 + i * math.pi / 5, i % 2 == 0 and size or size * .45
    local sx, sy = x + math.cos(a) * d, y + math.sin(a) * d
    if px then line(px, py, sx, sy, colour, 1.4) end
    px, py = sx, sy
  end
  if full then dot(x, y, size * .52, colour) end
end

-- -------------------------------------------------------------- the list ---

local ORDERS = { { "name", "Title" }, { "new", "Newest" }, { "used", "Recent" } }
local function list_row(s, n, y, w)
  ImGui.SetNextItemAllowOverlap(ctx)
  local clicked = area("row" .. n, 6, y, w - 12, ROW - 2)
  local hover = U.row_hovered()
  if clicked then pick(s) end
  if hover and ImGui.IsMouseDoubleClicked(ctx, 0) then pick(s) later(load) end
  if hover and ImGui.IsMouseClicked(ctx, 1) then pick(s) S.open_menu = true end
  local here, fav = S.song == s, mine[s.id] and mine[s.id].favourite
  if here or hover then box(6, y, w - 12, ROW - 2, here and C.accent_dark or C.control, here and alpha(C.accent, .6)) end
  if S.in_song == s then box(9, y + 9, 3, ROW - 20, C.accent, nil, 1.5) end
  local key = s.key:gsub(" major$", ""):gsub(" minor$", "m")
  label(w - 84, y + 15, key, F.small, here and C.accent or C.muted, 40, "right")
  if hover or fav then
    if area("star" .. n, w - 38, y + 9, 26, 26) then later(function() star(s) end) end
    tip(fav and "Take it off your favourites" or "Make it a favourite")
    star_shape(w - 25, y + 22, 6.5, fav and C.warning or C.dim, fav)
  end
  label(20, y + 6, s.title, F.body, here and C.accent or C.text, w - 108)
  label(20, y + 24, s.composer .. (s.composer ~= "" and s.style ~= "" and "  -  " or "") .. s.style, F.small, here and C.muted or C.dim, w - 108)
end
local function browser(x, y, w, h)
  box(x, y, w, h, C.panel, C.border)
  S.search, S.focus = U.search("##search", x + 12, y + 12, w - 24, "Find by title, composer, style or key", S.search, S.focus ~= false)
  S.typing = ImGui.IsItemActive(ctx)
  local gap, bw = 6, (w - 24 - 18) / 4
  local function dropdown(id, n, none, value, list, change, shown)
    menu_button(id, x + 12 + n * (bw + gap), y + 52, bw, shown or value or none, nil, function()
      entry("Any " .. none:lower(), function() change(nil) end, value == nil)
      ImGui.Separator(ctx)
      if ImGui.BeginChild(ctx, id .. "list", 210, min(340, max(1, #list) * 23 + 4)) then
        for _, one in ipairs(list) do if ImGui.Selectable(ctx, one[1] .. "  (" .. one[2] .. ")", value == one[1]) then later(function() change(one[1]) end) S.close_menu = true end end
        ImGui.EndChild(ctx)
      end
      if S.close_menu then S.close_menu = nil ImGui.CloseCurrentPopup(ctx) end
    end, value and "accent" or nil)
  end
  dropdown("style", 0, "Style", S.style, S.styles, function(v) S.style = v end)
  dropdown("key", 1, "Key", S.key, S.keys, function(v) S.key = v end)
  menu_button("only", x + 12 + 2 * (bw + gap), y + 52, bw, S.only and "Favourites" or S.list_name or "All", nil, function()
    entry("All songs", function() S.only, S.list_name = nil, nil end, not S.only and not S.list_name)
    entry("Favourites", function() S.only, S.list_name = true, nil end, S.only)
    if #S.lists > 0 then ImGui.Separator(ctx) ImGui.TextDisabled(ctx, "Playlists") end
    for n, l in ipairs(S.lists) do if n <= 40 then entry(l[1] .. "  (" .. l[2] .. ")##" .. n, function() S.only, S.list_name = nil, l[1] end, S.list_name == l[1]) end end
  end, (S.only or S.list_name) and "accent" or nil)
  local order for _, o in ipairs(ORDERS) do if o[1] == S.order then order = o[2] end end
  menu_button("order", x + 12 + 3 * (bw + gap), y + 52, bw, order, "The order of the list", function() for _, o in ipairs(ORDERS) do entry(o[2], function() S.order = o[1] end, S.order == o[1]) end end)
  refresh()
  local top = y + 88
  local lh = y + h - 26 - top
  if S.top then S.top = nil ImGui.SetNextWindowScroll(ctx, 0, 0) end
  if S.show then
    S.show = nil
    local at = index_of(S.song)
    if at then local ry, sc = (at - 1) * ROW, S.scroll or 0 if ry < sc then ImGui.SetNextWindowScroll(ctx, 0, ry) elseif ry + ROW > sc + lh then ImGui.SetNextWindowScroll(ctx, 0, max(0, ry + ROW - lh)) end end
  end
  U.child("list", x + 1, top, w - 2, lh, function()
    S.scroll = ImGui.GetScrollY(ctx)
    for n = floor(S.scroll // ROW) + 1, min(#S.list, floor((S.scroll + lh) // ROW) + 1) do list_row(S.list[n], n, (n - 1) * ROW, w - 8) end
    if #S.list == 0 then
      label(0, lh / 2 - 30, "Nothing matches", F.body, C.muted, w - 8, "centre")
      label(0, lh / 2 - 8, S.order == "used" and "Songs you load are listed here." or S.only and "A star makes a song a favourite." or "Try fewer words, or other filters.", F.small, C.dim, w - 8, "centre")
    end
    return max(#S.list * ROW, 10)
  end)
  if ImGui.BeginDragDropTarget(ctx) then
    local ok, n = ImGui.AcceptDragDropPayloadFiles(ctx)
    if ok then local paths = {} for i = 0, n - 1 do local got, path = ImGui.GetDragDropPayloadFile(ctx, i) if got then paths[#paths + 1] = path end end later(function() add_files(paths) end) end
    ImGui.EndDragDropTarget(ctx)
  end
  label(x + 14, y + h - 20, #S.list == #songs and count(#songs, "song") or count(#S.list, "song") .. " of " .. count(#songs, ""):gsub("%s+s?$", ""), F.small, C.dim, w - 28)
  if S.open_menu then S.open_menu = nil ImGui.OpenPopup(ctx, "rowmenu") end
  popup("rowmenu", function()
    local s = S.song
    if not s then return end
    entry("Load", load)
    entry("Favourite", function() star(s) end, mine[s.id] and mine[s.id].favourite)
    ImGui.Separator(ctx)
    entry("Remove from the library", function() take_out(function(o) return o == s end, s.title) end)
  end)
end

-- ------------------------------------------------------------- the chart ---

-- The bars in lines of four. A section begins a line, and a second ending goes below the first.
local function rows_of(chart)
  if S.rows_for == chart then return S.rows end
  local rows, row, column, first_ending = {}, nil, 0, 0
  for _, b in ipairs(chart) do
    local new = not row or column >= 4 or b.section or b.ending and b.ending > 1
    if b.ending == 1 or b.ending and new and b.ending < 2 then first_ending = (new and not (b.ending and b.ending > 1)) and 0 or column end
    if new then
      row, column = {}, b.ending and b.ending > 1 and first_ending or 0
      rows[#rows + 1] = row
    end
    row[#row + 1] = { bar = b, column = column }
    column = column + 1
  end
  S.rows_for, S.rows = chart, rows
  return rows
end
local function repeat_dots(x, y, h) dot(x, y + h / 2 - 6, 2, C.muted) dot(x, y + h / 2 + 6, 2, C.muted) end
local LINE, BAR = 66, 42
local function draw_bar(b, x, y, w, key, live, before, scale)
  local ready = S.in_song == S.song
  if ready then
    if area("bar" .. b.index, x, y, w, BAR) then later(function() go_to(b.index) end) end
    if ImGui.IsItemHovered(ctx) then box(x + 1, y, w - 2, BAR, C.control, nil, 3) end
  end
  if live then box(x + 1, y, w - 2, BAR, C.accent_dark, alpha(C.accent, .6), 3) end
  line(x, y, x, y + BAR, b.start and C.muted or C.border, b.start and 2.5 or 1)
  line(x + w, y, x + w, y + BAR, (b.stop or b.double) and C.muted or C.border, b.stop and 2.5 or 1)
  if b.double and not b.stop then line(x + w - 4, y, x + w - 4, y + BAR, C.muted, 1) end
  if b.start then repeat_dots(x + 6, y, BAR) end
  if b.stop then repeat_dots(x + w - 6, y, BAR) end
  -- above it: its ending, a new time signature, signs and words, and where a scale begins
  local words = {}
  if not before or before.top ~= b.top or before.bottom ~= b.bottom then words[#words + 1] = b.top .. "/" .. b.bottom end
  if b.segno then words[#words + 1] = "Sign" end
  if b.coda then words[#words + 1] = "Coda" end
  if b.tocoda then words[#words + 1] = "To coda" end
  if b.fine and not (b.text or ""):lower():find("fine") then words[#words + 1] = "Fine" end
  if b.last then words[#words + 1] = "End, last time" end
  if b.text then words[#words + 1] = b.text end
  local left = x + 3
  if b.ending then line(x + 1, y - 17, x + w - 6, y - 17, C.dim, 1) line(x + 1, y - 17, x + 1, y - 4, C.dim, 1) label(x + 6, y - 15, b.ending .. ".", F.small, C.muted) left = x + 22 end
  local said = table.concat(words, "  ")
  local room = x + w - 6 - left
  if said ~= "" and room > 12 then said = U.fitted(said, F.small, room) label(left, y - 15, said, F.small, C.warning) left = left + U.measure(said, F.small) + 10 end
  if scale and x + w - 6 - left > 44 then label(left, y - 15, scale, F.small, C.blue, x + w - 6 - left) end
  local pad = b.start and 14 or 9
  local inner = w - pad - (b.stop and 12 or 5)
  if b.same then
    local cx, cy = x + w / 2, y + BAR / 2
    line(cx - 6, cy + 7, cx + 6, cy - 7, C.muted, 2.5) dot(cx - 6, cy - 4, 2, C.muted) dot(cx + 6, cy + 4, 2, C.muted)
    return
  end
  local places = I.places(b)
  if #places == 0 then label(x + pad, y + 11, "/", F.title, C.dim) return end
  local texts, face = {}, F.title
  for i, p in ipairs(places) do
    texts[i] = p.silent and "N.C." or p.root and H.chord_name({ root = (p.root + S.by) % 12, name = p.name, bass = p.bass and (p.bass + S.by) % 12 }, key) or "/" .. H.spell((p.bass or 0) + S.by, key)
    p.x = x + pad + p.beat / b.top * inner
  end
  local function fits(f) for i, p in ipairs(places) do if U.measure(texts[i], f) > (places[i + 1] and places[i + 1].x - 4 or x + w - 5) - p.x then return false end end return true end
  if not fits(face) then face = fits(F.bold) and F.bold or F.small end
  local ty = y + (face == F.title and 10 or face == F.bold and 13 or 14)
  for i, p in ipairs(places) do label(p.x, ty, texts[i], face, p.silent and C.dim or live and C.text or C.text, max(12, (places[i + 1] and places[i + 1].x - 3 or x + w - 3) - p.x)) end
end
local function chart(x, y, w, h)
  box(x, y, w, h, C.panel, C.border)
  local s, p = S.song, played()
  local key = p.key
  local fav = mine[s.id] and mine[s.id].favourite
  if area("starbig", x + w - 40, y + 12, 28, 28) then later(function() star(s) end) end
  tip(fav and "Take it off your favourites" or "Make it a favourite")
  star_shape(x + w - 26, y + 26, 8, fav and C.warning or C.dim, fav)
  label(x + 16, y + 10, s.title, F.title, C.text, w - 70)
  local bars = #p.bars
  local facts = { s.composer, s.style, count(bars, "bar") .. (S.choruses > 1 and " in " .. S.choruses .. " choruses" or "") }
  local seconds = p.to * 60 / S.tempo
  facts[#facts + 1] = ("%d:%02d"):format(seconds // 60, floor(seconds % 60))
  local out = {} for _, f in ipairs(facts) do if f ~= "" then out[#out + 1] = f end end
  label(x + 16, y + 34, table.concat(out, "  -  "), F.small, C.muted, w - 70)
  local rows, live = rows_of(S.chart), playing_bar()
  local at = live and S.in_bars[live].index
  local first = {} -- the scale that begins in each bar, the first time it is played
  do
    local k = 1
    for _, b in ipairs(p.bars) do
      while p.scales[k] and p.scales[k].from < b.to - 1e-6 do if first[b.index] == nil then first[b.index] = p.scales[k].text end k = k + 1 end
      if first[b.index] == nil then first[b.index] = false end
    end
  end
  local top = y + 58
  local lh = y + h - 6 - top
  if S.chart_top then S.chart_top = nil ImGui.SetNextWindowScroll(ctx, 0, 0)
  elseif at and at ~= S.followed then -- keep the bar that plays in view
    for n, row in ipairs(rows) do for _, c in ipairs(row) do if c.bar.index == at then
      local ry, sc = (n - 1) * LINE, S.chart_scroll or 0
      if ry < sc or ry + LINE + 10 > sc + lh then ImGui.SetNextWindowScroll(ctx, 0, max(0, ry - LINE)) end
    end end end
  end
  S.followed = at
  U.child("chart", x + 1, top, w - 2, lh, function()
    S.chart_scroll = ImGui.GetScrollY(ctx)
    local left = 40
    local bw = floor((w - 2 - left - 22) / 4)
    for n, row in ipairs(rows) do
      local ry = (n - 1) * LINE + 22
      if ry + BAR > S.chart_scroll and ry - 22 < S.chart_scroll + lh then
        for _, c in ipairs(row) do
          local b = c.bar
          if b.section then
            local name = #b.section > 2 and b.section:sub(1, 2):upper() == b.section and b.section or b.section
            local short = #name > 1
            box(10, ry + 9, 24, 24, C.raised, C.border, 4) label(10, ry + (short and 14 or 12), short and ({ Intro = "In", Verse = "V" })[name] or name, short and F.small or F.bold, C.text, 24, "centre")
          end
          draw_bar(b, left + c.column * bw, ry, bw, key, at == b.index, S.chart[b.index - 1], first[b.index] or nil)
        end
      end
    end
    return #rows * LINE + 14
  end)
end

-- ------------------------------------------------------------ the options ---

local function move_by(by)
  by = (by + 5) % 12 - 5
  S.by, S.played = by, nil
end
local function options(x, y, w, h)
  box(x, y, w, h, C.panel, C.border)
  local s, p = S.song, played()
  local cx, cy = x + 14, y + 14
  local key = p.key
  if button("down", cx, cy, 26, 26, "-", nil, "Down a semitone", key ~= nil) then move_by(S.by - 1) end
  menu_button("keymenu", cx + 30, cy, 104, key and H.scale_name(key) or "No key", "The key to load it in. Its own key is " .. (s.key ~= "" and s.key or "not known") .. ".", function()
    for n = -5, 6 do
      local k = B.moved_key(s, n)
      if k then entry(H.scale_name(k) .. (n == 0 and "  (its own)" or ("  (%+d)"):format(n)), function() move_by(n) end, n == S.by) end
    end
  end, S.by ~= 0 and "accent" or nil)
  if button("up", cx + 138, cy, 26, 26, "+", nil, "Up a semitone", key ~= nil) then move_by(S.by + 1) end
  local rest = x + w - 14 - (cx + 174)
  local each = floor((rest - 16) / 3)
  local sx = cx + 174
  local new, done = U.slider("tempo", sx, cy + 1, each, (S.tempo - 40) / 260, ("%g BPM"):format(S.tempo), (B.tempo_of(s) - 40) / 260, "The tempo. Hold Shift for small steps, and double-click for the song's own or what its style usually has.")
  if new then S.tempo = floor(40 + new * 260 + .5) end
  new = U.slider("choruses", sx + each + 8, cy + 1, each, (S.choruses - 1) / 11, count(S.choruses, "chorus", "choruses"), 2 / 11, "How many times to play the whole form. An intro comes once, and an ending after the last.")
  if new then local n = floor(1 + new * 11 + .5) if n ~= S.choruses then S.choruses, S.played = n, nil end end
  local mode = scales_mode()
  local words = { key = "Scale per key", chord = "Scale per chord", none = "No scales" }
  menu_button("scales", sx + 2 * (each + 8), cy, x + w - 14 - (sx + 2 * (each + 8)), words[mode], "What to write on the Scales track", function()
    local function set(v) return function() choose("scales", v) S.played = nil end end
    entry("One for each key the song passes through", set "key", mode == "key")
    entry("One for each chord, as a soloist might choose", set "chord", mode == "chord")
    entry("No scales", set "none", mode == "none")
  end)
  cy = cy + 38
  local bx = cx
  local function switch(name, text, width, help, value, change, enabled)
    if button(name, bx, cy, width, 26, text, value and "accent" or nil, help, enabled) then change(not value) end
    bx = bx + width + 6
  end
  switch("settempo", "Tempo and time", 120, "Sets the project's tempo and time signature" .. (S.alone and "." or ".\nOff to begin with, because this project has other things in it, which could move."), sets_tempo(), function(v) S.set_tempo = v end)
  switch("regions", "Regions", 62, "Makes a region for each section", on("regions", true), function(v) choose("regions", v) end)
  bx = bx + 8
  local band = band_for(s)
  local wide = x + w - 14 - bx - (58 + 46 + 52 + 18)
  menu_button("band", bx, cy, wide, "Band: " .. band.name, "The instruments that play. " .. (S.band and "Chosen for every style." or "Chosen by the song's style."), function()
    entry("By the song's style", function() S.band = nil end, S.band == nil)
    ImGui.Separator(ctx)
    for n, b in ipairs(bands) do entry(b.name .. "##" .. n, function() S.band = b.id end, S.band == b.id) end
    ImGui.Separator(ctx)
    entry("Limiter on the master", function() choose("limiter", not limits()) end, limits())
    entry("Set up the bands...", function() S.setup = true end)
  end, S.band and "accent" or nil)
  bx = bx + wide + 6
  local can = A.installed(project)
  for _, q in ipairs { { "chords", "Chords", 58, "A track on which Rhythm Patterns plays the chords, in the song's style" }, { "bass", "Bass", 46, "A track on which Rhythm Patterns plays a bass line from the chords" }, { "drums", "Drums", 52, "A track with a simple drum part in the song's style" } } do
    switch(q[1], q[2], q[3], q[1] ~= "drums" and not can and "Needs the Rhythm Patterns plugin" or q[4], on(q[1], true) and (can or q[1] == "drums"), function(v) choose(q[1], v) end, can or q[1] == "drums")
  end
  cy = cy + 38
  line(x + 1, cy - 2, x + w - 1, cy - 2, C.hairline, 1)
  cy = cy + 8
  local from, where, before = place_from()
  local places = { start = "At the start", cursor = "At the cursor", last = "In the last one's place" }
  menu_button("where", cx, cy + 2, 130, places[where], "Where the song goes", function()
    for _, k in ipairs { "start", "cursor", "last" } do if k ~= "last" or before then entry(places[k], function() S.where = k end, where == k) end end
  end)
  local yours, notes = B.in_the_way(project, from, from + p.to), {}
  if before then local old = S.in_song notes[1] = old and "Takes the place of " .. (old == s and "the one there now" or old.title) or "Takes the place of the last song" end
  if yours > 0 then notes[#notes + 1] = (before and "and replaces " or "Replaces ") .. yours .. (yours == 1 and " chord or scale of yours" or " chords and scales of yours") end
  if #notes > 0 then
    local said = table.concat(notes, ", ")
    area("notes", cx + 142, cy, w - 28 - 142 - 200, 30) tip(said .. ".")
    label(cx + 142, cy + 8, said, F.small, yours > 0 and C.warning or C.muted, w - 28 - 142 - 200)
  end
  if button("play", x + w - 14 - 190, cy, 62, 30, r.GetPlayStateEx(project) & 1 == 1 and "Stop" or "Play", nil, "Plays the project (Space)") then later(toggle_play) end
  if button("load", x + w - 14 - 120, cy, 120, 30, "Load", "accent", "Puts the song in the project, as one undo step (Enter)") then later(load) end
end

-- --------------------------------------------------------------- the bands ---

local function moved_words(moved)
  local words = {}
  for _, part in ipairs { "chords", "bass" } do local n = moved[part] if n then words[#words + 1] = ("The %s now plays %s %s, where it can be heard. "):format(PART_NAMES[part]:lower(), abs(n) == 1 and "an octave" or abs(n) .. " octaves", n > 0 and "higher" or "lower") end end
  return table.concat(words)
end
-- The band that a player's sounds are from, if it is one that can be changed
local function owner(part, track)
  local band = N.find(bands, N.band_of(track))
  return band and band.parts[part] and not N.changed(track) and band or nil
end
-- An instrument needs the same notes in every song, so its band keeps them too
local function tune(part, track, t, always)
  Song.edit(project, part == "drums" and "Change the drum notes" or "Move the " .. PART_NAMES[part]:lower() .. " by an octave", function()
    if not N.tune(track, part, t, always) then say("Note_Map.jsfx isn't installed", true) end
  end)
  local band = owner(part, track)
  if band then band.parts[part].octave, band.parts[part].notes = t.octave, not N.usual(t.notes) and t.notes or nil keep_bands() end
end
local function move_octave(part, track, by)
  local t = N.tuning(track, part)
  t.octave = max(-4, min(4, t.octave + by))
  tune(part, track, t, true)
  S.hear = { track, part == "bass" and 33 or 60, 0, 3 }
end
local function save_band()
  local name = (S.new_name or ""):match("^%s*(.-)%s*$")
  local tracks = part_tracks()
  if name == "" then say("Type a name for the band first", true) return end
  local p, moved = S.placed, {}
  Song.edit(project, "Save the band " .. name, function()
    moved = N.fit(project, tracks)
    if p then N.balance(project, tracks, p.from, min(p.to, p.from + 48)) end
    local band = { id = N.new_id(bands), name = name, styles = {}, parts = {} }
    if N.take(project, band, tracks) == 0 then say("There are no players with sounds in this project", true) return end
    bands[#bands + 1] = band
  end)
  if keep_bands() then S.new_name = "" say("Saved " .. name .. ". " .. moved_words(moved) .. "Now choose the styles it plays.") end
end
local function balance()
  local tracks, p, heard, moved = part_tracks(), S.placed, 0, {}
  Song.edit(project, "Balance the players", function() moved = N.fit(project, tracks) heard = N.balance(project, tracks, p.from, min(p.to, p.from + 48)) end)
  for part, track in pairs(tracks) do -- the band keeps it for next time
    local band = owner(part, track)
    if band then local t = N.tuning(track, part) band.parts[part].volume, band.parts[part].octave = r.GetMediaTrackInfo_Value(track, "D_VOL"), t.octave end
  end
  keep_bands()
  say(heard > 0 and "Balanced the players. " .. moved_words(moved) or "There was nothing to hear. Are the players switched on?", heard == 0)
end
local function use_band(band)
  local problem
  Song.edit(project, "Use the band " .. band.name, function() for part, track in pairs(part_tracks()) do local _, why = N.give(project, track, part, band, true) problem = problem or why end end)
  say(problem or "The players now use " .. band.name, problem ~= nil)
end
local function update_band(band)
  local n = 0
  Song.edit(project, "Save the sounds in " .. band.name, function() n = N.take(project, band, part_tracks()) end)
  if n > 0 and keep_bands() then say("Saved the project's sounds and levels in " .. band.name) end
end
local STYLE_HELP = { default = "Plays every style that no other band has", swing = "Swing of any speed, blues, and what isn't known", ballad = "Ballads", waltz = "Waltzes, and swing or ballads in three", bossa = "Bossa nova", latin = "Latin, samba, calypso and afro", funk = "Funk, and even sixteenths", straight = "Pop, rock, soul, folk and even eighths" }
local function band_card(band, x, y, w, any)
  box(x, y, w, 96, C.well, C.border)
  if S.renaming == band.id then
    ImGui.SetCursorScreenPos(ctx, U.screen(x + 10, y + 8)) ImGui.SetNextItemWidth(ctx, 220)
    if S.rename_focus then ImGui.SetKeyboardFocusHere(ctx) S.rename_focus = nil end
    local _, text = ImGui.InputText(ctx, "##rename", S.rename_text)
    S.rename_text = text
    if ImGui.IsItemDeactivated(ctx) then
      S.renaming = nil
      if text:find("%S") and not ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then band.name = text:match("^%s*(.-)%s*$") later(keep_bands) end
    end
  else label(x + 14, y + 10, band.name, F.bold, C.text, w - 290) end
  local words = {}
  for _, part in ipairs(N.PARTS) do local name = band.parts[part] and band.parts[part].name or "Basic"
    if #name > 20 then name = (name:sub(1, 21):match("^(.+)[%s/]") or name:sub(1, 20)) end
    words[#words + 1] = PART_NAMES[part] .. ": " .. name
  end
  label(x + 14, y + 33, band.id == "basic" and "A plain piano, bass and drum kit that work on every computer" or table.concat(words, "   "), F.small, C.muted, w - 28)
  if band.id ~= "basic" then
    menu_button("more" .. band.id, x + w - 82, y + 8, 70, "More", nil, function()
      entry("Rename", function() S.renaming, S.rename_text, S.rename_focus = band.id, band.name, true end)
      entry("Save the project's sounds in it", function() update_band(band) end, false, any)
      ImGui.Separator(ctx)
      entry("Delete", function() N.remove(bands, band) if S.band == band.id then S.band = nil end if keep_bands() then say("Deleted " .. band.name) end end)
    end)
  end
  if button("use" .. band.id, band.id == "basic" and x + w - 102 or x + w - 180, y + 8, 90, 26, "Use it here", nil, "Gives the players in this project the sounds of this band, in place of what they have", any) then later(function() use_band(band) end) end
  local list, bx, has_default = { { "default", "Others" } }, x + 14, false
  for _, b in ipairs(bands) do has_default = has_default or b.default end
  for _, s in ipairs(N.STYLES) do list[#list + 1] = s end
  local cw = floor((w - 28 - 7 * 5) / 8)
  for _, s in ipairs(list) do
    local lit = s[1] == "default" and (band.default or band.id == "basic" and not has_default) or band.styles[s[1]]
    if button("style" .. band.id .. s[1], bx, y + 61, cw, 24, s[2], lit and "accent" or nil, STYLE_HELP[s[1]]) then
      N.assign(bands, band, s[1], not lit)
      later(keep_bands)
    end
    bx = bx + cw + 5
  end
end
local NOTE = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }
local function drum_notes(x, y, w, h, track)
  label(x + 16, y + 10, "Drum notes", F.title, C.text)
  local band = owner("drums", track)
  label(x + 16, y + 34, "Which note of " .. N.sound_of(track) .. " plays each drum", F.small, C.muted, w - 290)
  local t = N.tuning(track, "drums")
  local now = {}
  for i, d in ipairs(N.DRUMS) do now[i] = t.notes and t.notes[i] or d[2] end
  local function change(i, n)
    now[i] = max(-1, min(127, n))
    later(function() tune("drums", track, { octave = t.octave, notes = now }, true) if now[i] >= 0 then S.hear = { track, N.DRUMS[i][2], 9, 3 } end end)
  end
  if button("donedrums", x + w - 84, y + 14, 70, 28, "Back", "accent") then S.drums, S.learn = nil, nil end
  menu_button("copydrums", x + w - 84 - 148, y + 14, 140, "Set them all", nil, function()
    entry("The usual notes", function() tune("drums", track, { octave = t.octave }, true) end)
    for _, b in ipairs(bands) do local q = b.parts.drums if q and q.notes then entry("As in " .. b.name, function() tune("drums", track, { octave = t.octave, notes = { table.unpack(q.notes) } }, true) end) end end
  end)
  if S.learn then -- the next key on a MIDI keyboard
    local i, last = 0, nil
    while i < 64 do
      local n, event = r.MIDI_GetRecentInputEvent(i)
      last = last or n
      if n == 0 or n == S.learn.seen then break end
      if #event >= 3 and event:byte(1) & 0xF0 == 0x90 and event:byte(3) > 0 then change(S.learn.drum, event:byte(2)) S.learn = nil break end
      i = i + 1
    end
    if S.learn then S.learn.seen = last end
  end
  local half, rows = floor(#N.DRUMS / 2 + .5), h - 62 - 40
  U.child("drumlist", x + 1, y + 62, w - 2, rows, function()
    local cw = floor((w - 2 - 30) / 2)
    for i, d in ipairs(N.DRUMS) do
      local cx, cy = 15 + (i > half and cw + 4 or 0), (i - 1) % half * 36 + 2
      label(cx, cy + 6, d[1], F.body, now[i] ~= d[2] and C.accent or C.text, cw - 184)
      local bx = cx + cw - 184
      if button("less" .. i, bx, cy, 26, 28, "-", nil, "The note below, and plays it") then change(i, now[i] - 1) end
      local waits = S.learn and S.learn.drum == i
      if button("note" .. i, bx + 30, cy, 66, 28, waits and "Press..." or now[i] < 0 and "Off" or now[i] .. "  " .. NOTE[now[i] % 12 + 1] .. now[i] // 12 - 1, waits and "accent" or nil, "Click, and press the key for it on your MIDI keyboard") then
        S.learn = not waits and { drum = i, seen = r.MIDI_GetRecentInputEvent(0) } or nil
      end
      if button("more" .. i, bx + 100, cy, 26, 28, "+", nil, "The note above, and plays it") then change(i, now[i] + 1) end
      if button("hear" .. i, bx + 130, cy, 44, 28, "Play", nil, "Hear it", now[i] >= 0) then later(function() if not N.hear(track, d[2], 9) then tune("drums", track, t, true) end S.hear = { track, d[2], 9, 3 } end) end
    end
    return half * 36 + 4
  end)
  label(x + 16, y + h - 28, (band and "Kept in the band " .. band.name .. ". " or "") .. "The manual of a drum instrument lists its notes.", F.small, C.dim, w - 32)
end
local function setup(x, y, w, h)
  box(x, y, w, h, C.panel, C.border)
  if S.drums then
    local track = A.track(project, "drums")
    if track then drum_notes(x, y, w, h, track) return end
    S.drums = nil
  end
  label(x + 16, y + 10, "Bands", F.title, C.text)
  label(x + 16, y + 34, "A band is a piano, a bass and drums. Light up the styles that each one plays.", F.small, C.muted, w - 120)
  if button("donebands", x + w - 84, y + 14, 70, 28, "Done", "accent") then S.setup = nil end
  local tracks = part_tracks()
  local any = next(tracks) ~= nil
  local foot = any and 186 or 84
  local top = y + 62
  U.child("bands", x + 1, top, w - 2, h - 62 - foot, function()
    for n, band in ipairs(bands) do band_card(band, 13, (n - 1) * 106, w - 2 - 30, any) end
    return #bands * 106
  end)
  local by = y + h - foot
  line(x + 1, by, x + w - 1, by, C.hairline, 1)
  label(x + 16, by + 12, "In this project", F.bold, C.text)
  if not any then
    label(x + 16, by + 36, "There are no players yet. Load a song with Chords, Bass or Drums lit, put the instruments you like on their", F.small, C.muted, w - 32)
    label(x + 16, by + 54, "tracks, and come back here to save them as a band.", F.small, C.muted, w - 32)
    return
  end
  for i, part in ipairs(N.PARTS) do
    local track, ry = tracks[part], by + 36 + (i - 1) * 30
    label(x + 16, ry + 5, PART_NAMES[part], F.body, track and C.text or C.dim, 60)
    label(x + 76, ry + 6, track and N.sound_of(track) or "Not in this project", F.small, C.muted, w - 76 - 200)
    if track and part == "drums" then
      if button("drumnotes", x + w - 14 - 150, ry, 150, 26, "Drum notes...", nil, "Which note plays each drum, for instruments that have them in other places") then S.drums = true end
    elseif track then
      local octave = N.tuning(track, part).octave
      label(x + w - 14 - 150, ry + 6, "Octave", F.small, C.muted)
      if button("down" .. part, x + w - 14 - 96, ry, 28, 26, "-", nil, "An octave lower, for this instrument", octave > -4) then later(function() move_octave(part, track, -1) end) end
      label(x + w - 14 - 68, ry + 5, octave > 0 and "+" .. octave or tostring(octave), F.bold, octave ~= 0 and C.accent or C.text, 40, "centre")
      if button("up" .. part, x + w - 14 - 28, ry, 28, 26, "+", nil, "An octave higher, for instruments that are silent or too low", octave < 4) then later(function() move_octave(part, track, 1) end) end
    end
  end
  ImGui.SetCursorScreenPos(ctx, U.screen(x + 14, by + 136))
  ImGui.SetNextItemWidth(ctx, 200)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_FramePadding, 10, 8) ImGui.PushStyleVar(ctx, ImGui.StyleVar_FrameBorderSize, 1)
  local _, text = ImGui.InputTextWithHint(ctx, "##newband", "Name, such as Jazz trio", S.new_name or "")
  ImGui.PopStyleVar(ctx, 2)
  S.new_name, S.typing = text, S.typing or ImGui.IsItemActive(ctx)
  if button("saveband", x + 222, by + 136, 130, 31, "Save as a band", "accent", "Finds the octave where the piano and the bass can be heard, evens out the levels, and keeps the sounds on the players' tracks.\nTo keep levels of your own, move the faders afterwards and choose More > Save the project's sounds in it.", text:find("%S") ~= nil) then later(save_band) end
  if button("balance", x + w - 14 - 120, by + 136, 120, 31, "Balance", nil, "Finds the octave where the piano and the bass can be heard, and sets the players' faders so that none is too loud.\nIt listens without playing anything.", S.placed ~= nil) then later(balance) end
end

local function no_songs(w, h)
  box(14, 72, w - 28, h - 86, C.panel, C.border)
  local x, y = w / 2 - 330, max(96, h / 2 - 150)
  label(x, y, "No songs yet", F.title, C.text, 660, "centre")
  label(x, y + 32, "The library reads songs from iReal Pro, where people share the chords of most standards.", F.body, C.muted, 660, "centre")
  local steps = { { "1", "Find a page or a playlist with iReal Pro songs, such as on their forum." }, { "2", "Copy the page's address, or its irealb:// links. Or save the page as a file." }, { "3", "Press Paste below, choose the file, or drop it here." } }
  for i, s in ipairs(steps) do
    local sy = y + 50 + i * 32
    dot(x + 56, sy + 8, 11, C.accent_dark) label(x + 45, sy, s[1], F.bold, C.accent, 22, "centre")
    label(x + 80, sy, s[2], F.body, C.text, 590)
  end
  local by = y + 196
  if button("paste", x + 110, by, 140, 34, "Paste", "accent", "Reads the links or the address that you copied") then later(paste) end
  if button("file", x + 260, by, 140, 34, "Choose a file...") then later(choose_file) end
  if button("forum", x + 410, by, 140, 34, "Open the forum", nil, FORUM) then later(open_forum) end
  label(x, by + 50, "Songs stay on this computer.", F.small, C.dim, 660, "centre")
  ImGui.SetCursorScreenPos(ctx, U.screen(14, 72)) ImGui.Dummy(ctx, w - 28, h - 86)
  if ImGui.BeginDragDropTarget(ctx) then
    local ok, n = ImGui.AcceptDragDropPayloadFiles(ctx)
    if ok then local paths = {} for i = 0, n - 1 do local got, path = ImGui.GetDragDropPayloadFile(ctx, i) if got then paths[#paths + 1] = path end end later(function() add_files(paths) end) end
    ImGui.EndDragDropTarget(ctx)
  end
end

local function keys()
  if not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) or ImGui.IsPopupOpen(ctx, "", ImGui.PopupFlags_AnyPopup) then return end
  local function hit(name, again) return ImGui.IsKeyPressed(ctx, ImGui["Key_" .. name], again or false) end
  local command, shift = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut), ImGui.IsKeyDown(ctx, ImGui.Mod_Shift)
  if #songs > 0 then
    if hit("DownArrow", true) then step_row(1) elseif hit("UpArrow", true) then step_row(-1) end
    if command and hit("F") then S.focus = true end
    if S.song and not S.setup and (hit("Enter") or hit("KeypadEnter")) then later(load) end
  end
  if S.typing then return end
  if hit("Space") then later(toggle_play)
  elseif command and hit("Z") then later(function() r.Main_OnCommandEx(shift and 40030 or 40029, 0, project) end)
  elseif command and hit("V") then later(paste) end
end

local function window(w, h)
  if S.message and r.time_precise() - S.said > 7 then S.message = nil end
  local note = S.busy or S.message or S.in_song and "Loaded: " .. S.in_song.title .. (S.placed.by ~= 0 and (" (%+d)"):format(S.placed.by) or "") or #songs > 0 and count(#songs, "song") or "The chords of existing songs, for backing tracks"
  U.header(w, "SONG / LIBRARY", note, S.message and S.problem and not S.busy, { 12, 24, 18, 8 })
  menu_button("add", w - 14 - 112, 15, 112, "Add songs", nil, add_menu, nil, 28)
  if button("bands", w - 14 - 112 - 8 - 66, 15, 66, 28, "Bands", S.setup and "accent" or nil, "Which instruments play, for each style") then S.setup = not S.setup or nil end
  if button("display", w - 14 - 112 - 16 - 66 - 72, 15, 72, 28, "Display", nil, "Opens the Chord Display: the chord and scale of the moment, in large type, on a keyboard or a guitar") then later(function() if not U.open_script(dir .. "Chord_Display.lua") then say("The Chord Display isn't installed", true) end end) end
  S.typing = false
  if #songs == 0 and not S.setup then no_songs(w, h) keys() return end
  if #songs == 0 then setup(14, 72, w - 28, h - 86) keys() return end
  local side = floor(max(320, min(440, w * .34)))
  browser(14, 72, side, h - 86)
  local x = 14 + side + 12
  local wide = w - 14 - x
  if S.setup then setup(x, 72, wide, h - 86)
  elseif S.song then
    chart(x, 72, wide, h - 86 - OPTIONS - 10)
    options(x, h - 14 - OPTIONS, wide, OPTIONS)
  else
    box(x, 72, wide, h - 86, C.panel, C.border)
    label(x, h / 2 - 20, "Choose a song to see its chords", F.body, C.muted, wide, "centre")
    label(x, h / 2 + 2, "The arrow keys go through the list, and Enter loads the song.", F.small, C.dim, wide, "centre")
  end
  keys()
end

regroup()
refresh()
local function loop()
  look()
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1120, 740, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 920, 560, 6000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    ImGui.End(ctx)
  end
  U.pop_style()
  if S.later then local job = S.later S.later = nil job() end -- once nothing is being drawn from it any more
  if S.hear then -- once the effect has its settings
    S.hear[4] = S.hear[4] - 1
    if S.hear[4] <= 0 then local q = S.hear S.hear = nil if r.ValidatePtr2(project, q[1], "MediaTrack*") then N.hear(q[1], q[2], q[3]) end end
  end
  if S.fetch then S.fetch[2] = S.fetch[2] - 1 if S.fetch[2] <= 0 then local address = S.fetch[1] S.fetch, S.busy = nil, nil fetch(address) end end
  if BOOK_PROBE then BOOK_PROBE(S, { B = B, A = A, I = I, H = H, K = K, Song = Song, ctx = ctx, screen = U.screen, songs = function() return songs end, mine = function() return mine end, N = N, bands = function() return bands end, setup = { save = save_band, balance = balance, use = use_band }, add_text = add_text, add_files = add_files, pick = pick, load = load, fetch = fetch }) end
  if open then r.defer(loop) end
end
r.defer(loop)
