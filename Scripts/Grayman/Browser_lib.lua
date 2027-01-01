-- @noindex
-- Every plugin and saved chain REAPER knows, with search, favourites, tags and dates.
-- Load with: local B = dofile(script_dir .. "Browser_lib.lua"). The first half is plain Lua. Only the second half needs REAPER.

local B = {}
local FORMATS = { VST3 = 1, CLAP = 2, VST = 3, AU = 4, AUv3 = 5, LV2 = 6, JS = 7, DX = 8 } -- the first one there is gets used
B.TYPES = { "Synth", "Sampler", "Drum", "EQ", "Filter", "Dynamics", "Distortion", "Delay", "Reverb", "Modulation", "Pitch", "Stereo", "Mastering", "Vocals", "Generator", "MIDI", "Analyzer", "Tools" }

-- "VST3i: Vital (Vital Audio) (2 out)" -> name, maker, format, whether it is an instrument
local NOT_MAKERS = { mono = true, stereo = true }
function B.parse(full)
  local format, rest = full:match("^(%w+): (.*)$")
  if not format then return full, "", "", false end
  local instrument = format:sub(-1) == "i"
  if instrument then format = format:sub(1, -2) end
  local name = rest
  while name:find("%(%d+[^()]*%)%s*$") or name:lower():find("%(mono%)%s*$") or name:lower():find("%(stereo%)%s*$") do -- "(2 out)", "(4->8ch)"
    if format == "JS" then break end
    name = name:gsub("%s*%([^()]*%)%s*$", "")
  end
  local own, maker = name:match("^(.-)%s+%(([^()]*)%)%s*$")
  if format == "JS" and maker ~= "Cockos" then own = nil end -- brackets are part of many JSFX names
  if own and own ~= "" and not NOT_MAKERS[maker:lower()] then name = own else maker = "" end
  if format == "JS" and maker == "" then maker = "JSFX" end
  return name, maker, format, instrument
end

-- The types REAPER's own list uses, and what they are called here
local SAME = {
  analysis = "Analyzer", ["pitch shift"] = "Pitch", ["pitch correction"] = "Pitch", ["tone generator"] = "Generator", spatial = "Stereo", surround = "Stereo", room = "Reverb",
  tuner = "Analyzer", ["instrument synth"] = "Synth", instrument = "Synth", gate = "Dynamics", restoration = "Tools", external = "Tools", multi = "Tools", granular = "Modulation", glitch = "Modulation", midi = "MIDI",
}
for _, t in ipairs(B.TYPES) do SAME[t:lower()] = t end
local WORDS = {
  { "Reverb", "reverb", "verb", "plate", "hall" }, { "Delay", "delay", "echo" }, { "EQ", "eq", "equalizer", "equaliser" }, { "Dynamics", "comp", "compressor", "limiter", "gate", "expander", "dynamics", "transient", "leveler", "maximizer", "de-esser", "deesser" },
  { "Filter", "filter", "lowpass", "highpass", "bandpass", "wah" }, { "Distortion", "distortion", "saturation", "saturator", "overdrive", "fuzz", "waveshaper", "waveshaping", "bitcrusher", "clipper", "tube", "amp", "exciter" },
  { "Modulation", "chorus", "flanger", "phaser", "tremolo", "vibrato", "rotary", "ringmod", "lfo" }, { "Pitch", "pitch", "octaver", "octavedown", "harmonizer" }, { "Stereo", "stereo", "width", "pan", "panner", "mid/side", "surround" },
  { "Analyzer", "meter", "analyzer", "analyser", "scope", "oscilloscope", "spectrum", "spectrograph", "tuner", "loudness" }, { "MIDI", "midi", "arpeggiator", "arp", "velocity" }, { "Sampler", "sampler", "samplomatic5000" }, { "Synth", "synth", "synthesizer" },
  { "Tools", "volume", "gain", "utility", "channel", "routing", "mixer", "phase", "polarity" }, { "Generator", "generator", "noise", "tone" },
}
local FOLDERS = { delay = "Delay", dynamics = "Dynamics", filters = "Filter", pitch = "Pitch", analysis = "Analyzer", meters = "Analyzer", midi = "MIDI", synthesis = "Generator", waveshapers = "Distortion", guitar = "Distortion", utility = "Tools", loopsamplers = "Sampler" }
function B.type_of(word) return SAME[word:lower()] end
local OURS = { ["modhub"] = "Modulation", ["curveshaper"] = "Modulation", ["envelope follower"] = "Modulation", ["rack manager"] = "Tools", ["note fx"] = "MIDI", ["groove pool"] = "MIDI", ["dyneq"] = "EQ" }
-- A type for something that has none, from its name and folder
function B.guess(name, folder)
  if OURS[name:lower()] then return { OURS[name:lower()] } end
  local list = {}
  if folder and FOLDERS[folder:lower()] then list[1] = FOLDERS[folder:lower()] end
  local text = " " .. (name:gsub("(%l)(%u)", "%1 %2"):gsub("(%u)(%u%l%l%l)", "%1 %2") .. " " .. name):lower():gsub("[^%w/%-]", " ") .. " "
  for _, w in ipairs(WORDS) do
    for i = 2, #w do if text:find(#w[i] >= 5 and w[i] or " " .. w[i] .. " ", 1, true) and list[1] ~= w[1] then list[#list + 1] = w[1] break end end
    if #list >= 2 then break end
  end
  return list
end

-- One item for each plugin, however many formats it comes in. raw: { { full name, ident }, ... }.
-- info(ident, format) gives REAPER's own types, as "EQ|Filter", and the date it was put on the disk.
function B.group(raw, info)
  local items, by = {}, {}
  for _, one in ipairs(raw) do
    local full, ident = one[1], one[2]
    local name, maker, format, instrument = B.parse(full)
    local key = format == "JS" and "js|" .. ident:lower() or name:lower() .. "|" .. maker:lower()
    local item = by[key]
    if not item then
      item = { key = key, name = name, maker = maker, formats = {}, types = {}, date = 0, kind = "effect" }
      if format == "JS" then item.folder = ident:match("^(.*)/") end
      by[key] = item
      items[#items + 1] = item
    end
    item.formats[#item.formats + 1] = { format = format ~= "" and format or "REAPER", add = format == "JS" and "JS:" .. ident or full }
    if instrument then item.kind = "instrument" end
    local types, date = info(ident, format)
    item.date = math.max(item.date, date or 0)
    for word in (types or ""):gmatch("[^|]+") do local t = SAME[word:lower()] if t then item.types[t] = true end end
  end
  for _, item in ipairs(items) do
    table.sort(item.formats, function(a, b) local x, y = FORMATS[a.format] or 9, FORMATS[b.format] or 9 return x < y or x == y and a.add < b.add end)
    local list = {}
    for _, t in ipairs(B.TYPES) do if item.types[t] then list[#list + 1] = t end end
    if #list == 0 then list = B.guess(item.name, item.folder) end
    if #list == 0 and item.kind == "instrument" then list = { "Synth" } end
    item.types = list
  end
  return items
end

-- ---------------------------------------------------------------- search ---

local function prepare(item)
  if item.low then return end
  item.low = item.name:lower()
  item.words = {}
  -- "ValhallaRoom" is found as "room" too
  for w in item.name:gsub("(%l)(%u)", "%1 %2"):gsub("(%a)(%d)", "%1 %2"):lower():gmatch("[%w]+") do item.words[#item.words + 1] = w end
  item.joined = item.low:gsub("[^%w]", "")
  item.first = {}
  for i, w in ipairs(item.words) do item.first[i] = w:sub(1, 1) end
  item.first = table.concat(item.first)
  item.low_maker = item.maker:lower()
end
-- Is a one letter away from b, or from how b begins?
local function nearly(a, b)
  if math.abs(#a - #b) > 1 then b = b:sub(1, #a) end
  if math.abs(#a - #b) > 1 then return false end
  local i = 1
  while i <= #a and a:sub(i, i) == b:sub(i, i) do i = i + 1 end
  return a:sub(i + 1) == b:sub(i + 1) or a:sub(i + 1) == b:sub(i) or a:sub(i) == b:sub(i + 1)
    or a:sub(i, i) == b:sub(i + 1, i + 1) and a:sub(i + 1, i + 1) == b:sub(i, i) and a:sub(i + 2) == b:sub(i + 2)
end
local function word_score(item, word, tags)
  if item.low == word then return 130 end
  if item.low:sub(1, #word) == word then return 100 end
  for _, w in ipairs(item.words) do if w:sub(1, #word) == word then return 80 end end
  if item.low:find(word, 1, true) then return 60 end
  if #word >= 3 and item.joined:find(word, 1, true) then return 55 end
  for _, t in ipairs(tags or {}) do if t:lower():sub(1, #word) == word then return 58 end end
  if #word >= 2 then for _, t in ipairs(item.types) do if t:lower():sub(1, #word) == word then return 40 end end end
  if #word >= 2 and (" " .. item.low_maker):find("[^%w]" .. word:gsub("%p", "%%%0")) then return 45 end
  if #word >= 3 and item.low_maker:gsub("[^%w]", ""):find(word, 1, true) then return 35 end
  if #word >= 2 and item.first:sub(1, #word) == word then return 34 end
  if item.inside then for _, name in ipairs(item.inside) do if name:lower():find(word, 1, true) then return 30 end end end
  if #word >= 4 then
    for _, w in ipairs(item.words) do if #w >= 4 and nearly(word, w) then return 26 end end
    if nearly(word, item.joined) then return 26 end
  end
  if #word >= 3 then -- its letters in order, not too far apart
    local from, first, last = 1, nil, nil
    for i = 1, #word do
      local at = item.joined:find(word:sub(i, i), from, true)
      if not at then return nil end
      first, last, from = first or at, at, at + 1
    end
    if first == 1 and last - first < #word * 2.2 then return 20 - (last - first - #word) end
  end
end
-- How well an item fits a search, or nil. Every word has to be found somewhere.
function B.score(item, search, tags, bonus)
  prepare(item)
  local total, count = 0, 0
  for word in search:lower():gmatch("%S+") do
    local s = word_score(item, word, tags)
    if not s then return nil end
    total, count = total + s, count + 1
  end
  local joined = search:lower():gsub("[^%w]", "")
  if count > 1 and #joined > 3 and item.joined:sub(1, #joined) == joined then total = total + 30 end
  return total - math.min(12, #item.low / 6) + (bonus or 0)
end

-- What to show. o: search, kind ("all", "instrument", "effect", "chain", "favourites"), type, maker, tag. mine: what is known about the user's use of it.
function B.find(items, o, mine)
  local list, search = {}, o.search or ""
  local plain = not search:find("%S")
  for _, item in ipairs(items) do
    local m = mine and mine[item.key] or {}
    local ok = not o.kind or o.kind == "all" or o.kind == item.kind or o.kind == "favourites" and m.favourite
    if ok and o.maker and item.maker ~= o.maker then ok = false end
    if ok and o.type then ok = false for _, t in ipairs(item.types) do ok = ok or t == o.type end end
    if ok and o.tag then ok = false for _, t in ipairs(m.tags or {}) do ok = ok or t == o.tag end end
    if ok then
      local score = plain and 0 or B.score(item, search, m.tags, (m.favourite and 14 or 0) + math.min(12, 4 * math.log((m.count or 0) + 1)))
      if score then list[#list + 1] = { item, score } end
    end
  end
  table.sort(list, function(a, b)
    if a[2] ~= b[2] then return a[2] > b[2] end
    local x, y = a[1].name:lower(), b[1].name:lower()
    return x < y or x == y and a[1].key < b[1].key
  end)
  for i, x in ipairs(list) do list[i] = x[1] end
  return list
end
-- The makers and tags in a list, with how many there are of each
function B.makers(items)
  local count, list = {}, {}
  for _, i in ipairs(items) do if i.maker ~= "" and i.kind ~= "chain" then count[i.maker] = (count[i.maker] or 0) + 1 end end
  for m, n in pairs(count) do list[#list + 1] = { m, n } end
  table.sort(list, function(a, b) return a[1]:lower() < b[1]:lower() end)
  return list
end
function B.tags(mine)
  local seen, list = {}, {}
  for _, m in pairs(mine) do for _, t in ipairs(m.tags or {}) do if not seen[t] then seen[t] = true list[#list + 1] = t end end end
  table.sort(list, function(a, b) return a:lower() < b:lower() end)
  return list
end
-- The best few by a number, highest first
function B.top(items, count, value)
  local list = {}
  for _, i in ipairs(items) do local v = value(i) if v and v > 0 then list[#list + 1] = { i, v } end end
  table.sort(list, function(a, b) if a[2] ~= b[2] then return a[2] > b[2] end return a[1].key < b[1].key end)
  local out = {}
  for i = 1, math.min(count, #list) do out[i] = list[i][1] end
  return out
end

-- What the user has said about each plugin, kept as text: key, favourite, times used, last used, first seen, tags
local function clean(text) return (text:gsub("[\t\r\n]", " ")) end
function B.write_mine(mine)
  local keys, out = {}, { "Grayman plugin browser 1" }
  for k in pairs(mine) do keys[#keys + 1] = k end
  table.sort(keys)
  for _, k in ipairs(keys) do
    local m, tags = mine[k], {}
    for i, t in ipairs(m.tags or {}) do tags[i] = clean(t):gsub(",", " ") end
    out[#out + 1] = table.concat({ clean(k), m.favourite == nil and "-" or m.favourite and "1" or "0", ("%d"):format(m.count or 0), ("%d"):format(m.last or 0), ("%d"):format(m.seen or 0), table.concat(tags, ",") }, "\t")
  end
  return table.concat(out, "\n") .. "\n"
end
function B.read_mine(text)
  local mine = {}
  if not text:find("^Grayman plugin browser 1") then return mine end
  for line in text:gmatch("[^\r\n]+") do
    local key, favourite, count, last, seen, tags = line:match("^(.-)\t([-01])\t(%d+)\t(%d+)\t(%d+)\t(.*)$")
    if key then
      local m = { favourite = favourite == "1" or favourite == "0" and false or nil, count = tonumber(count), last = tonumber(last), seen = tonumber(seen), tags = {} }
      if favourite == "0" then m.favourite = false end
      for t in tags:gmatch("[^,]+") do m.tags[#m.tags + 1] = t end
      mine[key] = m
    end
  end
  return mine
end
-- Eight bytes of a Windows file time, as REAPER keeps them, in seconds since 1970
function B.file_time(hex)
  if not hex:find("^%x%x%x%x%x%x%x%x%x%x%x%x%x%x%x%x$") then return 0 end
  local v = 0
  for i = 15, 1, -2 do v = v * 256 + tonumber(hex:sub(i, i + 1), 16) end
  return math.max(0, math.floor(v / 1e7 - 11644473600))
end
function B.sections(text) -- an ini file, as { section = { key = value } }
  local out, now = {}, nil
  for line in text:gmatch("[^\r\n]+") do
    local name = line:match("^%[(.*)%]$")
    if name then now = {} out[name] = now
    elseif now then local k, v = line:match("^(.-)=(.*)$") if k then now[k] = v end end
  end
  return out
end
-- The names of the effects in a saved chain
function B.inside(text)
  local list = {}
  for line in text:gmatch("[^\r\n]+") do
    local kind, rest = line:match("^%s*<(%u[%u%d]*) (.*)$")
    if kind == "JS" then list[#list + 1] = ((rest:match('^"([^"]*)"') or rest:match("^(%S+)") or ""):gsub("^.*/", ""):gsub("%.jsfx$", ""))
    elseif kind == "VST" or kind == "AU" or kind == "CLAP" or kind == "LV2" or kind == "DX" then list[#list + 1] = (B.parse(rest:match('^"([^"]*)"') or rest)) end
  end
  return list
end

if not reaper then return B end
-- ------------------------------------------------------------- in REAPER ---

local r = reaper
local ROOT = r.GetResourcePath()
local FILE = ROOT .. "/Data/Grayman_PluginBrowser.txt"
local function read_file(path) local f = io.open(path, "rb") if not f then return "" end local text = f:read("a") f:close() return text end

local function ini(pattern)
  local all, i = {}, 0
  while true do
    local name = r.EnumerateFiles(ROOT, i)
    if not name then return all end
    if name:find(pattern) then all[#all + 1] = read_file(ROOT .. "/" .. name) end
    i = i + 1
  end
end
local function key_of(ident) -- how REAPER's lists spell a plugin's file
  local base = ident:gsub("^.*[/\\]", "")
  return (base:gsub("[^%w%.<]", "_"))
end
local function details()
  local tags = B.sections(read_file(ROOT .. "/reaper-fxtags.ini")).category or {}
  local dates = {}
  for _, text in ipairs(ini("^reaper%-vstplugins.*%.ini$")) do
    for k, v in text:gmatch("([^\r\n=]+)=(%x+),") do dates[k] = B.file_time(v) end
  end
  for _, text in ipairs(ini("^reaper%-clap.*%.ini$")) do
    for _, section in pairs(B.sections(text)) do
      local date = B.file_time((section._ or ""):sub(1, 16))
      for k in pairs(section) do dates[k] = date end
    end
  end
  return function(ident)
    local key = key_of(ident)
    local short = key:gsub("<.*$", "")
    return tags[ident] or tags[key] or tags[short], dates[ident] or dates[key] or dates[short]
  end
end

function B.read_chains()
  local list = {}
  local function look(folder, depth)
    local path = ROOT .. "/FXChains" .. (folder ~= "" and "/" .. folder or "")
    r.EnumerateFiles(path, -1) r.EnumerateSubdirectories(path, -1) -- REAPER remembers old listings
    local i = 0
    while true do
      local file = r.EnumerateFiles(path, i)
      if not file then break end
      if file:lower():find("%.rfxchain$") then
        local where = (folder ~= "" and folder .. "/" or "") .. file
        local inside = B.inside(read_file(path .. "/" .. file))
        list[#list + 1] = { key = "chain|" .. where:lower(), name = file:gsub("%.[^.]*$", ""), maker = folder, kind = "chain", types = {}, date = 0, inside = inside, formats = { { format = "Chain", add = where } }, path = path .. "/" .. file }
      end
      i = i + 1
    end
    i = 0
    while depth < 6 do
      local sub = r.EnumerateSubdirectories(path, i)
      if not sub then break end
      look((folder ~= "" and folder .. "/" or "") .. sub, depth + 1)
      i = i + 1
    end
  end
  look("", 0)
  return list
end

function B.load_mine() return B.read_mine(read_file(FILE)) end
function B.save_mine(mine)
  r.RecursiveCreateDirectory(ROOT .. "/Data", 0)
  local f = io.open(FILE .. ".new", "wb")
  if not f then return false end
  f:write(B.write_mine(mine)) f:close()
  os.remove(FILE)
  return os.rename(FILE .. ".new", FILE) ~= nil
end

-- Everything there is. Call the function it returns until it gives a list; listing takes REAPER a moment the first time.
function B.loader()
  local raw, at = {}, 0
  return function()
    local start = r.time_precise()
    repeat
      local ok, name, ident = r.EnumInstalledFX(at)
      at = at + 1
      if not ok then local items = B.group(raw, details()) B.index(items, raw) return items end
      if not ident:find("Grayman/Level_Tap", 1, true) and not ident:find("Grayman/Band_Joiner", 1, true) and not name:find(": Band Splitter (Grayman)", 1, true) then raw[#raw + 1] = { name ~= "" and name or ident, ident } end -- parts the Chain Editor adds itself
    until r.time_precise() - start > .01
    return nil, #raw
  end
end
-- Notes what is new since last time, and takes over REAPER's own favourites and recent effects.
function B.catch_up(items, mine)
  local known, by_file, changed = next(mine) ~= nil, {}, false
  for _, i in ipairs(items) do
    if i.kind ~= "chain" then
      mine[i.key] = mine[i.key] or {}
      if mine[i.key].seen == nil then mine[i.key].seen, changed = known and os.time() or 0, true end
      i.date = math.max(i.date, mine[i.key].seen)
    end
  end
  for _, i in ipairs(items) do for _, f in ipairs(i.formats) do by_file[f.add:lower()] = i end end
  local function find(ident) -- REAPER's lists hold files, or names for AU and JSFX
    local base = ident:gsub("^.*[/\\]", ""):lower()
    if ident == "__builtin_container" then ident = "Container" end
    return by_file["js:" .. ident:lower()] or items.by_ident and (items.by_ident[ident] or items.by_ident[base] or items.by_ident[(base:gsub("<.*$", ""))])
  end
  local folders = B.sections(read_file(ROOT .. "/reaper-fxfolders.ini"))
  for key, name in pairs(folders.Folders or {}) do
    local n = key:match("^Name(%d+)$")
    if n and name:lower():find("^favou?rites$") then
      for k, ident in pairs(folders["Folder" .. (folders.Folders["Id" .. n] or n)] or {}) do
        local item = k:find("^Item%d+$") and find(ident)
        if item and mine[item.key].favourite == nil then mine[item.key].favourite, changed = true, true end
      end
    end
  end
  local recent = B.sections(read_file(ROOT .. "/reaper-recentfx.ini")).Recent or {}
  local count = tonumber(recent.Nb) or 0
  for i = 0, count - 1 do
    local item = recent["Name" .. i] and find(recent["Name" .. i])
    if item then item.recent = math.max(item.recent or 0, count - i) end
  end
  return changed
end
function B.index(items, raw) -- by file, for catch_up()
  items.by_ident = {}
  local by_key = {}
  for _, i in ipairs(items) do by_key[i.key] = i end
  for _, one in ipairs(raw) do
    local name, maker, format = B.parse(one[1])
    local item = by_key[format == "JS" and "js|" .. one[2]:lower() or name:lower() .. "|" .. maker:lower()]
    if item then items.by_ident[one[2]] = item items.by_ident[one[2]:gsub("^.*[/\\]", ""):lower()] = item end
  end
end
return B
