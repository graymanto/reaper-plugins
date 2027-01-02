-- @description Song Library: the chords of existing songs, loaded into the project as a backing track
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer.
--   Reads songs that people share in the format of iReal Pro. Finds them, shows the chart, and writes the chords, scales, sections, tempo and time signature into the project, in any key.
--   Rhythm Patterns can play the chords and the bass.
-- @provides
--   Song_lib.lua
--   Songbook_lib.lua
--   iReal_lib.lua
--   Backing_lib.lua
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
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip, line, dot = U.alpha, U.box, U.label, U.button, U.area, U.tip, U.line, U.dot
local floor, max, min = math.floor, math.max, math.min
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)

local ROW, OPTIONS = 46, 152
local FORUM = "https://forums.irealpro.com"
local songs, mine = B.load_songs()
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
local function load()
  local song, p = S.song, played()
  local from, _, before = place_from()
  local want = { chords = on("chords", true), bass = on("bass", true), drums = on("drums", true) }
  local problem
  if not before then S.key_before = K.read(project) or false end
  B.place(project, song, p, { from = from, tempo = sets_tempo() and S.tempo or nil, regions = on("regions", true), by = S.by, choruses = S.choruses, also = function()
    if p.key then K.write(project, p.key) end
    problem = A.set(project, song, p, from, want)
  end })
  S.keys[project] = S.keys[project] or {}
  S.keys[project][song.id .. " " .. S.by] = p.key
  S.known = song.id .. " " .. S.by
  local m = of(song)
  m.count, m.last, m.by, m.tempo, m.choruses = (m.count or 0) + 1, os.time(), S.by ~= 0 and S.by or nil, S.tempo ~= B.tempo_of(song) and S.tempo or nil, S.choruses
  choose("choruses", S.choruses)
  keep_mine()
  if S.order == "used" then S.stale = true end
  if problem then say(problem .. ". The chords are in the project, without players.", true) else say("Loaded " .. song.title .. ". Space plays it.") end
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
  label(bx, cy + 6, "Players", F.small, C.muted) bx = bx + U.measure("Players", F.small) + 8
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
    if S.song and (hit("Enter") or hit("KeypadEnter")) then later(load) end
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
  S.typing = false
  if #songs == 0 then no_songs(w, h) keys() return end
  local side = floor(max(320, min(440, w * .34)))
  browser(14, 72, side, h - 86)
  local x = 14 + side + 12
  local wide = w - 14 - x
  if S.song then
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
  if S.fetch then S.fetch[2] = S.fetch[2] - 1 if S.fetch[2] <= 0 then local address = S.fetch[1] S.fetch, S.busy = nil, nil fetch(address) end end
  if BOOK_PROBE then BOOK_PROBE(S, { B = B, A = A, I = I, H = H, K = K, Song = Song, ctx = ctx, screen = U.screen, songs = function() return songs end, mine = function() return mine end, add_text = add_text, add_files = add_files, pick = pick, load = load, fetch = fetch }) end
  if open then r.defer(loop) end
end
r.defer(loop)
