-- @noindex
-- The MIDI library: which folders it covers, what is known about each file, the user's own tags, and searching.
-- Load with: local L = dofile(script_dir .. "Library_lib.lua")(MIDI_lib)
-- The first half is plain Lua. Only the second half needs REAPER.
return function(M)
local L = {}
local max, min, floor = math.max, math.min, math.floor

local GENRES = { -- the name shown, then words that mean it, from the most particular on
  { "Deep House", "deep house" }, { "Tech House", "tech house" }, { "House", "house" }, { "Techno", "techno" }, { "Trance", "trance" }, { "Drum & Bass", "drum and bass", "drum & bass", "dnb", "d&b", "jungle" },
  { "Garage", "garage", "ukg", "2 step" }, { "Dubstep", "dubstep" }, { "Lo-fi", "lofi", "lo fi", "chillhop" }, { "Trap", "trap" }, { "Drill", "drill" }, { "Hip Hop", "hiphop", "hip hop", "boom bap", "boombap" },
  { "R&B", "r&b", "rnb" }, { "Soul", "soul", "neo soul" }, { "Funk", "funk", "funky" }, { "Disco", "disco" }, { "Jazz", "jazz", "swing", "bebop" }, { "Blues", "blues" }, { "Rock", "rock" }, { "Metal", "metal" },
  { "Reggae", "reggae", "dancehall", "ska" }, { "Afro & Latin", "afro & latin", "afrobeat", "afrobeats", "amapiano", "latin", "reggaeton", "salsa", "bossa", "samba" }, { "Synthwave", "synthwave", "retrowave" },
  { "Pop", "pop" }, { "EDM", "edm", "electro", "future bass", "big room" }, { "Cinematic", "cinematic", "orchestral", "score" }, { "Ambient", "ambient" }, { "Folk", "folk", "country" }, { "Classical", "classical" }, { "World", "world" },
}
L.GENRES = {}
for i, g in ipairs(GENRES) do L.GENRES[i] = g[1] end
function L.genre(text)
  local flat = " " .. text:lower():gsub("[^%w&]+", " ") .. " "
  for _, g in ipairs(GENRES) do for i = 2, #g do if flat:find(" " .. g[i] .. " ", 1, true) then return g[1] end end end
end

-- ------------------------------------------------------------------- facts ---

local function clean(text) return (tostring(text or ""):gsub("[\t\r\n]", " ")) end
local function split(line)
  local out = {}
  for part in (line .. "\t"):gmatch("([^\t]*)\t") do out[#out + 1] = part end
  return out
end
local HEAD = "Grayman MIDI library 1"
local FACTS = HEAD .. ", heard " .. M.VERSION
-- facts[path] = what M.study() found, with the size and date of the file it was found in
function L.write_facts(facts)
  local paths, out = {}, { FACTS }
  for p in pairs(facts) do paths[#paths + 1] = p end
  table.sort(paths)
  for _, p in ipairs(paths) do
    local f = facts[p]
    out[#out + 1] = table.concat({ clean(p), f.size or 0, f.date or 0, f.id or "", f.kind or "", f.key and f.key.root or -1, f.key and f.key.minor and 1 or 0, f.tempo or 0, f.bars or 0, f.bar or 4, f.count or 0, f.parts or 0,
      clean(table.concat(f.tags or {}, ",")), clean(f.chords), clean(f.numerals), f.progression or "", clean(f.problem) }, "\t")
  end
  return table.concat(out, "\n") .. "\n"
end
function L.read_facts(text)
  local facts = {}
  if text:match("^[^\n]*") ~= FACTS then return facts end
  for line in text:gmatch("[^\n]+") do
    local v = split(line)
    if #v == 17 then
      local f = { size = tonumber(v[2]), date = tonumber(v[3]), id = v[4], kind = v[5] ~= "" and v[5] or nil, tempo = tonumber(v[8]), bars = tonumber(v[9]), bar = tonumber(v[10]), count = tonumber(v[11]), parts = tonumber(v[12]), tags = {} }
      if v[6] ~= "-1" then f.key = { root = tonumber(v[6]), minor = v[7] == "1" } end
      if f.tempo == 0 then f.tempo = nil end
      for t in v[13]:gmatch("[^,]+") do f.tags[#f.tags + 1] = t end
      f.chords, f.numerals, f.progression, f.problem = v[14] ~= "" and v[14] or nil, v[15] ~= "" and v[15] or nil, v[16] ~= "" and v[16] or nil, v[17] ~= "" and v[17] or nil
      facts[v[1]] = f
    end
  end
  return facts
end

-- What the user has said, kept by what a file holds, so it survives moving and renaming: favourite, times used, last used, kind, genre, tags
function L.write_mine(mine)
  local keys, out = {}, { HEAD }
  for k in pairs(mine) do keys[#keys + 1] = k end
  table.sort(keys)
  for _, k in ipairs(keys) do
    local m, tags = mine[k], {}
    for i, t in ipairs(m.tags or {}) do tags[i] = clean(t):gsub(",", " ") end
    if m.favourite or (m.count or 0) > 0 or m.kind or m.genre or #tags > 0 then
      out[#out + 1] = table.concat({ clean(k), m.favourite and 1 or 0, ("%d"):format(m.count or 0), ("%d"):format(m.last or 0), m.kind or "", clean(m.genre), table.concat(tags, ",") }, "\t")
    end
  end
  return table.concat(out, "\n") .. "\n"
end
function L.read_mine(text)
  local mine = {}
  if text:sub(1, #HEAD) ~= HEAD then return mine end
  for line in text:gmatch("[^\n]+") do
    local v = split(line)
    if #v == 7 then
      local m = { favourite = v[2] == "1" or nil, count = tonumber(v[3]), last = tonumber(v[4]), kind = M.NAMES[v[5]] and v[5] or nil, genre = v[6] ~= "" and v[6] or nil, tags = {} }
      for t in v[7]:gmatch("[^,]+") do m.tags[#m.tags + 1] = t end
      mine[v[1]] = m
    end
  end
  return mine
end
function L.tag_list(text)
  local list, seen = {}, {}
  for word in text:gmatch("[^,]+") do
    local t = word:gsub("^%s+", ""):gsub("%s+$", "")
    if t ~= "" and not seen[t:lower()] then seen[t:lower()] = true list[#list + 1] = t end
  end
  return list
end

-- One line of a listing: flags, size, changed, made, path
function L.read_listing(text)
  local list = {}
  for line in text:gmatch("[^\n]+") do
    local flags, size, changed, made, path = line:match("^([^\t]*)\t(%d+)\t(%-?%d+)\t(%-?%d+)\t(.+)$")
    if path then list[#list + 1] = { path = path, size = tonumber(size), date = tonumber(changed), made = max(tonumber(made), 0), away = flags:find("dataless", 1, true) ~= nil } end
  end
  return list
end

-- ------------------------------------------------------------------- items ---

-- A name without the key at its start or end, so that the same part in twelve keys can be told by name
local function keyless(text)
  return (text:gsub("^[A-G][#b]?%s+%-%s*", ""):gsub("%d*%s*%-?%s*[A-G][#b]?%s+[Mm][ai][jn]%a*", ""):gsub("[_%s%-]+[A-G][#b]?m?$", ""))
end
L.keyless = keyless
-- What can be told about a file without opening it
function L.from_name(name, folder)
  local f = { kind = M.kind_in(name) or M.kind_in(folder), key = M.key_in(name), tempo = M.tempo_in(name), tags = {} }
  local numerals = f.kind ~= "drums" and M.progression_in(name)
  if numerals then f.numerals, f.progression, f.kind = numerals, M.typed_progression(numerals), f.kind or "chords" end
  if f.key and f.key.minor == nil then
    local minor
    for word in (numerals or ""):gmatch("%S+") do local c = M.parse_numeral(word) if c.root == 0 and minor == nil then minor = M.is_minor(c) end end -- its home chord says it
    if minor == nil then for part in folder:lower():gmatch("[^/]+") do local a, b = part:find("major"), part:find("minor") if (a == nil) ~= (b == nil) then minor = b ~= nil end end end -- or the nearest folder
    if minor ~= nil then f.key.minor = minor else f.key = nil end
  end
  if f.kind == "drums" then f.key = nil end
  f.id = "name:" .. keyless(folder):lower() .. "/" .. keyless(name):lower()
  return f
end
-- One file: file as in a listing, root = { path, name }, known = facts or nil
function L.entry(file, root, known)
  local inside = file.path:sub(#root.path + 2)
  local folder, name = inside:match("^(.*)/([^/]*)$")
  folder, name = folder or "", (name or inside):gsub("%.[^.]*$", "")
  local e = { path = file.path, name = name, folder = root.name .. (folder ~= "" and "/" .. folder or ""), made = file.made, size = file.size, date = file.date, away = file.away }
  if known and (known.id or known.problem) then e.facts, e.read = known, true else e.facts = L.from_name(name, e.folder) end
  return e
end
-- Files with the same notes become one item. The order of the entries doesn't matter.
function L.group(entries)
  local by, items = {}, {}
  for _, e in ipairs(entries) do
    local id = e.facts.problem and "bad:" .. e.path or e.facts.id
    local item = by[id]
    if not item then item = { id = id, copies = {} } by[id] = item items[#items + 1] = item end
    item.copies[#item.copies + 1] = e
  end
  for _, item in ipairs(items) do
    table.sort(item.copies, function(a, b)
      if a.away ~= b.away then return not a.away end
      local x, y = a.facts.key and a.facts.key.root or 0, b.facts.key and b.facts.key.root or 0
      if x ~= y then return x < y end
      if #a.path ~= #b.path then return #a.path < #b.path end
      return a.path < b.path
    end)
    local e = item.copies[1]
    item.name, item.facts, item.away, item.made = #item.copies > 1 and keyless(e.name) or e.name, e.facts, e.away, 0
    if item.name:gsub("%W", "") == "" then item.name = e.name end
    for _, c in ipairs(item.copies) do item.made = max(item.made, c.made) end
    item.low = item.name:lower()
  end
  return items
end
-- The user's word goes before what was worked out.
function L.describe(item, mine)
  local m, f = mine[item.id] or {}, item.facts
  item.kind = m.kind or f.kind
  item.tags = {}
  local seen = {}
  local function put(t) if not seen[t:lower()] then seen[t:lower()] = true item.tags[#item.tags + 1] = t end end
  for _, t in ipairs(m.tags and #m.tags > 0 and m.tags or f.tags or {}) do if t ~= "-" then put(t) end end -- "-" is how having no tags is kept
  local e = item.copies[1]
  item.genre = m.genre or L.genre(table.concat(item.tags, " | ")) or L.genre(e.folder .. " | " .. e.name)
  if item.genre == "none" then item.genre = nil end
  item.hay = table.concat({ item.low, table.concat(item.tags, " "):lower(), (item.genre or ""):lower(), item.kind and M.NAMES[item.kind]:lower() or "", f.key and M.key_name(f.key.root, f.key.minor):lower() or "",
    f.tempo and ("%gbpm"):format(f.tempo) or "", e.folder:lower() }, "\n")
end

-- ------------------------------------------------------------------ search ---

local function score(item, words)
  local total = 0
  for _, w in ipairs(words) do
    local at = item.low:find(w, 1, true)
    if at then
      local starts = at == 1 or not item.low:sub(at - 1, at - 1):find("%w")
      total = total + (at == 1 and 100 or starts and 80 or 55)
    else
      at = item.hay:find(w, 1, true)
      if not at then return nil end
      total = total + (item.hay:sub(at - 1, at - 1):find("%w") and 15 or 40)
    end
  end
  return total - min(12, #item.low / 8)
end
-- Is one a letter or two away from the other? For when nothing else is found.
local function nearly(a, b)
  if #b > #a + 1 then b = b:sub(1, #a) end
  if #a < 4 or #b < #a - 1 then return false end
  local i = 1
  while i <= #a and a:byte(i) == b:byte(i) do i = i + 1 end
  return a:sub(i + 1) == b:sub(i + 1) or a:sub(i + 1) == b:sub(i) or a:sub(i) == b:sub(i + 1) or a:sub(i, i) == b:sub(i + 1, i + 1) and a:sub(i + 1, i + 1) == b:sub(i, i) and a:sub(i + 2) == b:sub(i + 2)
end
local function loose(item, words)
  local total = 0
  for _, w in ipairs(words) do
    if item.hay:find(w, 1, true) then total = total + 30
    else
      local hit = false
      for h in item.hay:gmatch("%w+") do if nearly(w, h) then hit = true break end end
      if not hit then return nil end
      total = total + 10
    end
  end
  return total
end

local ORDER = {
  name = function(a, b) return a.low < b.low end,
  new = function(a, b) if a.made ~= b.made then return a.made > b.made end return a.low < b.low end,
  tempo = function(a, b) local x, y = a.facts.tempo or 999, b.facts.tempo or 999 if x ~= y then return x < y end return a.low < b.low end,
  length = function(a, b) local x, y = a.facts.bars or 999, b.facts.bars or 999 if x ~= y then return x < y end return a.low < b.low end,
}
-- o: search, kind, genre, tag, folder, only ("favourites", "used", "copies", "here"), order ("best", "name", "new", "tempo", "length", "used")
-- Returns the items, and the chords searched for if the search was a progression.
function L.find(items, o, mine)
  local list, words, scores = {}, {}, {}
  for w in (o.search or ""):lower():gmatch("%S+") do words[#words + 1] = w end
  local wanted, typed = M.typed_progression(o.search or "")
  local inside = o.folder and o.folder .. "/"
  local function fits(item)
    if o.kind and item.kind ~= o.kind or o.genre and item.genre ~= o.genre then return false end
    if o.only == "favourites" and not (mine[item.id] and mine[item.id].favourite) or o.only == "used" and (mine[item.id] and mine[item.id].count or 0) == 0 then return false end
    if o.only == "copies" and #item.copies < 2 or o.only == "here" and item.away then return false end
    if o.tag then local on = false for _, t in ipairs(item.tags) do on = on or t == o.tag end if not on then return false end end
    if inside then
      local on = false
      for _, c in ipairs(item.copies) do if c.folder == o.folder or c.folder:sub(1, #inside) == inside then on = true break end end
      if not on then return false end
    end
    return true
  end
  local function go(how)
    for _, item in ipairs(items) do
      if fits(item) then
        local s
        if wanted then
          s = item.facts.progression and M.has_progression(item.facts.progression, wanted) and 50 - min(40, #item.facts.progression - #wanted) or nil
          if s and item.facts.progression == wanted then s = s + 30 end
          if s then s = s + (item.kind == "chords" and 10 or 0) + (item.away and 0 or 5) end
        else s = #words == 0 and 0 or how(item, words) end
        if s then
          local m = mine[item.id]
          list[#list + 1], scores[item] = item, s + (m and (m.favourite and 12 or 0) + min(8, 2 * (m.count or 0)) or 0)
        end
      end
    end
  end
  go(score)
  if #list == 0 and #words > 0 and not wanted then go(loose) end
  local order = o.order or "best"
  if order == "used" then
    table.sort(list, function(a, b) local x, y = mine[a.id] and mine[a.id].last or 0, mine[b.id] and mine[b.id].last or 0 if x ~= y then return x > y end return a.low < b.low or a.low == b.low and a.id < b.id end)
  elseif ORDER[order] then local by = ORDER[order] table.sort(list, function(a, b) if by(a, b) then return true elseif by(b, a) then return false end return a.id < b.id end)
  else table.sort(list, function(a, b) if scores[a] ~= scores[b] then return scores[a] > scores[b] end if a.low ~= b.low then return a.low < b.low end return a.id < b.id end) end
  return list, wanted and typed
end
-- The folders as a tree: { name, path, count, list = { ... } }
function L.tree(items)
  local top = { name = "", path = "", count = 0, list = {}, by = {} }
  for _, item in ipairs(items) do
    local seen = {}
    for _, c in ipairs(item.copies) do
      local at, path = top, ""
      for part in c.folder:gmatch("[^/]+") do
        path = path == "" and part or path .. "/" .. part
        local next_one = at.by[part]
        if not next_one then next_one = { name = part, path = path, count = 0, list = {}, by = {} } at.by[part] = next_one at.list[#at.list + 1] = next_one end
        if not seen[path] then seen[path] = true next_one.count = next_one.count + 1 end
        at = next_one
      end
    end
  end
  local function sort(node)
    table.sort(node.list, function(a, b) return a.name:lower() < b.name:lower() end)
    for _, n in ipairs(node.list) do sort(n) end
  end
  sort(top)
  return top
end
function L.values(items, get) -- what there is of something, with counts, most first
  local count, list = {}, {}
  for _, i in ipairs(items) do local v = get(i) for _, one in ipairs(type(v) == "table" and v or { v }) do count[one] = (count[one] or 0) + 1 end end
  for v, n in pairs(count) do list[#list + 1] = { v, n } end
  table.sort(list, function(a, b) if a[2] ~= b[2] then return a[2] > b[2] end return a[1] < b[1] end)
  return list
end

if not reaper then return L end
-- ------------------------------------------------------------- in REAPER ---

local r = reaper
local ROOT = r.GetResourcePath()
L.HOME = LIBRARY_HOME or ROOT .. "/MIDI Library"
L.DATA = LIBRARY_DATA or ROOT .. "/Data/Grayman_MIDILibrary"
local MAC = r.GetOS():find("OSX") or r.GetOS():find("macOS")
local function read_file(path) local f = io.open(path, "rb") if not f then return nil end local text = f:read("a") f:close() return text end
local function write_file(path, text)
  local f = io.open(path .. ".new", "wb")
  if not f then return false end
  local ok = f:write(text) f:close()
  if not ok then return false end
  os.remove(path)
  return os.rename(path .. ".new", path) ~= nil
end
L.read_file, L.write_file = read_file, write_file
r.RecursiveCreateDirectory(L.DATA, 0)

function L.load_facts() return L.read_facts(read_file(L.DATA .. "/facts.txt") or "") end
function L.save_facts(facts) return write_file(L.DATA .. "/facts.txt", L.write_facts(facts)) end
function L.load_mine() return L.read_mine(read_file(L.DATA .. "/mine.txt") or "") end
function L.save_mine(mine) return write_file(L.DATA .. "/mine.txt", L.write_mine(mine)) end

-- The folders SampleLib covers, from its own settings
local function samplelib()
  local home, list = os.getenv("HOME") or "", {}
  local text = read_file(home .. "/Library/Application Support/samplib/config.json") or read_file((os.getenv("APPDATA") or "") .. "/samplib/config.json") or ""
  for path in text:gmatch('"path"%s*:%s*"(.-[^\\])"') do list[#list + 1] = (path:gsub("\\(.)", "%1")) end
  return list
end
-- { { path, name, from = "home" | "samplelib" | "mine", off = true } }, and the user's settings
function L.load_folders()
  local list, seen, set = {}, {}, {}
  local text = read_file(L.DATA .. "/settings.txt") or ""
  local off = {}
  local function put(path, from, name)
    path = path:gsub("[/\\]+$", "")
    if seen[path] or path == "" then return end
    seen[path] = true
    name = name or path:match("[^/\\]*$")
    if name:lower() == "library" or name:lower() == "midi" or name:lower() == "files" then name = (path:match("([^/\\]*)[/\\][^/\\]*$") or "") .. " " .. name end -- says too little alone
    for _, f in ipairs(list) do if f.name == name then name = (path:match("([^/\\]*)[/\\][^/\\]*$") or "") .. " - " .. name end end
    list[#list + 1] = { path = path, name = name, from = from, off = off[path] }
  end
  for path in text:gmatch("off\t([^\n]+)") do off[path] = true end
  put(L.HOME, "home", "My library")
  if not LIBRARY_DATA then for _, path in ipairs(samplelib()) do put(path, "samplelib") end end
  for path in text:gmatch("folder\t([^\n]+)") do put(path, "mine") end
  for name, value in text:gmatch("set\t([%w_]+)\t([^\n]*)") do set[name] = value end
  return list, set
end
function L.save_folders(list, set)
  local out = {}
  for _, f in ipairs(list) do
    if f.from == "mine" then out[#out + 1] = "folder\t" .. f.path end
    if f.off then out[#out + 1] = "off\t" .. f.path end
  end
  for k, v in pairs(set) do out[#out + 1] = "set\t" .. k .. "\t" .. clean(v) end
  table.sort(out)
  return write_file(L.DATA .. "/settings.txt", table.concat(out, "\n") .. "\n")
end

-- Shell commands run beside REAPER, which never waits for them.
local function quoted(text) return "'" .. text:gsub("'", "'\\''") .. "'" end
local job_number = 0
local function run(script)
  job_number = job_number + 1
  local path = ("%s/job-%d.sh"):format(L.DATA, job_number)
  write_file(path, script)
  r.ExecProcess('/bin/sh "' .. path .. '"', -2)
end
-- Lists the files in the folders. Call the function it returns until it gives { [folder number] = listing or false if the folder isn't there }.
function L.lister(folders)
  local results, waiting = {}, {}
  if MAC then
    local stamp = ("%d-%d"):format(os.time(), floor(r.time_precise() * 1000) % 1000000)
    local lines = {}
    for i, f in ipairs(folders) do
      if not f.off then
        local out = ("%s/list-%s-%d.txt"):format(L.DATA, stamp, i)
        waiting[i] = out
        lines[#lines + 1] = ("if [ -d %s ]; then /usr/bin/find %s -type f \\( -iname '*.mid' -o -iname '*.midi' \\) ! -name '._*' -exec /usr/bin/stat -f '%%Sf%%t%%z%%t%%m%%t%%B%%t%%N' {} + > %s 2>/dev/null; else echo missing > %s; fi; mv %s %s")
          :format(quoted(f.path), quoted(f.path .. "/"), quoted(out .. ".tmp"), quoted(out .. ".tmp"), quoted(out .. ".tmp"), quoted(out))
      end
    end
    run(table.concat(lines, "\n") .. "\n")
    local started = r.time_precise()
    return function()
      for i, path in pairs(waiting) do
        local text = read_file(path)
        if text then
          os.remove(path) waiting[i] = nil
          results[i] = not text:find("^missing\n$") and L.read_listing((text:gsub("//", "/")))
        elseif r.time_precise() - started > 120 then waiting[i], results[i] = nil, false end
      end
      return next(waiting) == nil and results or nil
    end
  end
  -- Elsewhere REAPER lists them, a few folders at a time. Nothing says how big or how old a file is.
  local stack = {}
  for i, f in ipairs(folders) do if not f.off then results[i] = {} stack[#stack + 1] = { i, f.path } end end
  return function()
    local start = r.time_precise()
    while #stack > 0 do
      local i, path = table.unpack(table.remove(stack))
      local n = 0
      while true do local file = r.EnumerateFiles(path, n) if not file then break end if file:lower():find("%.midi?$") then table.insert(results[i], { path = path .. "/" .. file, size = 0, date = 0, made = 0 }) end n = n + 1 end
      n = 0
      while true do local sub = r.EnumerateSubdirectories(path, n) if not sub then break end stack[#stack + 1] = { i, path .. "/" .. sub } n = n + 1 end
      if r.time_precise() - start > .01 then return nil end
    end
    return results
  end
end
-- Brings files down from iCloud, several at once. Returns a function that says how it is going: how many are left, or 0.
function L.download(paths)
  local list, stamp = L.DATA .. "/download.lst", L.DATA .. "/download.done"
  os.remove(stamp)
  write_file(list, table.concat(paths, "\0") .. "\0")
  run(("/usr/bin/xargs -0 -n 40 -P 6 /bin/cat < %s > /dev/null 2>&1; touch %s\n"):format(quoted(list), quoted(stamp)))
  return function() local f = io.open(stamp, "rb") if f then f:close() os.remove(stamp) os.remove(list) return true end return false end
end
-- Asks for a folder. Call the function it returns until its first result is true: then come the path, or nil, and what went wrong, if anything did.
function L.choose_folder()
  if MAC then -- beside REAPER, which goes on working meanwhile
    local out = ("%s/folder-%d.txt"):format(L.DATA, floor(r.time_precise() * 1000))
    local ask = L.ASK or [[choose folder with prompt "Choose a folder of MIDI files"]]
    run(("/usr/bin/osascript -e 'activate' -e %s > %s 2>&1\nmv %s %s\n"):format(quoted("POSIX path of (" .. ask .. ")"), quoted(out .. ".tmp"), quoted(out .. ".tmp"), quoted(out)))
    return function()
      local text = read_file(out)
      if not text then return false end
      os.remove(out)
      local path = text:match("^(/[^\n]*)")
      if path then return true, #path > 1 and path:gsub("/$", "") or path end
      if text:find("-128", 1, true) then return true end -- the user changed their mind
      return true, nil, "The folder window couldn't be opened" .. (text:find("%S") and ": " .. text:gsub("%s+", " ") or "")
    end
  end
  local ok, file = r.GetUserFileNameForRead("", "Choose any file in the folder", "")
  return function() return true, ok and file:match("^(.*)[/\\]") or nil end
end

-- Reads one file: the song, and its facts for the index
function L.open(entry)
  local data = read_file(entry.path)
  if not data then return nil, "This file can't be opened" end
  local song, why = M.read(data)
  if not song then return nil, why end
  return song, M.study(song, entry.name, entry.folder)
end
function L.study(entry)
  local ok, song, facts = pcall(L.open, entry)
  if not ok then facts = "This file is damaged" song = nil end
  if not song then facts = { problem = facts, tags = {} } end
  facts.size, facts.date = entry.size, entry.date
  return facts
end

local function safe(name) return (name:gsub('[/\\:*?"<>|%c]', "-"):gsub("^[%s.]+", ""):gsub("%s+$", "")) end
L.safe = safe
-- Writes a song into the user's own library. Never over another file. Returns the path.
function L.save(song, name, folder)
  local where = L.HOME .. "/" .. (folder or "Saved")
  r.RecursiveCreateDirectory(where, 0)
  name = safe(name)
  if name == "" then name = "Untitled" end
  local path, n = where .. "/" .. name .. ".mid", 1
  while r.file_exists(path) do n = n + 1 path = ("%s/%s %d.mid"):format(where, name, n) end
  return write_file(path, M.write(song)) and path or nil
end
-- Makes the starter library, a few files at a time. Files that are there already stay as they are.
function L.make_starter(starter)
  local files, at = starter.files(), 0
  return function()
    local start = r.time_precise()
    while at < #files do
      at = at + 1
      local f = files[at]
      local where = L.HOME .. "/Starter/" .. f.folder
      r.RecursiveCreateDirectory(where, 0)
      local path = where .. "/" .. safe(f.name) .. ".mid"
      if not r.file_exists(path) and not write_file(path, M.write(f.song)) then return #files, #files, "The starter library couldn't be written to " .. where end
      if r.time_precise() - start > .012 then break end
    end
    return at, #files
  end
end
return L
end
