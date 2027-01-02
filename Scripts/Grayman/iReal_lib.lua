-- @noindex
-- Reads songs in the format of iReal Pro: links that begin with irealb:// or irealbook://, by themselves or in a page or a text. Plain Lua.
-- Load with: local I = dofile(script_dir .. "iReal_lib.lua")(Harmony_lib)
return function(H)
local I = {}
local floor, max, min = math.floor, math.max, math.min

-- ------------------------------------------------------------------- links ---

local ENTITY = { amp = "&", quot = '"', apos = "'", lt = "<", gt = ">" }
local function unescape(s)
  s = s:gsub("&#x(%x+);", function(n) n = tonumber(n, 16) return n < 0x110000 and utf8.char(n) or "" end):gsub("&#(%d+);", function(n) n = tonumber(n) return n < 0x110000 and utf8.char(n) or "" end)
  return (s:gsub("&(%a+);", ENTITY))
end
local function decode(s) return (s:gsub("%%(%x%x)", function(n) return string.char(tonumber(n, 16)) end)) end

local MARK = "1r34LbKcu7" -- begins music that is scrambled
local function unscramble(s)
  local out = {}
  while #s > 50 do
    local part = s:sub(1, 50)
    s = s:sub(51)
    if #s >= 2 then
      local c = { part:byte(1, 50) }
      for _, span in ipairs { { 1, 5 }, { 11, 24 } } do for i = span[1], span[2] do c[i], c[51 - i] = c[51 - i], c[i] end end
      part = string.char(table.unpack(c))
    end
    out[#out + 1] = part
  end
  out[#out + 1] = s
  return (table.concat(out):gsub("Kcl", "| x"):gsub("LZ", " |"):gsub("XyQ", "   "))
end

local function tidy(s) return (s:gsub("[%c]", " "):gsub("%s+", " "):match("^%s*(.-)%s*$")) end
-- "Kosma Joseph" is Joseph Kosma. With more words there is no telling.
local function person(s)
  local last, first = s:match("^([^%s,&/]+) ([^%s,&/]+)$")
  return last and not s:find("Unknown", 1, true) and first .. " " .. last or s
end
-- "Eb", "C-" as a key: { root, mask }, or nil
local function key_of(s) return H.read_scale((s:gsub("%-$", " minor"))) end

local function add_song(list, f, music, rest)
  local key = key_of(f.key)
  if f.title == "" or not music:find("[A-G]") then return end
  list[#list + 1] = { title = tidy(f.title), composer = person(tidy(f.composer)), style = tidy(f.style), key = key and f.key:match("^[A-G][#b]?") .. " " .. (H.scale_word(key.mask) or "major") or "", music = (music:gsub("%c", " ")), tempo = tonumber(rest and rest[2]) or 0, choruses = tonumber(rest and rest[3]) or 0 }
end
local function split(s, by)
  local out, at = {}, 1
  while true do
    local a, b = s:find(by, at, true)
    if not a then out[#out + 1] = s:sub(at) return out end
    out[#out + 1] = s:sub(at, a - 1) at = b + 1
  end
end
-- Every song in a text: { { title, composer, style, key = "Eb major", music, tempo = 0 for none, choruses = 0 for none, list = the playlist's name } }
function I.read(text)
  local songs = {}
  for scheme, link in text:gmatch("(ireal%a*)://([^\"'<>%s]+)") do
    -- A page writes a quote inside a link as %27 or &#39;, and both end up here
    local body = decode(unescape(link))
    local before = #songs
    local name
    if scheme == "irealb" then
      local parts = split(body, "===")
      if #parts > 1 and not parts[#parts]:find(MARK, 1, true) then name = tidy(parts[#parts]) end
      for _, p in ipairs(parts) do
        local f = split(p, "=")
        for i, v in ipairs(f) do
          if i > 4 and v:sub(1, #MARK) == MARK then
            add_song(songs, { title = f[1], composer = f[2], style = f[4], key = f[5] }, unscramble(v:sub(#MARK + 1)), { f[i + 1], f[i + 2], f[i + 3] })
            break
          end
        end
      end
    elseif scheme == "irealbook" then -- the older format, in groups of six
      local f = split(body, "=")
      for i = 1, #f - 5, 6 do add_song(songs, { title = f[i], composer = f[i + 1], style = f[i + 2], key = f[i + 3] }, f[i + 5]) end
      if #f % 6 == 1 and #f > 6 then name = tidy(f[#f]) end
    end
    for i = before + 1, #songs do songs[i].list = name and name ~= "" and name or nil end
  end
  return songs
end

-- ------------------------------------------------------------------ chords ---

local QUALITY = {} -- what iReal Pro calls a kind of chord, and the closest one of ours
for theirs, ours in ("=  5=5 2=add9 add9=add9 +=aug o=dim h=m7b5 sus=sus4 ^=maj7 -=m ^7=maj7 -7=m7 7=7 7sus=7sus4 h7=m7b5 o7=dim7 ^9=maj9 ^13=maj13 6=6 69=6/9 ^7#11=maj7#11 ^9#11=maj9#11 ^7#5=maj7#5 "
  .. "-6=m6 -69=m6/9 -^7=mMaj7 -^9=mMaj9 -9=m9 -11=m11 -13=m13 -7b5=m7b5 h9=m9b5 -b6=m -#5=m 9=9 7b9=7b9 7#9=7#9 7#11=7#11 7b5=7b5 7#5=7#5 9#11=9#11 9b5=7b5 9#5=9#5 7b13=7b13 7#9#5=7#5#9 7#9b5=7#9 7#9#11=7#9 "
  .. "7b9#11=7b5b9 7b9b5=7b5b9 7b9#5=7#5b9 7b9#9=7#9 7b9b13=7#5b9 7alt=7alt 13=13 13#11=13#11 13b9=13b9 13#9=7#9 7b9sus=7b9sus4 7susadd3=7sus4 9sus=9sus4 13sus=13sus4 7b13sus=7sus4 11=11 "):gmatch("(%S*)=(%S*)") do
  QUALITY[theirs] = ours
end
local LONGEST = 0
for q in pairs(QUALITY) do LONGEST = max(LONGEST, #q) end
local NOTE = { C = 0, D = 2, E = 4, F = 5, G = 7, A = 9, B = 11 }
local function note(s) return (NOTE[s:sub(1, 1)] + (s:sub(2) == "#" and 1 or s:sub(2) == "b" and 11 or 0)) % 12 end
-- The chord at a place in the music, and where it ends. W stands for the chord before, over another bass note.
local function chord_at(m, at)
  local root, stop = m:match("^([A-GW][#b]?)()", at)
  local name
  if root == "W" then name = ""
  else
    local own, after = m:match("^%*([%w#%+%-%^/]+)%*()", stop) -- a kind someone typed in
    if own then
      local c = H.read_chord("C" .. own:gsub("%^", "maj"))
      name, stop = QUALITY[own] or c and c.name or "", after
    else
      for n = LONGEST, 0, -1 do
        name = QUALITY[m:sub(stop, stop + n - 1)]
        if name then stop = stop + n break end
      end
    end
  end
  local low, after = m:match("^/([A-G][#b]?)()", stop)
  if low then stop = after end
  return { root = root ~= "W" and note(root) or nil, name = name, bass = low and note(low) or nil }, stop
end

-- ------------------------------------------------------------------- chart ---

local LABEL = { i = "Intro", v = "Verse" }
local function texts(bar, s)
  s = tidy((s:gsub("^%*%d%d", "")))
  if s == "" or not s:find("%w") then return end
  bar.text = bar.text and bar.text .. ", " .. s or s
  local low = s:lower()
  local way, where = low:match("d%.?%s?([cs])%.?%s*(.*)")
  if way and (low:find("^d%.?%s?[cs]") or low:find("[^%a]d%.[cs]")) then
    local ending = where:match("(%d)%a*%s*end")
    bar.jump = { sign = way == "s", coda = where:find("coda") ~= nil, ending = tonumber(ending), last = low:find("solo") ~= nil }
  elseif low:find("^fine") then bar.fine = true end
  local times = tonumber(low:match("%f[%w](%d+)%s*x") or low:match("%f[%w](%d+) times"))
  if times and times > 1 and times <= 16 then bar.times = times end
end
-- The bars of a song as they are written:
-- { top, bottom, cells, chords = { { cell, root, name, bass } or { cell, silent = true } }, same = 1 or 2 (repeats the last bar, or the last two),
--   section, start, stop (repeats), ending, segno, coda, tocoda, fine, last, jump, times, text, double (a double line after it) }
function I.chart(music)
  local bars, top, bottom = {}, 4, 4
  local m, at, left = music, 1, "["
  local bar, held, second = nil, {}, false -- held: marks that come before the line that starts their bar
  local function fresh(line) bar = { top = top, bottom = bottom, cells = 0, chords = {} } left = line for k, v in pairs(held) do bar[k] = v end held = {} end
  fresh("[")
  local function close(line)
    local something = #bar.chords > 0 or bar.same or bar.hold
    if not something and bar.cells > 0 and left:find("[|%[{]") and (second or bar.cells > 1) then something = true if second then bar.same = 2 end end
    if something then
      second = bar.same == 2 and not second
      bars[#bars + 1] = bar
      bar.index = #bars
      if line == "}" then bar.stop = true end
      if line:find("[%]}Z%[{]") then bar.double = true end
      fresh(line)
    else -- only marks. They belong to what follows, and a closing line to what came before.
      for k, v in pairs(bar) do if k ~= "cells" and k ~= "chords" and k ~= "top" and k ~= "bottom" then held[k] = v end end
      local last = bars[#bars]
      if last and line == "}" then last.stop = true end
      if last and line:find("[%]}Z%[{]") then last.double = true end
      fresh(line:find("[%]}Z]") and line or left:find("[%]}Z]") and line == "|" and "|" or line)
    end
    if line == "{" then bar.start = true end
  end
  while at <= #m do
    local c = m:sub(at, at)
    local step = 1
    if c:find("[|%[%]{}Z]") then close(c)
    elseif c == "<" then
      local s, after = m:match("^<([^>]*)>()", at)
      if s then texts(bar, s) step = after - at end
    elseif c == "(" then
      local after = m:match("^%([^)]*%)()", at)
      step = after and after - at or 1
    elseif c == "T" then
      local a, b = m:match("^T(%d)(%d)", at)
      if a then
        if a == "1" and b == "2" then top, bottom = 12, 8 else top, bottom = max(1, tonumber(a)), tonumber(b) end
        if bottom ~= 2 and bottom ~= 4 and bottom ~= 8 then bottom = 4 end
        bar.top, bar.bottom, step = top, bottom, 3
      end
    elseif c == "*" then
      local s = m:sub(at + 1, at + 1)
      if s:find("%a") then bar.section = LABEL[s] or s:upper() step = 2 end
    elseif c == "N" then
      local n = m:match("^N(%d)", at)
      if n then bar.ending, step = max(1, tonumber(n)), 2 end
    elseif c == "S" then bar.segno = true
    elseif c == "Q" then if #bar.chords > 0 or bar.cells > 0 then bar.sign_after = true else bar.sign_before = true end
    elseif c == "U" then bar.last = true
    elseif c == " " then bar.cells = bar.cells + 1
    elseif c == "n" then bar.chords[#bar.chords + 1] = { cell = bar.cells, silent = true } bar.cells = bar.cells + 1
    elseif c == "p" then bar.hold = true bar.cells = bar.cells + 1
    elseif c == "x" then if #bar.chords == 0 then bar.same = 1 end bar.cells = bar.cells + 1
    elseif c == "r" then if #bar.chords == 0 then bar.same = 2 end bar.cells = bar.cells + 1
    elseif c:find("[A-GW]") then
      local chord, after = chord_at(m, at)
      chord.cell = bar.cells
      bar.chords[#bar.chords + 1] = chord
      bar.cells = bar.cells + 1
      step = after - at
    end
    if step == 1 and c:find("[%w#%+%-%^]") and not c:find("[lsfYnpxrSQU]") and I.stray then I.stray(c, m:sub(max(1, at - 8), at + 6)) end
    at = at + step
  end
  close("]")
  -- The sign of the coda comes twice: where to leave, and where to go
  local signs = {}
  for _, b in ipairs(bars) do if b.sign_before then signs[#signs + 1] = { b.index, true } end if b.sign_after then signs[#signs + 1] = { b.index } end end
  if #signs > 1 then
    local leave = signs[1]
    bars[max(1, leave[1] - (leave[2] and 1 or 0))].tocoda = true
    bars[signs[#signs][1]].coda = true
  end
  -- A jump counts at the end of its part: "D.C." is often written a bar early
  for i = #bars, 1, -1 do
    local j = bars[i].jump
    if j then
      local k = i
      while k < #bars and not bars[k].double do k = k + 1 end
      if k ~= i then bars[i].jump, bars[k].jump = nil, bars[k].jump or j end
    end
  end
  return bars
end

-- Where the chords of a bar fall: { { beat, root, name, bass } or { beat, silent } }. Four cells make a bar, whatever its time signature.
local function places(bar)
  local out, beats = {}, bar.top
  local cells = bar.cells > 1 and bar.cells == #bar.chords and bar.cells or max(4, bar.cells) -- with nothing but chords, they share the bar
  if bar.cells > 4 and bar.cells < 8 then -- some have a cell too many after the last chord
    local last = bar.chords[#bar.chords]
    if last and last.cell < 4 then cells = 4 end
  end
  if bar.top > 4 and bar.cells >= bar.top then cells = bar.cells end
  local unit = #bar.chords > beats and .5 or 1
  for i, c in ipairs(bar.chords) do
    local beat = floor(c.cell / cells * beats / unit + .5) * unit
    local before = out[i - 1]
    if before and beat <= before.beat then beat = before.beat + unit end
    out[i] = { beat = beat, root = c.root, name = c.name, bass = c.bass, silent = c.silent }
  end
  for i = #out, 1, -1 do -- not past the end
    local most = (out[i + 1] and out[i + 1].beat or beats) - unit
    if out[i].beat > most then out[i].beat = max(0, most) end
  end
  return out
end
I.places = places

-- The order in which a chorus plays its bars, following repeats, endings, D.C., D.S., the coda and Fine.
-- way: { first, last } for the first and the last chorus. An intro comes only in the first, and a coda that nothing jumps to only in the last.
function I.order(bars, way)
  way = way or { first = true, last = true }
  local out, jumps, waits, leave, coda, intro_to = {}, false, false, nil, nil, 0 -- waits: there is a D.C. or D.S. to come
  for i, b in ipairs(bars) do
    if b.jump and not (b.jump.last and not way.last) then jumps, waits = jumps or b.jump.coda, true end
    if b.tocoda then leave = i end
    if b.coda then coda = i end
  end
  if bars[1] and bars[1].section == "Intro" then intro_to = #bars for i = 2, #bars do if bars[i].section and bars[i].section ~= "Intro" then intro_to = i - 1 break end end end
  if intro_to == #bars then intro_to = 0 end
  local i, start, pass, jumped = way.first and 1 or intro_to + 1, 1, 1, nil
  local function endings(from) -- of the part that starts there
    local most = 0
    for k = from, #bars do
      if k > from and bars[k].start then break end
      if bars[k].ending then most = max(most, bars[k].ending) end
    end
    return most
  end
  local function times(from, to) for k = from, to do if bars[k].times then return bars[k].times end end return 2 end
  local function round_again() -- is there a repeat still to come?
    for k = i, #bars do
      if k > i and bars[k].start then return false end
      if bars[k].stop then return not jumped and pass < (endings(start) > 1 and endings(start) or times(start, k)) end
    end
  end
  while i <= #bars and #out < 4000 do
    local b = bars[i]
    if b.start and start ~= i then start = i pass = jumped and (jumped.ending or max(1, endings(i))) or 1 end
    if coda and i == coda and not jumps and not (way.last and #out > 0 and out.coda) then break end -- reached by playing on: the form ends before it
    if b.ending and b.ending ~= pass then
      local to
      for k = i + 1, #bars do if bars[k].start then break end if bars[k].ending == pass then to = k break end end
      if to then i = to b = bars[i] elseif b.ending < pass and pass > 1 then
        for k = i + 1, #bars do if bars[k - 1].stop then to = k break end end
        if to then i = to b = bars[i] end
      end
    end
    out[#out + 1] = i
    if way.last and b.last and (jumped or not waits) and not round_again() then break end -- END, for the last time round
    if jumped and b.fine then break end
    local going = leave == i and coda and not out.coda and (jumped and jumped.coda or not jumps and way.last and not (b.stop and pass < 2 and not b.ending))
    if going then out.coda = true i = coda start, pass = coda, 1
    elseif b.stop and not jumped and pass < (endings(start) > 1 and endings(start) or times(start, i)) then pass = pass + 1 i = start
    elseif b.stop and out.coda and pass < times(start, i) and endings(start) < 2 then pass = pass + 1 i = start
    elseif b.jump and not jumped and not (b.jump.last and not way.last) then
      jumped = b.jump
      i = intro_to + 1
      if jumped.sign then for k, s in ipairs(bars) do if s.segno then i = k break end end end
      start, pass = i, jumped.ending or max(1, endings(i))
    else
      if b.stop and not (bars[i + 1] and bars[i + 1].ending) then start, pass = i + 1, jumped and max(1, endings(i + 1)) or 1 end
      i = i + 1
    end
  end
  return out
end

-- A whole song, from beat 0: { bars = { { from, to, top, bottom, index } }, chords = { { from, to, root, name, mask, bass } }, sections = { { from, to, name, chorus } }, to }
-- options: { choruses = 1, by = semitones up }
function I.play(bars, options)
  options = options or {}
  local song, at, now = { bars = {}, chords = {}, sections = {} }, 0, nil
  local choruses, by = max(1, options.choruses or 1), options.by or 0
  local history = {} -- what each bar held, for the signs that repeat it
  local function sound(c, from) -- c is nil for silence
    local last = song.chords[#song.chords]
    if last and last.to > from then last.to = from if last.to <= last.from + 1e-9 then song.chords[#song.chords] = nil last = song.chords[#song.chords] end end
    now = c
    if c then
      if not (last and last.to == from and last.root == c.root and last.name == c.name and last.bass == c.bass) then
        last = H.chord(c.root, c.name, c.bass) last.from = from song.chords[#song.chords + 1] = last
      end
      last.to = math.huge
    end
  end
  for chorus = 1, choruses do
    local order = I.order(bars, { first = chorus == 1, last = chorus == choruses })
    for n, index in ipairs(order) do
      local b = bars[index]
      local length = b.top * 4 / b.bottom
      local name = b.coda and "Coda" or b.section
      if n == 1 and not name then name = "" end
      if name then
        local last = song.sections[#song.sections]
        if last then last.to = at end
        song.sections[#song.sections + 1] = { from = at, name = name, chorus = chorus }
      end
      local held
      if b.same then held = history[#history + 1 - b.same] or {}
      else
        held = {}
        for i, c in ipairs(places(b)) do
          if b.last and chorus == choruses and index == order[#order] and i > 1 then break end
          held[i] = c
        end
      end
      history[#history + 1] = held
      for _, c in ipairs(held) do
        local from = at + c.beat * 4 / b.bottom
        if c.beat * 4 / b.bottom < length then
          if c.silent then sound(nil, from)
          elseif c.root then sound({ root = (c.root + by) % 12, name = c.name, bass = c.bass and (c.bass + by) % 12 or nil }, from)
          elseif now and c.bass then sound({ root = now.root, name = now.name, bass = (c.bass + by) % 12 }, from) end
        end
      end
      song.bars[#song.bars + 1] = { from = at, to = at + length, top = b.top, bottom = b.bottom, index = index }
      at = at + length
    end
  end
  song.to = at
  for _, list in ipairs { song.chords, song.sections } do if #list > 0 then list[#list].to = min(list[#list].to or at, at) end end
  return song
end
return I
end
