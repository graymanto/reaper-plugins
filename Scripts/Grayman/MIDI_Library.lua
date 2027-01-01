-- @description MIDI Library: find, hear, tag and use MIDI files
-- @author Graham
-- @version 0.1
-- @about
--   Requires ReaImGui 0.9 or newer, and the SWS extension to play files.
--   Lists your MIDI files with their key, chords and kind, plays them in the project's tempo and key, and drags them into the song.
-- @provides
--   MIDI_lib.lua
--   MIDI_starter.lua
--   MIDI_place.lua
--   Library_lib.lua
--   Browser_lib.lua
--   Key_lib.lua
--   Song_lib.lua
--   Harmony_lib.lua
--   Suite_ui.lua

local r = reaper
local TITLE = "MIDI Library"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local U = dofile(dir .. "Suite_ui.lua")(TITLE)
if not U then return end
local M = dofile(dir .. "MIDI_lib.lua")
local L = dofile(dir .. "Library_lib.lua")(M)
local P = dofile(dir .. "MIDI_place.lua")(M, L.DATA)
local K = dofile(dir .. "Key_lib.lua")
local ImGui, ctx, C, F = U.ImGui, U.ctx, U.C, U.F
local alpha, box, label, button, area, tip, line = U.alpha, U.box, U.label, U.button, U.area, U.tip, U.line
ImGui.SetConfigVar(ctx, ImGui.ConfigVar_Flags, ImGui.ConfigFlags_DockingEnable)
r.set_action_options(1 | 4) -- running it again closes it, and the action shows as on

local SIDE, DETAIL, ROW, NODE = 236, 206, 46, 25
local INK = { chords = C.accent, bass = C.blue, melody = C.warning, arp = 0xB79CF2FF, drums = C.mute, song = C.muted }
local KINDS = { { nil, "All" }, { "chords", "Chords" }, { "bass", "Bass" }, { "melody", "Melodies" }, { "arp", "Arps" }, { "drums", "Drums" }, { "song", "Songs" } }
local ORDERS = { { "best", "Best match" }, { "name", "Name" }, { "new", "Newest" }, { "used", "Last used" }, { "tempo", "Tempo" }, { "length", "Length" } }
local MAJOR, MINOR = 0xAB5, 0x5AD

local folders, set = L.load_folders()
local S = { search = "", order = "best", items = {}, list = {}, picked = {}, open = { [""] = true, ["My library"] = true, ["My library/Starter"] = true }, songs = {}, shift = 0, facts = L.load_facts(), mine = L.load_mine(), project = r.EnumProjects(-1), seen_songs = 0 }
local function on(name, default) if set[name] == nil then return default end return set[name] == "1" end
local function choose(name, value) set[name] = type(value) == "boolean" and (value and "1" or "0") or value L.save_folders(folders, set) end

local function say(text, problem) S.message, S.problem, S.said = text, problem, r.time_precise() end
local function later(job) S.later = job end
local function mine(item) S.mine[item.id] = S.mine[item.id] or { tags = {} } return S.mine[item.id] end
local function keep(items)
  if not L.save_mine(S.mine) then say("Your tags couldn't be saved", true) end
  for _, i in ipairs(items) do L.describe(i, S.mine) end
  S.stale = true
end

-- ----------------------------------------------------------------- loading ---

-- Runs a job a little at a time, so the window never waits.
local function work(job)
  local co = coroutine.create(job)
  return function()
    local start = r.time_precise()
    repeat
      local ok, problem = coroutine.resume(co)
      if not ok then error(debug.traceback(co, problem), 0) end
    until coroutine.status(co) == "dead" or r.time_precise() - start > .012
    return coroutine.status(co) == "dead"
  end
end
local function pause(n) if n % 40 == 0 then coroutine.yield() end end

local function regroup()
  local chosen, by = {}, {}
  for id in pairs(S.picked) do chosen[id] = true end
  local items = L.group(S.entries)
  coroutine.yield()
  for n, i in ipairs(items) do L.describe(i, S.mine) by[i.id] = i pause(n) end
  S.items, S.stale, S.tree = items, true, L.tree(items)
  S.genres, S.tags = L.values(items, function(i) return i.genre end), L.values(items, function(i) return i.tags end)
  S.picked = {}
  for id in pairs(chosen) do if by[id] then S.picked[id] = by[id] end end
  if S.main then S.main = by[S.main.id] or by[S.main.moved or ""] end
  S.away, S.away_size = 0, 0
  for _, e in ipairs(S.entries) do if e.away then S.away, S.away_size = S.away + 1, S.away_size + e.size end end
end
local function take_facts(e, facts) -- what was said about a file while it only had a name goes with it
  local before = e.facts.id
  e.facts, e.read, e.away = facts, true, false
  S.facts[e.path] = facts
  if facts.id and before and S.mine[before] and not S.mine[facts.id] then S.mine[facts.id] = S.mine[before] S.moved = true end
end
local function read_all()
  local waiting = {}
  for _, e in ipairs(S.entries) do if not e.read and not e.away then waiting[#waiting + 1] = e end end
  local shown = r.time_precise()
  for n, e in ipairs(waiting) do
    take_facts(e, L.study(e))
    S.reading = { n, #waiting }
    if r.time_precise() - shown > 4 then regroup() shown = r.time_precise() end
    coroutine.yield()
  end
  S.reading = nil
  if #waiting > 0 then
    L.save_facts(S.facts)
    if S.moved then L.save_mine(S.mine) S.moved = nil end
    regroup()
  end
end
local function scan()
  local lister = L.lister(folders)
  S.job = work(function()
    S.busy = "Looking through your folders"
    local results
    repeat coroutine.yield() results = lister() until results
    local entries, n, seen = {}, 0, {}
    for i, f in ipairs(folders) do
      f.missing = not f.off and not results[i]
      for _, file in ipairs(results[i] or {}) do
        local known = S.facts[file.path]
        if known and not (known.size == file.size and known.date == file.date) then known = nil end
        if not seen[file.path] then seen[file.path] = true entries[#entries + 1] = L.entry(file, f, known) end -- one folder may be inside another
        n = n + 1 pause(n)
      end
    end
    S.entries = entries
    regroup()
    S.busy = nil
    read_all()
    S.loaded = true
  end)
end
local function add_file(path) -- one the library has just written
  for i, f in ipairs(folders) do
    if path:sub(1, #f.path + 1) == f.path .. "/" then
      local data = L.read_file(path)
      if not data then return end
      local e = L.entry({ path = path, size = #data, date = 0, made = os.time() }, f)
      e.facts = L.study(e) e.read = true
      local m = S.mine[e.facts.id]
      if m and #(m.tags or {}) > 0 and #(e.facts.tags or {}) > 0 then -- the same notes were tagged before: both sets of tags count
        m.tags = L.tag_list(table.concat(m.tags, ",") .. "," .. table.concat(e.facts.tags, ",")) L.save_mine(S.mine)
      end
      if S.entries then
        S.entries[#S.entries + 1] = e
        local wanted = e.facts.id
        local before = S.job
        S.job = work(function() if before then while not before() do coroutine.yield() end end regroup() for _, x in ipairs(S.items) do if x.id == wanted then S.picked, S.main, S.show = { [x.id] = x }, x, true end end end)
      end
      return
    end
  end
end
local function make_starter()
  local step = L.make_starter(dofile(dir .. "MIDI_starter.lua")(M))
  local before = S.job
  S.job = work(function()
    if before then while not before() do coroutine.yield() end end
    while true do
      local at, count, why = step()
      S.busy = ("Making the starter library: %d of %d"):format(at, count)
      if why then S.busy = nil say(why, true) return end
      if at >= count then break end
      coroutine.yield()
    end
    choose("starter", "1")
    S.busy = nil
    S.rescan = true
  end)
end

local function song_of(e) -- the notes of a file, kept for a while
  local known = S.songs[e.path]
  if known then known.used = r.time_precise() return known.song, known.why end
  if e.away then return nil, "in iCloud" end
  local ok, song, facts = pcall(L.open, e)
  if not ok then song, facts = nil, "This file is damaged" end
  if S.seen_songs > 400 then S.songs, S.seen_songs = {}, 0 end
  S.songs[e.path], S.seen_songs = { song = song, why = not song and facts or nil, used = r.time_precise() }, S.seen_songs + 1
  return song, not song and facts or nil
end

-- ---------------------------------------------------------- key and playing ---

local function project_key() return on("fit", true) and S.key or nil end
-- The copy that has to move least, and how far
local function best_copy(item)
  local key = project_key()
  local first = item.copies[1]
  if item.kind == "drums" then return first, 0 end
  local best, shift
  for _, e in ipairs(item.copies) do
    if not e.away then
      local song = song_of(e)
      if song and key then
        e.weights = e.weights or M.weights(M.all_notes(song, true))
        local t = M.fit(e.weights, e.facts.key, key)
        if not best or math.abs(t) < math.abs(shift) then best, shift = e, t end
        if shift == 0 then break end
      elseif song then best, shift = e, 0 break end
    end
  end
  return best or first, (shift or 0) + S.shift
end
local function chosen() -- in the order of the list
  local list = {}
  for _, i in ipairs(S.list) do if S.picked[i.id] then list[#list + 1] = i end end
  if #list == 0 and S.main then list[1] = S.main end
  return list
end
local function shaped(item)
  local e, shift = best_copy(item)
  local song, why = song_of(e)
  if not song then return nil, why end
  if #song.parts == 1 and item.kind and item.kind ~= "song" then song.parts[1].kind = item.kind end
  local out = M.shaped(song, shift, S.main == item and S.only and next(S.only) and S.only or nil)
  out.name = item.name
  return out, nil, shift
end

local function listen(role) -- the track it plays through
  local how = set["through_" .. role] or "preview"
  if how == "selected" then
    local t = r.GetSelectedTrack(0, 0)
    if P.has_instrument(t) then return t end
    if not t then say("Select a track with an instrument to listen through it", true) return nil end
    say("The selected track has no instrument, so the preview one plays")
  elseif how == "track" then
    local t = S["track_" .. role] and P.find(S["track_" .. role])
    if t then return t end
  end
  return P.preview_track(role) or P.add_preview(role)
end
local function stop() P.stop() S.playing = nil end
local function play(items)
  if not P.can_play then say("Playing needs the SWS extension. Get it from sws-extension.org", true) return end
  local songs, moved = {}, nil
  for _, i in ipairs(items) do
    local s, why = shaped(i)
    if s then songs[#songs + 1] = s elseif why == "in iCloud" then moved = i else say(why, true) end
  end
  if #songs == 0 then stop() if moved then S.fetch = { moved, r.time_precise() } end return end
  local song = M.layer(songs)
  local need = {}
  for _, p in ipairs(song.parts) do need[p.kind == "drums" and "drums" or "parts"] = true end
  local tracks = {}
  for role in pairs(need) do tracks[role] = listen(role) end
  if P.play(song, tracks, { loop = on("loop", true), tempo = on("own_tempo", false) and items[1].facts.tempo or nil }) then
    S.playing = { items = items, song = song }
  end
end
local function replay() if S.playing then play(S.playing.items) end end
local function toggle_play() -- stops what is chosen, or changes to it
  local list = chosen()
  local same = S.playing and (#list == 0 or #list == #S.playing.items)
  for n, i in ipairs(same and list or {}) do same = same and S.playing.items[n] == i end
  if same then stop() elseif #list > 0 then play(list) end
end
local function several() if on("auto", true) then later(function() local list = chosen() if #list > 0 then play(list) end end) end end -- after adding to what is chosen

local function pick(item, play_it)
  if S.main ~= item then S.only = nil end
  S.picked, S.main, S.anchor = item and { [item.id] = item } or {}, item, item
  if item and play_it and on("auto", true) then later(function() if S.main == item then play { item } end end) end
end

-- Several files go one after another on a track, or each on a track of its own.
local function insert(items, place)
  local at, count, first = place.at, 0, nil
  r.Undo_BeginBlock2(0)
  for _, i in ipairs(items) do
    local song, why = shaped(i)
    if song then
      local through = {}
      for _, role in ipairs { "parts", "drums" } do through[role] = P.preview_track(role) end
      P.insert(song, { track = place.track, at = at }, { name = i.name, spread = on("spread", true) and not (place.track and #items > 1), instrument = not place.track and through or nil })
      if place.track then at = at + song.length end
      count, first = count + 1, first or i.name
      local m = mine(i) m.count, m.last = (m.count or 0) + 1, os.time()
    else say(why == "in iCloud" and i.name .. " is still in iCloud. Click it to bring it down." or why, true) end
  end
  r.Undo_EndBlock2(0, count == 1 and "Insert " .. first or "Insert " .. count .. " MIDI files", -1)
  if count > 0 then keep(items) say(count == 1 and "Inserted " .. first or "Inserted " .. count .. " files") end
end
local function insert_here()
  local items = chosen()
  if #items == 0 then return end
  local track = r.GetSelectedTrack(0, 0)
  if track and (track == P.preview_track("parts") or track == P.preview_track("drums")) then track = nil end
  insert(items, { track = track, at = P.cursor() })
end

local function fetch(entries) -- from iCloud, because the user asked
  local paths = {}
  for _, e in ipairs(entries) do if e.away then paths[#paths + 1] = e.path end end
  if #paths == 0 or S.download then return end
  S.download = { done = L.download(paths), entries = entries, count = #paths }
end

-- ------------------------------------------------------------------ popups ---

local function popup(id, contents)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_WindowPadding, 8, 8)
  ImGui.PushStyleVar(ctx, ImGui.StyleVar_ItemSpacing, 8, 5)
  if ImGui.BeginPopup(ctx, id) then contents() ImGui.EndPopup(ctx) end
  ImGui.PopStyleVar(ctx, 2)
end
local function entry(text, action, ticked, enabled) if ImGui.MenuItem(ctx, text, nil, ticked or false, enabled ~= false) then later(action) end end
local function menu_button(id, x, y, w, text, help, contents, kind)
  if button(id, x, y, w, 26, "", kind, help) then ImGui.OpenPopup(ctx, id .. "menu") end
  label(x + 9, y + 6, text, F.small, kind == "accent" and C.accent or C.text, w - 28)
  U.chevron(x + w - 13, y + 13, kind == "accent" and C.accent or C.muted)
  popup(id .. "menu", contents)
end

local function set_all(items, change) for _, i in ipairs(items) do change(mine(i), i) end keep(items) end
local function own_tags(m, i) -- the tags as the user may change them
  if #m.tags == 0 then for n, t in ipairs(i.tags) do m.tags[n] = t end end
  for n = #m.tags, 1, -1 do if m.tags[n] == "-" then table.remove(m.tags, n) end end
  return m.tags
end
local function has(i, tag) for n, t in ipairs(i.tags) do if t == tag then return n end end end
local function set_tag(items, tag, there)
  set_all(items, function(m, i)
    local tags, at = own_tags(m, i), nil
    for n, t in ipairs(tags) do if t:lower() == tag:lower() then at = n end end
    if there and not at then tags[#tags + 1] = tag elseif not there and at then table.remove(tags, at) end
    if #tags == 0 then tags[1] = "-" end
  end)
  S.tags = L.values(S.items, function(i) return i.tags end)
end
local function edit_tags(items)
  local one = #items == 1
  local ok, text = r.GetUserInputs(one and "Tags for " .. items[1].name or "Add tags to " .. #items .. " files", 1, "With commas between,extrawidth=220,separator=|", one and table.concat(items[1].tags, ", ") or "")
  if not ok then return end
  local list = L.tag_list(text)
  if one then
    set_all(items, function(m) m.tags = #list > 0 and list or { "-" } end)
    S.tags = L.values(S.items, function(i) return i.tags end)
  else for _, t in ipairs(list) do set_tag(items, t, true) end end
end
local function star(items)
  local all = true
  for _, i in ipairs(items) do all = all and S.mine[i.id] and S.mine[i.id].favourite end
  set_all(items, function(m) m.favourite = not all or nil end)
end
local function own(e) return e.path:sub(1, #L.HOME + 1) == L.HOME .. "/" end
local function put_file(from, to) -- never over another file
  if r.file_exists(to) then say("There is already a file with that name there", true) return false end
  r.RecursiveCreateDirectory(to:match("^(.*)/"), 0)
  return true
end
local function move_files(items, folder)
  local count = 0
  for _, i in ipairs(items) do
    local e = i.copies[1]
    local file = e.path:match("[^/]*$")
    local to = L.HOME .. "/" .. folder .. "/" .. file
    if to ~= e.path and put_file(e.path, to) then
      if own(e) then if os.rename(e.path, to) then S.facts[to], S.facts[e.path] = S.facts[e.path], nil count = count + 1 end
      else local data = L.read_file(e.path) if data and L.write_file(to, data) then count = count + 1 end end
    end
  end
  if count > 0 then say(count == 1 and "Done" or count .. " files done") S.rescan = true end
end
local function ask_folder(items)
  local moving = true
  for _, i in ipairs(items) do moving = moving and own(i.copies[1]) end
  local ok, name = r.GetUserInputs((moving and "Move " or "Copy ") .. (#items == 1 and items[1].name or #items .. " files"), 1, "Folder in my library,extrawidth=200,separator=|", "Saved")
  if not ok then return end
  local parts = {}
  for word in name:gmatch("[^/]+") do local p = L.safe(word) if p ~= "" then parts[#parts + 1] = p end end
  if #parts > 0 then move_files(items, table.concat(parts, "/")) end
end
local function rename(i)
  local e = i.copies[1]
  local ok, name = r.GetUserInputs("Rename " .. e.name, 1, "Name,extrawidth=200,separator=|", e.name)
  name = ok and L.safe(name) or ""
  if name == "" or name == e.name then return end
  local to = e.path:match("^(.*/)") .. name .. "." .. e.path:match("[^.]*$")
  if put_file(e.path, to) and os.rename(e.path, to) then S.facts[to], S.facts[e.path] = S.facts[e.path], nil S.rescan = true end
end
local function split(i)
  local song = song_of(i.copies[1])
  if not song then return end
  for n, p in ipairs(song.parts) do
    local name = (p.name ~= "" and p.name or M.NAMES[p.kind]) or "Part"
    local tags = { table.unpack(i.tags) }
    L.save({ parts = { p }, length = song.length, sig = song.sig, tempo = song.tempo, key = i.facts.key, name = name, about = { kind = p.kind, key = p.kind ~= "drums" and i.facts.key or nil, tags = tags } }, ("%s - %d %s"):format(i.name, n, name), "Saved/" .. L.safe(i.name))
  end
  say(("Split into %d files in Saved/%s"):format(#song.parts, i.name)) S.rescan = true
end

local function row_menu()
  local items = chosen()
  local i = items[1]
  if not i then ImGui.CloseCurrentPopup(ctx) return end
  local many, e = #items > 1, i.copies[1]
  ImGui.TextDisabled(ctx, many and #items .. " files" or i.name)
  if #items == 1 and i.away then entry("Bring it down from iCloud", function() fetch(i.copies) end) end
  entry("Insert at the edit cursor", insert_here)
  entry("Insert on new tracks", function() insert(items, { at = P.cursor() }) end)
  entry(many and "Play them together" or "Play", function() play(items) end)
  ImGui.Separator(ctx)
  local all = true for _, x in ipairs(items) do all = all and S.mine[x.id] and S.mine[x.id].favourite end
  entry("Favourite", function() star(items) end, all)
  entry(many and "Add tags..." or "Tags...", function() edit_tags(items) end)
  if S.tags and #S.tags > 0 and ImGui.BeginMenu(ctx, "Tagged") then
    for n = 1, math.min(24, #S.tags) do
      local t, every = S.tags[n][1], true
      for _, x in ipairs(items) do every = every and has(x, t) ~= nil end
      entry(t .. "##tag" .. n, function() set_tag(items, t, not every) end, every)
    end
    ImGui.EndMenu(ctx)
  end
  if ImGui.BeginMenu(ctx, "Kind") then
    for n = 2, #KINDS do local k = KINDS[n] entry(M.NAMES[k[1]], function() set_all(items, function(m) m.kind = k[1] end) for _, x in ipairs(items) do for _, c in ipairs(x.copies) do S.songs[c.path] = nil end end end, not many and i.kind == k[1]) end
    ImGui.EndMenu(ctx)
  end
  if ImGui.BeginMenu(ctx, "Genre") then
    entry("None", function() set_all(items, function(m) m.genre = "none" end) end, not many and not i.genre)
    for _, g in ipairs(L.GENRES) do entry(g, function() set_all(items, function(m) m.genre = g end) end, not many and i.genre == g) end
    ImGui.EndMenu(ctx)
  end
  ImGui.Separator(ctx)
  local mine_all = true for _, x in ipairs(items) do mine_all = mine_all and own(x.copies[1]) end
  entry(mine_all and "Move to a folder..." or "Copy to my library...", function() ask_folder(items) end, false, not i.away)
  if not many then
    if own(e) then entry("Rename...", function() rename(i) end) end
    if (i.facts.parts or 1) > 1 then entry("Split into " .. i.facts.parts .. " files", function() split(i) end) end
    if #i.copies > 1 and ImGui.BeginMenu(ctx, "In " .. #i.copies .. " files") then
      for n = 1, math.min(30, #i.copies) do local c = i.copies[n] entry((c.facts.key and M.key_name(c.facts.key.root, c.facts.key.minor) .. "   " or "") .. c.folder .. "/" .. c.name .. "##copy" .. n, function() if r.CF_LocateInExplorer then r.CF_LocateInExplorer(c.path) end end) end
      ImGui.EndMenu(ctx)
    end
    if r.CF_LocateInExplorer then entry("Show the file", function() r.CF_LocateInExplorer(e.path) end) end
  end
end

-- ------------------------------------------------------------------- notes ---

-- A piano roll. o: small, only (parts shown bright), at (playhead in beats)
local function roll(song, x, y, w, h, shift, o)
  local low, high = 127, 0
  for _, p in ipairs(song.parts) do for _, n in ipairs(p.notes) do low, high = math.min(low, n.pitch), math.max(high, n.pitch) end end
  if high < low then return end
  local least = o.small and 11 or 16
  if high - low < least then local more = least - (high - low) low, high = low - more // 2, high + more - more // 2 end
  local length = math.min(song.length, o.small and 64 or 1e9)
  local each, tall = w / length, h / (high - low + 1)
  local d = ImGui.GetWindowDrawList(ctx)
  local ox, oy = U.screen(x, y)
  if not o.small then
    for beat = 0, song.length, song.length > 96 and song.bar or 1 do
      local bar = beat % song.bar == 0
      if bar or each > 9 then line(x + beat * each, y, x + beat * each, y + h, bar and C.border or C.hairline, 1) end
    end
    for p = low, high do if (p + shift) % 12 == 0 then line(x, y + (high - p + 1) * tall, x + w, y + (high - p + 1) * tall, C.hairline, 1) end end
  end
  local count, most = 0, o.small and 160 or 4000
  for i, p in ipairs(song.parts) do
    local ink = INK[p.kind] or C.accent
    local quiet = o.only and next(o.only) and not o.only[i]
    if quiet then ink = alpha(C.dim, .35) end
    for _, n in ipairs(p.notes) do
      if n.at < length then
        count = count + 1
        if count > most then return end
        local x1, y1 = ox + n.at * each, oy + (high - n.pitch) * tall
        local wide, thick = math.max(p.kind == "drums" and math.min(6, each * .2) or 0, 1.6, math.min(n.len, length - n.at) * each - (o.small and .5 or 1)), math.max(1.6, tall - (tall > 4 and 1 or 0))
        local lit = o.at and not quiet and o.at >= n.at and o.at < n.at + math.max(n.len, .15)
        ImGui.DrawList_AddRectFilled(d, x1, y1, x1 + wide, y1 + thick, lit and C.text or o.small and alpha(ink, .85) or alpha(ink, .45 + .55 * n.velocity / 127), tall > 5 and 2 or 0)
      end
    end
  end
end

local function star_shape(x, y, size, colour, full)
  local px, py
  for i = 0, 10 do
    local a, d = -math.pi / 2 + i * math.pi / 5, i % 2 == 0 and size or size * .45
    local sx, sy = x + math.cos(a) * d, y + math.sin(a) * d
    if px then line(px, py, sx, sy, colour, 1.4) end
    px, py = sx, sy
  end
  if full then U.dot(x, y, size * .52, colour) end
end

-- ----------------------------------------------------------------- folders ---

local function add_folder(path)
  for _, f in ipairs(folders) do
    if f.path == path or not f.off and path:sub(1, #f.path + 1) == f.path .. "/" then
      if f.off then f.off = nil L.save_folders(folders, set) S.rescan = true else say("That is already here, in " .. f.name) end
      return
    end
  end
  folders[#folders + 1] = { path = path, name = path:match("[^/\\]*$"), from = "mine" }
  if not L.save_folders(folders, set) then say("Your list of folders couldn't be saved", true) end
  folders, set = L.load_folders()
  S.rescan = true
  say("Added " .. path:match("[^/\\]*$"))
end

local function sidebar(x, y, h)
  box(x, y, SIDE, h, C.panel, C.border)
  local rows = { { "Everything", nil, #S.items, 0 } }
  local function walk(node, depth)
    for _, n in ipairs(node.list) do
      rows[#rows + 1] = { n.name, n.path, n.count, depth, #n.list > 0 }
      if S.open[n.path] then walk(n, depth + 1) end
    end
  end
  if S.tree then walk(S.tree, 0) end
  for _, f in ipairs(folders) do if f.missing then rows[#rows + 1] = { f.name, false, "not found", 0 } end end
  U.child("folders", x + 1, y + 8, SIDE - 2, h - 48, function()
    local w = SIDE - 2 - 8
    local first = math.floor(ImGui.GetScrollY(ctx) / NODE) + 1
    for n = first, math.min(#rows, first + math.floor((h - 48) / NODE)) do
      local f = rows[n]
      local ry, here = (n - 1) * NODE, f[2] ~= false and S.folder == f[2]
      local indent = 12 + f[4] * 13
      if area("folder" .. n, 6, ry, w - 8, NODE - 2) and f[2] ~= false then
        local mx = ImGui.GetMousePos(ctx)
        local ox = U.screen(0, 0)
        if f[5] and mx - ox < 6 + indent + 10 then S.open[f[2]] = not S.open[f[2]] or nil
        else S.folder = f[2] if f[5] and not S.open[f[2]] then S.open[f[2]] = true end end
      end
      local hover = ImGui.IsItemHovered(ctx)
      if f[2] == false then tip("This folder isn't there now. Its drive may be disconnected.") end
      if here or hover then box(6, ry, w - 8, NODE - 2, here and C.accent_dark or C.control, here and alpha(C.accent, .55), 5) end
      if f[5] then
        local cx, cy = 6 + indent - 1, ry + NODE / 2 - 1
        if S.open[f[2]] then U.chevron(cx, cy, C.muted) else line(cx - 2, cy - 4, cx + 2, cy, C.muted) line(cx + 2, cy, cx - 2, cy + 4, C.muted) end
      end
      local count = tostring(f[3])
      local cw = U.measure(count, F.small)
      label(6 + indent + 9, ry + 4, f[1], F.small, here and C.accent or f[2] == false and C.dim or C.text, w - 34 - indent - cw)
      label(w - 12 - cw, ry + 4, count, F.small, f[2] == false and C.warning or C.dim)
    end
    return #rows * NODE
  end)
  menu_button("foldermenu", x + 10, y + h - 34, SIDE - 20, "Folders", nil, function()
    entry("Add a folder...", function() S.choosing = L.choose_folder() end, false, S.choosing == nil)
    for n, f in ipairs(folders) do
      if ImGui.BeginMenu(ctx, f.name .. (f.off and "  (off)" or "") .. "##f" .. n) then
        ImGui.TextDisabled(ctx, f.path)
        entry("Show it here", function() f.off = not f.off or nil L.save_folders(folders, set) S.rescan = true end, not f.off)
        if f.from == "mine" then entry("Take it off the list", function() table.remove(folders, n) L.save_folders(folders, set) folders, set = L.load_folders() S.rescan = true end) end
        ImGui.EndMenu(ctx)
      end
    end
    ImGui.Separator(ctx)
    entry("Look for new files", function() S.rescan = true end)
    entry("Make the starter library again", make_starter)
  end)
end

-- -------------------------------------------------------------------- list ---

local function refresh_list()
  local key = table.concat({ S.search, S.kind or "", S.genre or "", S.tag or "", S.folder or "", S.only_show or "", S.order }, "\n")
  if key == S.list_key and not S.stale then return end
  if key ~= S.list_key then S.top = true end
  S.list_key, S.stale = key, false
  S.list, S.chords_searched = L.find(S.items, { search = S.search, kind = S.kind, genre = S.genre, tag = S.tag, folder = S.folder, only = S.only_show, order = S.order }, S.mine)
  S.list_away, S.list_size = 0, 0
  for _, i in ipairs(S.list) do if i.away then for _, c in ipairs(i.copies) do S.list_away, S.list_size = S.list_away + 1, S.list_size + c.size end end end
end
local function index_of(item) for n, i in ipairs(S.list) do if i == item or item and i.id == item.id then return n end end end
local function step_row(by, extend)
  local at = math.max(1, math.min(#S.list, (index_of(S.main) or 0) + by))
  local i = S.list[at]
  if not i then return end
  if extend then S.picked[i.id], S.main, S.only = i, i, nil several() else pick(i, true) end
  S.show = true
end

local function facts_line(i)
  local f, out = i.facts, {}
  if i.kind then out[1] = M.NAMES[i.kind] end
  if f.key and i.kind ~= "drums" then out[#out + 1] = M.key_name(f.key.root, f.key.minor) end
  if f.bars then out[#out + 1] = f.bars == 1 and "1 bar" or f.bars .. " bars" end
  if f.tempo then out[#out + 1] = ("%g BPM"):format(f.tempo) end
  if f.numerals and f.numerals ~= i.name then out[#out + 1] = f.numerals elseif i.genre then out[#out + 1] = i.genre end
  if i.away then out[#out + 1] = i.copies[1].folder:match("[^/]*$") end -- all that tells it from others of the same name
  return table.concat(out, "  -  ")
end
local function list_row(i, n, y, w)
  local id = "row" .. n
  ImGui.SetNextItemAllowOverlap(ctx)
  area(id, 6, y, w - 14, ROW - 2)
  local hover = ImGui.IsItemHovered(ctx, ImGui.HoveredFlags_AllowWhenOverlappedByItem)
  if ImGui.IsItemActivated(ctx) then
    local mx, my = ImGui.GetMousePos(ctx)
    S.drag = { x = mx, y = my, item = i }
    if ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut) then S.picked[i.id], S.main, S.anchor, S.drag, S.only = not S.picked[i.id] and i or nil, i, i, nil, nil several()
    elseif ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and S.anchor then
      local a = index_of(S.anchor) or n
      S.picked = {} for k = math.min(a, n), math.max(a, n) do S.picked[S.list[k].id] = S.list[k] end
      S.main, S.drag, S.only = i, nil, nil
      several()
    elseif not S.picked[i.id] or S.main ~= i then S.drag.fresh = true if not S.picked[i.id] then pick(i) end end
  end
  if ImGui.IsItemDeactivated(ctx) and S.drag then
    if S.drag.far then S.drag.drop = true
    else S.drag = nil pick(i, true) if i.away then fetch(i.copies) end end
  end
  if hover and ImGui.IsMouseDoubleClicked(ctx, 0) then S.drag = nil later(insert_here) end
  if hover and ImGui.IsMouseClicked(ctx, 1) then if not S.picked[i.id] then pick(i) end S.open_menu = true end
  local chosen_one, m = S.picked[i.id] ~= nil, S.mine[i.id]
  if chosen_one or hover then box(6, y, w - 14, ROW - 2, chosen_one and C.accent_dark or C.control, chosen_one and alpha(C.accent, S.main == i and .7 or .35)) end
  box(12, y + 9, 3, ROW - 20, INK[i.kind] or C.dim, nil, 1.5)
  local pw = math.floor(math.min(190, w * .32))
  local px = w - 18 - pw
  local fav = m and m.favourite
  if hover or fav then
    if area("star" .. id, px - 32, y + 10, 26, 26) then later(function() star { i } end) end
    star_shape(px - 19, y + 23, 6.5, fav and C.warning or C.dim, fav)
  end
  local room = px - 40 - 22
  local playing = false
  for _, p in ipairs(S.playing and S.playing.items or {}) do playing = playing or p == i end
  local name = i.name .. (#i.copies > 1 and "   " or "")
  label(22, y + 6, name, F.body, chosen_one and C.accent or C.text, room)
  if #i.copies > 1 then local nw = U.measure(U.fitted(name, F.body, room), F.body) if nw < room - 30 then label(22 + nw, y + 8, "x" .. #i.copies, F.small, C.dim) end end
  label(22, y + 24, facts_line(i), F.small, chosen_one and C.muted or C.dim, room)
  box(px, y + 5, pw, ROW - 12, C.well, nil, 4)
  if i.away then label(px, y + 15, "In iCloud", F.small, C.dim, pw, "centre")
  else
    local known = S.songs[i.copies[1].path]
    if not known and r.time_precise() - S.frame < .006 then song_of(i.copies[1]) known = S.songs[i.copies[1].path] end
    if known and known.song then
      roll(known.song, px + 4, y + 9, pw - 8, ROW - 20, 0, { small = true })
      if playing and S.beat then
        local at = S.beat % known.song.length / math.min(known.song.length, 64)
        if at <= 1 then line(px + 4 + at * (pw - 8), y + 6, px + 4 + at * (pw - 8), y + ROW - 8, C.text, 1.5) end
      end
    elseif known then label(px, y + 15, "Can't be read", F.small, C.warning, pw, "centre") end
  end
end

local function browser(x, y, w, h)
  box(x, y, w, h, C.panel, C.border)
  if S.focus_search == nil or S.focus_search then ImGui.SetKeyboardFocusHere(ctx) S.focus_search = false end
  local text = U.search("##search", x + 12, y + 12, w - 24 - 150, "Find by name, tag, key or chords, such as  vi IV I V", S.search)
  S.typing = ImGui.IsItemActive(ctx)
  S.search = text
  if text ~= "" then if area("clear", x + w - 192, y + 14, 26, 26) then S.search, S.focus_search = "", true end U.cross(x + w - 179, y + 27, C.muted) end
  local order = "" for _, o in ipairs(ORDERS) do if o[1] == S.order then order = o[2] end end
  menu_button("order", x + w - 154, y + 14, 142, order, "The order of the list", function() for _, o in ipairs(ORDERS) do entry(o[2], function() S.order = o[1] end, S.order == o[1]) end end)
  local bx = x + 12
  for _, k in ipairs(KINDS) do
    local bw = U.measure(k[2], F.small) + 18
    if button("kind" .. k[2], bx, y + 53, bw, 24, k[2], S.kind == k[1] and "accent" or nil) then S.kind = k[1] end
    bx = bx + bw + 5
  end
  local function dropdown(id, dx, dw, none, value, list, change, help)
    menu_button(id, dx, y + 52, dw, value or none, help, function()
      entry(none, function() change(nil) end, value == nil)
      if #list > 0 then ImGui.Separator(ctx) end
      if ImGui.BeginChild(ctx, id .. "list", 210, math.min(340, #list * 23 + 4)) then
        for _, one in ipairs(list) do if ImGui.Selectable(ctx, one[1] .. "  (" .. one[2] .. ")", value == one[1]) then later(function() change(one[1]) end) S.close_menu = true end end
        ImGui.EndChild(ctx)
      end
      if S.close_menu then S.close_menu = nil ImGui.CloseCurrentPopup(ctx) end
    end, value and "accent" or nil)
  end
  local names = { favourites = "Favourites", used = "Used before", copies = "With copies", here = "On this Mac" }
  local room = x + w - 12 - bx - 6
  local dw = math.min(118, (room - 12) / 3)
  local dx = x + w - 12 - dw * 3 - 12
  dropdown("genre", dx, dw, "Any genre", S.genre, S.genres or {}, function(v) S.genre = v end, "From its folder, name or tags. Right-click a file to change it.")
  dropdown("tag", dx + dw + 6, dw, "Any tag", S.tag, S.tags or {}, function(v) S.tag = v end, "Right-click files to tag them")
  menu_button("show", dx + dw * 2 + 12, y + 52, dw, S.only_show and names[S.only_show] or "Show all", nil, function()
    entry("Show all", function() S.only_show = nil end, S.only_show == nil)
    for _, k in ipairs { "favourites", "used", "copies", "here" } do entry(names[k], function() S.only_show = k end, S.only_show == k) end
  end, S.only_show and "accent" or nil)
  refresh_list()
  local top, bottom = y + 88, 26
  if S.list_away > 0 and not S.download then
    box(x + 10, top, w - 20, 34, C.well, C.border)
    label(x + 22, top + 9, S.list_away == 1 and "1 of these files is still in iCloud" or ("%d of these files are still in iCloud, so only their names are known"):format(S.list_away), F.small, C.muted, w - 200)
    if button("bringall", x + w - 150, top + 5, 134, 24, ("Bring down (%.1f MB)"):format(math.max(.1, S.list_size / 1e6)), nil, "Downloads the files in this list, and then reads their notes") then
      later(function() local all = {} for _, i in ipairs(S.list) do if i.away then for _, c in ipairs(i.copies) do all[#all + 1] = c end end end fetch(all) end)
    end
    top = top + 42
  end
  local lh = y + h - bottom - top
  if S.top then S.top = nil ImGui.SetNextWindowScroll(ctx, 0, 0)
  elseif S.show then
    S.show = nil
    local at = index_of(S.main)
    if at then local ry = (at - 1) * ROW if ry < (S.scroll or 0) then ImGui.SetNextWindowScroll(ctx, 0, ry) elseif ry + ROW > (S.scroll or 0) + lh then ImGui.SetNextWindowScroll(ctx, 0, ry + ROW - lh) end end
  end
  U.child("list", x + 1, top, w - 2, lh, function()
    local scroll = ImGui.GetScrollY(ctx)
    S.scroll = scroll
    for n = math.floor(scroll // ROW) + 1, math.min(#S.list, math.floor((scroll + lh) // ROW) + 1) do list_row(S.list[n], n, (n - 1) * ROW, w - 8) end
    if #S.list == 0 then
      local empty = #S.items == 0
      label(0, lh / 2 - 30, S.busy and "" or empty and "No MIDI files yet" or "Nothing matches", F.body, C.muted, w - 8, "centre")
      if empty and not S.busy then label(0, lh / 2 - 8, "Add a folder on the left, or make the starter library.", F.small, C.dim, w - 8, "centre") end
    end
    return math.max(#S.list * ROW, 10)
  end)
  local many = 0 for _ in pairs(S.picked) do many = many + 1 end
  local status = S.busy or S.choosing and "Choose a folder in the window that opened" or S.reading and ("Reading the notes: %d of %d"):format(S.reading[1], S.reading[2]) or S.download and ("Bringing %d files down from iCloud"):format(S.download.count)
    or (#S.list == 1 and "1 part" or #S.list .. " parts") .. (S.chords_searched and " with these chords, in any key" or "") .. (many > 1 and ", " .. many .. " chosen. Space plays them together." or "")
  label(x + 14, y + h - 20, status, F.small, (S.busy or S.choosing or S.reading or S.download) and C.accent or C.dim, w - 28)
  if S.open_menu then S.open_menu = nil ImGui.OpenPopup(ctx, "rowmenu") end
  popup("rowmenu", row_menu)
end

-- ------------------------------------------------------------------ detail ---

local function instrument_picker(role)
  local B = S.B
  if not B then S.B = { lib = dofile(dir .. "Browser_lib.lua") } B = S.B B.loader = B.lib.loader() end
  if not B.items then
    B.items = B.loader()
    ImGui.TextDisabled(ctx, "Listing your instruments") return
  end
  if not B.ready then B.ready, B.mine = true, B.lib.load_mine() B.lib.catch_up(B.items, B.mine) for _, c in ipairs(B.lib.read_chains()) do B.items[#B.items + 1] = c end end
  ImGui.SetNextItemWidth(ctx, 280)
  if ImGui.IsWindowAppearing(ctx) then ImGui.SetKeyboardFocusHere(ctx) B.search = "" end
  local _, text = ImGui.InputTextWithHint(ctx, "##instrument", "Find an instrument or a saved chain", B.search or "")
  B.search = text
  local list = {}
  for _, k in ipairs(text == "" and { "favourites", "instrument", "chain" } or { "instrument", "chain" }) do
    for _, i in ipairs(B.lib.find(B.items, { search = text, kind = k }, B.mine)) do if k ~= "favourites" or i.kind == "instrument" then list[#list + 1] = { i, k } end end
  end
  if ImGui.BeginChild(ctx, "instruments", 280, 320) then
    for n = 1, math.min(#list, 250) do
      local i, k = list[n][1], list[n][2]
      if n == 1 or list[n - 1][2] ~= k then ImGui.TextDisabled(ctx, ({ favourites = "Favourites", instrument = "Instruments", chain = "Saved chains" })[k]) end
      if ImGui.Selectable(ctx, i.name .. "##i" .. n) then
        S.close_picker = true
        later(function()
          stop()
          choose("through_" .. role, "preview")
          if not P.set_instrument(role, i.formats[1].add) then say(i.name .. " couldn't be loaded", true) else say(i.name .. " plays the previews now") end
        end)
      end
    end
    ImGui.EndChild(ctx)
  end
  if S.close_picker then S.close_picker = nil ImGui.CloseCurrentPopup(ctx) end
end
local function through_name(role)
  local how = set["through_" .. role] or "preview"
  if how == "selected" then return "Selected track" end
  if how == "track" then local t = S["track_" .. role] and P.find(S["track_" .. role]) if t then return select(2, r.GetTrackName(t)) end end
  local t = P.preview_track(role)
  local at = t and r.TrackFX_GetCount(t) - 1 or -1
  if at < 0 then return "Preview instrument" end
  at = math.max(0, r.TrackFX_GetInstrument(t))
  local _, name = r.TrackFX_GetFXName(t, at)
  return (name:gsub("^%w+i?: ", ""):gsub("%s*%([^()]*%)%s*$", ""))
end
local function through_menu(role, x, y, w, words)
  label(x, y + 6, words, F.small, C.dim)
  menu_button("through" .. role, x + 46, y, w - 46, through_name(role), "What you hear " .. (role == "drums" and "drums" or "everything but drums") .. " through", function()
    local how = set["through_" .. role] or "preview"
    entry("The preview instrument", function() choose("through_" .. role, "preview") replay() end, how == "preview")
    entry("The selected track", function() choose("through_" .. role, "selected") replay() end, how == "selected")
    for i = 0, r.CountTracks(0) - 1 do
      local t = r.GetTrack(0, i)
      if P.has_instrument(t) and t ~= P.preview_track(role) and t ~= P.preview_track(role == "drums" and "parts" or "drums") then
        entry(("%d  %s##t%d"):format(i + 1, select(2, r.GetTrackName(t)), i), function() S["track_" .. role] = P.guid(t) choose("through_" .. role, "track") replay() end, how == "track" and S["track_" .. role] == P.guid(t))
      end
    end
    ImGui.Separator(ctx)
    entry("Change the preview instrument...", function() S.open_picker = role end)
    entry("Open its window", function() local t = P.preview_track(role) or P.add_preview(role) r.TrackFX_Show(t, math.max(0, r.TrackFX_GetInstrument(t)), 3) end)
  end)
  if S.open_picker == role then S.open_picker = nil ImGui.OpenPopup(ctx, "picker" .. role) end
  if ImGui.IsPopupOpen(ctx, "picker" .. role) then local px, py = U.screen(x + w + 10, y) ImGui.SetNextWindowPos(ctx, px, py - 290, ImGui.Cond_Appearing) end
  popup("picker" .. role, function() instrument_picker(role) end)
end

local function detail(x, y, w)
  box(x, y, w, DETAIL, C.panel, C.border)
  local i = S.main
  local left = SIDE - 8
  if button("play", x + 14, y + 14, 74, 30, S.playing and "Stop" or "Play", S.playing and "accent" or nil, "Space", i ~= nil or S.playing ~= nil) then later(toggle_play) end
  if button("insert", x + 94, y + 14, left - 98, 30, "Insert", nil, "Enter. Puts it on the selected track at the start of the bar.\nOr drag it from the list to where you want it.", i ~= nil) then later(insert_here) end
  local function tick(id, dx, dw, words, name, default, help) if button(id, x + 14 + dx, y + 52, dw, 22, words, on(name, default) and "accent" or nil, help) then choose(name, not on(name, default)) later(replay) end end
  local third = (left - 18 - 10) / 3
  tick("auto", 0, third, "Auto", "auto", true, "Plays each file as you choose it")
  tick("loop", third + 5, third, "Loop", "loop", true, "Plays it round and round")
  tick("owntempo", third * 2 + 10, third, "Its tempo", "own_tempo", false, "While the song is stopped, plays at the file's own tempo if it has one")
  through_menu("parts", x + 14, y + 84, left - 18, "Parts")
  through_menu("drums", x + 14, y + 115, left - 18, "Drums")
  label(x + 14, y + 152, "Shift", F.small, C.dim)
  if button("down", x + 60, y + 146, 28, 26, "-", nil, "A semitone down. Hold Shift for an octave.") then S.shift = math.max(-24, S.shift - (ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and 12 or 1)) later(replay) end
  if area("noshift", x + 90, y + 146, 54, 26) then S.shift = 0 later(replay) end
  tip("Semitones on top of fitting the key. Click for none.")
  label(x + 90, y + 151, S.shift == 0 and "0" or ("%+d"):format(S.shift), F.body, S.shift == 0 and C.muted or C.accent, 54, "centre")
  if button("up", x + 146, y + 146, 28, 26, "+", nil, "A semitone up. Hold Shift for an octave.") then S.shift = math.min(24, S.shift + (ImGui.IsKeyDown(ctx, ImGui.Mod_Shift) and 12 or 1)) later(replay) end
  line(x + left + 6, y + 12, x + left + 6, y + DETAIL - 12, C.hairline, 1)

  local rx, rw = x + left + 20, w - left - 34
  if not i then
    label(rx, y + DETAIL / 2 - 22, "Choose a file to see its notes", F.body, C.muted, rw, "centre")
    label(rx, y + DETAIL / 2, "Drag files into the arrange view. Cmd-click several to play them together.", F.small, C.dim, rw, "centre")
    return
  end
  local e, shift = best_copy(i)
  local song, why = song_of(e)
  local fit = shift - S.shift
  local key = e.facts.key
  local note = facts_line(i)
  if key and i.kind ~= "drums" and shift ~= 0 then note = ("%s, moved %+d to %s"):format(note, shift, M.key_name(key.root + shift, key.minor)) end
  label(rx, y + 12, i.name, F.bold, C.text, rw * .5)
  local nw = math.min(rw * .5, (U.measure(i.name, F.bold)))
  label(rx + nw + 14, y + 14, note, F.small, C.muted, rw - nw - 14)
  local gx, gy, gw, gh = rx, y + 56, rw, DETAIL - 70
  if #i.tags > 0 or i.genre then
    local bx = rx
    for n, t in ipairs(i.tags) do
      local bw = U.measure(t, F.small) + 16
      if bx + bw > rx + rw * .55 then break end
      if button("tag" .. n, bx, y + 33, bw, 18, t, S.tag == t and "accent" or nil, "Shows only what has this tag") then S.tag = S.tag ~= t and t or nil end
      bx = bx + bw + 5
    end
  end
  box(gx, gy, gw, gh, C.well, C.border)
  if not song then
    label(gx, gy + gh / 2 - 20, i.away and "This file is still in iCloud" or why or "", F.body, C.muted, gw, "centre")
    if i.away and button("bring", gx + gw / 2 - 60, gy + gh / 2 + 4, 120, 26, S.download and "On its way" or "Bring it down") then later(function() fetch(i.copies) end) end
    return
  end
  if #song.parts == 1 and i.kind and i.kind ~= "song" then song.parts[1].kind = i.kind end
  if #song.parts > 1 then -- its parts, to hear or insert only some
    local bx = rx + rw
    for n = math.min(#song.parts, 10), 1, -1 do
      local p = song.parts[n]
      local name = p.name and p.name ~= "" and p.name or M.NAMES[p.kind]
      local bw = math.min(96, U.measure(name, F.small) + 16)
      bx = bx - bw
      if bx < rx + rw * .4 then break end
      if button("part" .. n, bx, y + 33, bw, 18, name, S.only and S.only[n] and "accent" or nil, "Only this part. Click more to add them.") then
        S.only = S.only or {} S.only[n] = not S.only[n] or nil later(replay)
      end
      bx = bx - 5
    end
  end
  local chords = i.kind == "chords" and (function()
    if S.chords_for ~= i then S.chords_for, S.chords = i, M.chords(M.all_notes(song, true), song.bar) end
    return S.chords
  end)() or {}
  local head = #chords > 0 and 18 or 4
  local at = S.playing and #S.playing.items == 1 and S.playing.items[1] == i and S.beat or nil
  local each = (gw - 12) / song.length
  if area("roll", gx, gy, gw, gh) and S.playing then local mx = ImGui.GetMousePos(ctx) local ox = U.screen(0, 0) P.seek(math.max(0, math.min(song.length - .01, (mx - ox - gx - 6) / each))) end
  local last = -99
  for _, c in ipairs(chords) do
    local cx = gx + 6 + c.at * each
    local name = M.chord_name(c, shift)
    if cx > last then label(cx + 3, gy + 3, name, F.small, at and at >= c.at and C.accent or C.muted, gx + gw - cx - 6) last = cx + U.measure(name, F.small) + 8 end
  end
  roll(song, gx + 6, gy + head, gw - 12, gh - head - 6, shift, { only = S.only, at = at })
  if at then line(gx + 6 + at * each, gy + 2, gx + 6 + at * each, gy + gh - 2, C.text, 1.5) end
end

-- ------------------------------------------------------------------ window ---

local function toolbar(w)
  local x = w - 12
  local function right(bw) x = x - bw local at = x x = x - 6 return at end
  local sx = right(148)
  if button("savenow", sx, 16, 148, 26, "Save selected MIDI", nil, "Saves the MIDI items you have selected, or the notes selected in the MIDI editor.\nThere is an action for this too: Save_to_MIDI_Library.lua") then
    later(function() local path, message = P.save_selected(L, S.key) if path then add_file(path) end if message then say(message, not path) end end)
  end
  local key = S.key
  local name = key and M.pc_name(key.root) .. (key.mask == MAJOR and " major" or key.mask == MINOR and " minor" or key.mask & 0x18 == 0x08 and " (minor kind)" or " (own scale)")
  local fitted = on("fit", true)
  menu_button("key", right(168), 16, 168, key and (fitted and "Fit to " .. name or "Keys as they are") or "No project key", "Moves what you hear and insert into the project's key", function()
    entry("Fit to the project's key", function() choose("fit", not fitted) replay() end, fitted)
    ImGui.Separator(ctx)
    ImGui.TextDisabled(ctx, "The project's key")
    for _, mode in ipairs { { "Major", MAJOR }, { "Minor", MINOR } } do
      if ImGui.BeginMenu(ctx, mode[1]) then
        for root = 0, 11 do entry(M.pc_name(root) .. " " .. mode[1]:lower(), function() K.write(0, { root = root, mask = mode[2] }) S.key = nil replay() end, key ~= nil and key.root == root and key.mask == mode[2]) end
        ImGui.EndMenu(ctx)
      end
    end
  end, key and fitted and "accent" or nil)
  local spread = on("spread", true)
  if button("spread", right(108), 16, 108, 26, "Split tracks", spread and "accent" or nil, "Puts each part of a file with several on its own track") then choose("spread", not spread) end
end

local function dragging()
  local d = S.drag
  if not d then return end
  local mx, my = ImGui.GetMousePos(ctx)
  if not d.far and math.abs(mx - d.x) + math.abs(my - d.y) > 7 then d.far = true end
  if ImGui.IsKeyPressed(ctx, ImGui.Key_Escape) then S.drag = nil r.TrackCtl_SetToolTip("", 0, 0, true) return end
  if not d.far then return end
  local wx, wy = ImGui.GetWindowPos(ctx)
  local ww, wh = ImGui.GetWindowSize(ctx)
  local outside = mx < wx or my < wy or mx > wx + ww or my > wy + wh
  local items = S.picked[d.item.id] and chosen() or { d.item }
  local words = #items == 1 and items[1].name or #items .. " files"
  local gx, gy = r.GetMousePosition()
  local place = outside and P.under(gx, gy) or nil
  if outside then r.TrackCtl_SetToolTip(words .. (not place and "" or place.track and "\nOn " .. select(2, r.GetTrackName(place.track)) or #items == 1 and "\nOn a new track" or "\nOn new tracks"), gx + 16, gy + 16, true) d.tip = true
  else
    if d.tip then r.TrackCtl_SetToolTip("", 0, 0, true) d.tip = nil end
    local front = ImGui.GetForegroundDrawList(ctx)
    local lw = U.measure(words, F.bold) + 22
    ImGui.DrawList_AddRectFilled(front, mx + 14, my + 10, mx + 14 + lw, my + 36, C.accent_dark, 5) ImGui.DrawList_AddRect(front, mx + 14, my + 10, mx + 14 + lw, my + 36, C.accent, 5)
    ImGui.PushFont(ctx, F.bold) ImGui.DrawList_AddText(front, mx + 25, my + 15, C.text, words) ImGui.PopFont(ctx)
  end
  if d.drop then
    S.drag = nil
    r.TrackCtl_SetToolTip("", 0, 0, true)
    if place then later(function() insert(items, place) end) elseif outside then say("Drop it in the arrange view") end
  end
end

local function keys()
  if not ImGui.IsWindowFocused(ctx, ImGui.FocusedFlags_RootAndChildWindows) or ImGui.IsPopupOpen(ctx, "", ImGui.PopupFlags_AnyPopup) then return end
  local function hit(name, again) return ImGui.IsKeyPressed(ctx, ImGui["Key_" .. name], again or false) end
  local command, shift = ImGui.IsKeyDown(ctx, ImGui.Mod_Shortcut), ImGui.IsKeyDown(ctx, ImGui.Mod_Shift)
  if hit("DownArrow", true) then step_row(1, shift) elseif hit("UpArrow", true) then step_row(-1, shift) end
  if command and hit("F") then S.focus_search = true end
  if hit("Enter") or hit("KeypadEnter") then later(insert_here) end
  if S.typing then return end
  if hit("Space") then later(toggle_play)
  elseif command and hit("Z") then later(function() r.Main_OnCommand(shift and 40030 or 40029, 0) end)
  elseif command and hit("A") then S.picked = {} for _, i in ipairs(S.list) do S.picked[i.id] = i end
  elseif not command and hit("F") then local l = chosen() if #l > 0 then later(function() star(l) end) end
  elseif not command and hit("T") then local l = chosen() if #l > 0 then later(function() edit_tags(l) end) end
  elseif hit("Escape") and not S.drag then later(stop) end
end

local function window(w, h)
  local count = S.entries and #S.entries or 0
  local note = S.message or S.entries and count .. (count == 1 and " file" or " files") .. (count > #S.items and ", " .. #S.items .. " different parts" or "") or "Opening"
  if S.message and r.time_precise() - S.said > 6 then S.message = nil end
  U.header(w, "MIDI / LIBRARY", note, S.message and S.problem, { 10, 22, 14, 8 })
  toolbar(w)
  local y, below = 70, h - DETAIL - 12
  sidebar(12, y, below - y - 10)
  browser(SIDE + 22, y, w - SIDE - 34, below - y - 10)
  detail(12, below, w - 24)
  dragging()
  keys()
end

local function other_project() -- the preview tracks stay with the project they were made in
  local now = r.EnumProjects(-1)
  if now == S.project then return end
  local before = S.project
  S.project, S.key, S.track_parts, S.track_drums = now, nil, nil, nil
  stop()
  local i = 0
  while true do
    local p = r.EnumProjects(i)
    if not p then return end
    if p == before then r.SelectProjectInstance(before) P.remove_previews() r.SelectProjectInstance(now) return end
    i = i + 1
  end
end
local function tick()
  S.frame = r.time_precise()
  if S.choosing then
    local done, path, why = S.choosing()
    if done then S.choosing = nil if path then add_folder(path) elseif why then say(why, true) end end
  end
  other_project()
  if S.job then if S.job() then S.job = nil end elseif S.rescan then S.rescan = nil scan() end
  local saved = r.GetExtState("GraymanMIDILibrary", "saved")
  if saved ~= "" then r.DeleteExtState("GraymanMIDILibrary", "saved", false) add_file(saved) end
  local key = K.here(0)
  if (key and key.root * 4096 + key.mask) ~= (S.key and S.key.root * 4096 + S.key.mask) then S.key = key if S.playing then later(replay) end end
  S.beat = P.position()
  if S.playing and not S.beat then S.playing = nil end
  if S.download and S.download.done() then
    local wanted = S.download.entries
    S.download = nil
    for _, e in ipairs(wanted) do e.away = false S.songs[e.path] = nil end
    local before = S.job
    local again = #wanted < 40 and S.main
    S.job = work(function()
      if before then while not before() do coroutine.yield() end end
      if again then again.moved = nil for _, e in ipairs(wanted) do if e == again.copies[1] then take_facts(e, L.study(e)) again.moved = e.facts.id end end end
      read_all() regroup()
      if again and S.main and on("auto", true) then later(function() play { S.main } end) end
    end)
  end
end

r.atexit(function()
  P.stop()
  P.remove_previews()
  r.set_action_options(8)
end)

local function loop()
  tick()
  U.push_style()
  ImGui.SetNextWindowSize(ctx, 1120, 760, ImGui.Cond_FirstUseEver)
  ImGui.SetNextWindowSizeConstraints(ctx, 900, 560, 6000, 4000)
  local visible, open = ImGui.Begin(ctx, TITLE, true, ImGui.WindowFlags_NoCollapse | ImGui.WindowFlags_NoScrollbar | ImGui.WindowFlags_NoScrollWithMouse)
  if visible then
    U.begin_drawing()
    window(ImGui.GetContentRegionAvail(ctx))
    ImGui.End(ctx)
  end
  U.pop_style()
  if S.later then local job = S.later S.later = nil job() end -- once nothing is being drawn from it any more
  if LIBRARY_PROBE then LIBRARY_PROBE(S, { M = M, L = L, P = P, K = K, ctx = ctx, screen = U.screen, folders = function() return folders end, set = set, pick = pick, fetch = fetch }) end
  if open then r.defer(loop) end
end
if set.starter ~= "1" then make_starter() else scan() end
r.defer(loop)
