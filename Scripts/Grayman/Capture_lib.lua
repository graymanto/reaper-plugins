-- @noindex
-- Capture MIDI: works out the tempo, the downbeat and the loop of something played freely.
-- Load with: local L = dofile(script_dir .. "Capture_lib.lua")
-- The first half is plain Lua. Only the second half needs REAPER.

local L = {}
local floor, abs, cos, exp, sqrt, pi = math.floor, math.abs, math.cos, math.exp, math.sqrt, math.pi
local function round(v) return floor(v + .5) end

L.GAP = 4         -- seconds of silence that end a phrase
L.LONGEST = 180   -- seconds of a phrase that are looked at
L.LOOPS = { 1, 2, 4, 8, 12, 16, 24, 32, 48, 64 } -- bars

-- ---------------------------------------------------------------- analysis ---
-- A note is { at, off, pitch, velocity, channel }, in seconds.

-- Notes struck together count as one onset. The accent says how much it sounds like a strong beat.
function L.onsets(notes)
  local sorted, list = {}, {}
  for i, n in ipairs(notes) do sorted[i] = n end
  table.sort(sorted, function(a, b) return a.at < b.at end)
  local mean_v, mean_p, mean_d = 0, 0, 0
  for _, n in ipairs(sorted) do mean_v, mean_p, mean_d = mean_v + n.velocity, mean_p + n.pitch, mean_d + (n.off - n.at) end
  local count = math.max(1, #sorted)
  mean_v, mean_p, mean_d = math.max(1, mean_v / count), mean_p / count, math.max(.02, mean_d / count)
  local now
  for _, n in ipairs(sorted) do
    if not now or n.at - now.first > .04 then now = { first = n.at, sum = 0, n = 0, accent = 0, pitches = {} } list[#list + 1] = now end
    now.sum, now.n = now.sum + n.at, now.n + 1
    now.pitches[n.pitch] = true
    local accent = (n.velocity / mean_v) ^ 1.5 + math.max(-.4, math.min(.8, (mean_p - n.pitch) / 24)) + .3 * math.min(2, (n.off - n.at) / mean_d)
    now.accent = math.max(now.accent, accent)
  end
  for _, o in ipairs(list) do o.at, o.accent = o.sum / o.n, math.max(.1, o.accent + .2 * math.min(4, o.n - 1)) end
  return list
end

local BIN, REACH = .002, 4.2 -- seconds
-- How well every tempo explains the times between notes. Returns the best few beat lengths, best first.
function L.tempos(onsets, bar, hint)
  local bins = floor(REACH / BIN)
  local plain, strong, total, power = {}, {}, 0, 0
  for i = 0, bins do plain[i], strong[i] = 0, 0 end
  for i, a in ipairs(onsets) do
    power = power + a.accent * a.accent
    for j = i + 1, #onsets do
      local lag = onsets[j].at - a.at
      if lag >= REACH then break end
      local b, w = round(lag / BIN), 1 - .7 * lag / REACH
      plain[b], total = plain[b] + w, total + w
      strong[b] = strong[b] + a.accent * onsets[j].accent
    end
  end
  if total == 0 then return {} end
  local used = {}
  for b = 0, bins do if plain[b] > 0 then used[#used + 1] = b end end
  local function near(lag) -- how often something strong comes back after this long
    local sum, mid = 0, round(lag / BIN)
    for b = math.max(0, mid - 25), math.min(bins, mid + 25) do if strong[b] > 0 then local d = (b - mid) * BIN / .02 sum = sum + strong[b] * exp(-.5 * d * d) end end
    return sum / power
  end
  local all = {}
  local bpm = 58
  while bpm < 190 do
    local beat = 60 / bpm
    local four, three = 0, 0
    for _, b in ipairs(used) do
      local turn = 2 * pi * b * BIN / beat
      four, three = four + plain[b] * cos(4 * turn), three + plain[b] * cos(3 * turn)
    end
    four, three = four / total, three / total
    local octave = math.log(bpm / 112, 2) / .6
    local fit, split = four, 4
    if three * .77 > four then fit, split = three * .77, 3 end
    all[#all + 1] = { beat = beat, split = split, fit = fit, score = fit + .4 * near(beat) + .25 * near(2 * beat) + (bar * beat < REACH and .3 * near(bar * beat) or 0) + .5 * exp(-.5 * octave * octave) }
    bpm = bpm * 1.003
  end
  local peaks = {}
  for i = 2, #all - 1 do if all[i].score >= all[i - 1].score and all[i].score > all[i + 1].score then peaks[#peaks + 1] = all[i] end end
  if hint then for _, p in ipairs(peaks) do if abs(60 / p.beat / hint - 1) < .04 then p.score = p.score + .2 end end end
  table.sort(peaks, function(a, b) return a.score > b.score end)
  local best = {}
  for _, p in ipairs(peaks) do
    local new = true
    for _, q in ipairs(best) do if abs(p.beat / q.beat - 1) < .04 then new = false end end
    if new then best[#best + 1] = p end
    if #best == 6 then break end
  end
  return best
end

-- Follows the playing from note to note, so that drifting a little doesn't lose the count.
-- Gives each onset its place in steps, and the beat length that suits the whole phrase.
local function follow(onsets, beat, split, fixed)
  local step = beat / split
  for pass = 1, fixed and 1 or 3 do
    local at, period, place = onsets[1].at, step, 0
    for i, o in ipairs(onsets) do
      if i > 1 then
        local n = round((o.at - at) / period)
        local miss = o.at - (at + n * period)
        at, place = at + n * period + (fixed and 0 or .35 * miss), place + n
        if not fixed and n > 0 then period = math.max(step * .94, math.min(step * 1.06, period + .06 * miss / n)) end
      end
      o.place = place
    end
    if fixed then break end
    local n, sx, sy, sxx, sxy = 0, 0, 0, 0, 0
    for _, o in ipairs(onsets) do n, sx, sy, sxx, sxy = n + 1, sx + o.place, sy + o.at, sxx + o.place * o.place, sxy + o.place * o.at end
    local spread = n * sxx - sx * sx
    if spread <= 0 then break end
    step = math.max(step * .95, math.min(step * 1.05, (n * sxy - sx * sy) / spread))
  end
  return step * split
end

local function median(list) table.sort(list) return list[floor(#list / 2) + 1] end

-- Which step the bar starts on. People mostly start on the one.
local function downbeat(onsets, split, bar)
  local size = split * bar
  local best, best_score
  for r = 0, size - 1 do -- the first onset is this many steps into its bar
    local sum, all = 0, 0
    for _, o in ipairs(onsets) do
      local p = (o.place + r) % size
      local w = p == 0 and 1 or (bar == 4 and p == 2 * split) and .6 or p % split == 0 and .4 or (split == 4 and p % 2 == 0) and .12 or 0
      sum, all = sum + w * o.accent, all + o.accent
    end
    local score = sum / all + (r == 0 and .17 or size - r <= split and .06 or r % split == 0 and 0 or -.1)
    if not best_score or score > best_score + 1e-9 then best, best_score = r, score end
  end
  return best
end

-- Finds a part played over and over: the shortest length, in bars, after which most of it comes back.
-- The low half has to come back as well as the whole, or a riff over changing chords would pass for one bar.
local function repeats(onsets, size, bars)
  local at, all = {}, {}
  for _, o in ipairs(onsets) do at[o.step] = o for p in pairs(o.pitches) do all[#all + 1] = p end end
  local middle = median(all)
  local best, best_same
  for _, p in ipairs { 1, 2, 4, 8, 16 } do
    if p * 2 > bars then break end
    local function part(top)
      local same, count = 0, 0
      local function look(from, to, by, weight)
        for _, o in ipairs(onsets) do
          if o.step >= from and o.step < to then
            local other = at[o.step + by]
            for pitch in pairs(o.pitches) do if pitch <= top then
              count = count + weight
              if other and other.pitches[pitch] then same = same + weight end
            end end
          end
        end
      end
      look(p * size, math.huge, -p * size, 1)
      look(0, (bars - p) * size, p * size, .5) -- what was left out the second time counts too
      return count > 0 and same / count or 0
    end
    local both = math.min(part(127), part(middle))
    if both >= .7 and (not best or both > best_same + .12) then best, best_same = p, both end
  end
  return best
end

function L.loop_for(bars) for _, n in ipairs(L.LOOPS) do if n >= bars then return n end end return bars end

-- options: bar (beats in a bar), beat (seconds, when the tempo is known), zero (seconds of a known downbeat),
-- split (4 or 3), hint (a likely tempo). Returns { beat, zero, split, bars, loop = { from, bars } }, or nil.
function L.analyse(notes, options)
  local bar = options.bar or 4
  local onsets = L.onsets(notes)
  if #onsets == 0 then return end
  local found = { onsets = #onsets, span = onsets[#onsets].at - onsets[1].at }
  local beat, split = options.beat, options.split
  if not beat then
    if #onsets < 3 then return end
    local list = L.tempos(onsets, bar, options.hint)
    if #list == 0 then return end
    beat, split = list[1].beat, list[1].split
    -- Half or twice the tempo often fits as well, so one near the expected tempo is better
    if options.hint and split == 4 then
      for _, k in ipairs { .5, 2 } do if abs(math.log(60 / (beat * k) / options.hint, 2)) < .25 and abs(math.log(60 / beat / options.hint, 2)) > .5 then beat = beat * k break end end
    end
    found.sure = list[1].fit
  elseif not split then
    split = 4 -- triplets, if they suit it clearly better
    local four, three = 0, 0
    for i = 2, #onsets do local turn = 2 * pi * (onsets[i].at - onsets[i - 1].at) / beat four, three = four + cos(4 * turn), three + cos(3 * turn) end
    if three > four + .2 * #onsets then split = 3 end
  end
  local size = split * bar
  if options.zero then
    found.zero = options.zero
    for _, o in ipairs(onsets) do o.place = round((o.at - options.zero) / beat * split) end
  else
    beat = follow(onsets, beat, split, options.keep_tempo)
    local shift = downbeat(onsets, split, bar)
    for _, o in ipairs(onsets) do o.place = o.place + shift end
    -- Lined up by the notes on the beat, as swing would pull it late
    local late = {}
    for _, o in ipairs(onsets) do if o.place % split == 0 then late[#late + 1] = o.at - o.place * beat / split end end
    if #late < 3 then late = {} for _, o in ipairs(onsets) do late[#late + 1] = o.at - o.place * beat / split end end
    found.zero = median(late)
    -- A pick-up: the first whole bar comes after it
    if shift > 0 and size - shift <= split then
      found.zero, found.pickup = found.zero + bar * beat, true
      for _, o in ipairs(onsets) do o.place = o.place - size end
    end
  end
  for _, o in ipairs(onsets) do o.step = round((o.at - found.zero) / beat * split) end
  -- One last note on the next downbeat closes the loop and isn't part of it
  local last = onsets[#onsets].step
  local bars = floor(last / size) + 1
  if bars > 1 and last % size == 0 and L.loop_for(bars - 1) == bars - 1 and #onsets > 3 then bars = bars - 1 found.closed = true end
  found.beat, found.split, found.bar, found.bars = beat, split, bar, math.max(1, bars)
  local again = not options.zero and repeats(onsets, size, found.bars)
  -- A repeated part may stop short in its last round, so the round before that is used
  if again then
    local whole = floor(found.bars / again)
    found.loop = { from = (whole - 1) * again, bars = again, again = true }
  else found.loop = { from = 0, bars = options.zero and found.bars or L.loop_for(found.bars) } end
  return found
end

-- Moves where the bar starts, by beats.
function L.move_start(found, beats)
  found.zero = found.zero + beats * found.beat
  found.pickup = true -- what comes before it leads back into the loop
end

-- 119.9 played by hand means 120. The shorter the playing (span, in seconds), the less its tempo is certain.
function L.tidy_tempo(beat, span)
  local bpm = 60 / beat
  if abs(bpm - round(bpm)) < math.max(.12, math.min(.4, bpm * .015 / math.max(1, span or 60))) then return round(bpm) end
  return round(bpm * 10) / 10
end

-- Splits a long history into phrases, oldest first.
function L.phrases(notes)
  local sorted, list = {}, {}
  for i, n in ipairs(notes) do sorted[i] = n end
  table.sort(sorted, function(a, b) return a.at < b.at end)
  local now, till
  for _, n in ipairs(sorted) do
    if not now or n.at - till > L.GAP then now, till = {}, n.off list[#list + 1] = now end
    now[#now + 1] = n
    till = math.max(till, n.off)
  end
  for _, p in ipairs(list) do -- the end matters most
    local first = p[#p].at - L.LONGEST
    while p[1].at < first do table.remove(p, 1) end
  end
  return list
end

-- What goes in the loop: notes and other events with places in beats from its start.
-- tighten: 0 to 1, how far notes go to the grid.
function L.cut(phrase, found, tighten)
  local from, length = found.loop.from * found.bar, found.loop.bars * found.bar
  local early = .12 -- beats: a note just before the line belongs to it
  local out = {}
  local function place(at) return (at - found.zero) / found.beat end
  for _, n in ipairs(phrase) do
    local at = place(n.at)
    local on_grid = round(at * found.split) / found.split
    at = at + (on_grid - at) * (tighten or 0)
    local long = (n.off - n.at) / found.beat
    local rel = at - from
    if found.loop.from == 0 and rel < -early and rel >= -found.bar and found.pickup then rel = rel + length end -- a pick-up leads back into the loop
    if rel >= -early and rel < length - early then
      rel = math.max(0, rel)
      out[#out + 1] = { at = rel, off = math.min(length, math.max(rel + .02, rel + long)), pitch = n.pitch, velocity = n.velocity, channel = n.channel }
    end
  end
  table.sort(out, function(a, b) return a.at < b.at end)
  -- The same key can't start again while it is held
  local held = {}
  for _, n in ipairs(out) do
    local key = n.channel * 128 + n.pitch
    if held[key] and held[key].off > n.at then held[key].off = math.max(held[key].at + .01, n.at) end
    held[key] = n
  end
  local others = {}
  for _, e in ipairs(phrase.others or {}) do
    local rel = place(e.at) - from
    if rel >= -early and rel < length then others[#others + 1] = { at = math.max(0, rel), bytes = e.bytes } end
  end
  return out, others, length
end

-- Everything the window or the action needs for a phrase. how: "set", "fit", "played" or "along".
function L.work_out(phrase, how, bar, tempo, beat)
  if how == "along" then return L.analyse(phrase, { bar = phrase.bar, beat = 1, zero = phrase.zero }) end -- counted in beats already
  if how == "played" then return L.analyse(phrase, { bar = bar, beat = 60 / tempo, keep_tempo = true }) end
  return L.analyse(phrase, { bar = bar, beat = beat, hint = how == "fit" and tempo or nil })
end

-- ---------------------------------------------------------------- REAPER ---
-- REAPER keeps the MIDI that comes in, whether or not anything records. Its own actions hand it out,
-- so nothing here has to be running while you play.

local r = reaper
local ALL_INPUTS = 4096 + (63 << 5)
local RECENT, EVERYTHING = 40211, 40212 -- for armed and selected tracks

local function read_item(item)
  local take, notes = r.GetActiveTake(item), { others = {} }
  local _, count = r.MIDI_CountEvts(take)
  for i = 0, count - 1 do
    local _, _, _, from, to, channel, pitch, velocity = r.MIDI_GetNote(take, i)
    notes[i + 1] = { at = r.MIDI_GetProjTimeFromPPQPos(take, from), off = r.MIDI_GetProjTimeFromPPQPos(take, to), pitch = pitch, velocity = velocity, channel = channel }
  end
  local ok, data = r.MIDI_GetAllEvts(take, "")
  local at, ppq = 1, 0
  while ok and at <= #data do
    local offset, _, bytes, after = string.unpack("i4Bs4", data, at)
    at, ppq = after, ppq + offset
    local kind = #bytes > 0 and bytes:byte(1) & 0xf0 or 0
    if kind >= 0xa0 and kind <= 0xe0 and not (kind == 0xb0 and bytes:byte(2) == 123) then -- 123 marks the item's end
      notes.others[#notes.others + 1] = { at = r.MIDI_GetProjTimeFromPPQPos(take, ppq), bytes = bytes }
    end
  end
  return notes
end

-- The track that gets the item: the selected one, or else one that's armed.
function L.target()
  local track = r.GetSelectedTrack(0, 0)
  if track then return track end
  for i = 0, r.CountTracks(0) - 1 do local t = r.GetTrack(0, i) if r.GetMediaTrackInfo_Value(t, "I_RECARM") == 1 then return t end end
end

-- Returns phrases, oldest first. The last has along = true if it was played with the song.
function L.collect()
  if r.GetPlayState() & 4 ~= 0 then return {}, "REAPER is recording" end
  local target = L.target()
  local input = target and math.floor(r.GetMediaTrackInfo_Value(target, "I_RECINPUT")) or -1
  if input < 0 or input & 4096 == 0 then input = ALL_INPUTS end
  local phrases = {}
  r.PreventUIRefresh(1)
  r.Undo_BeginBlock2(0)
  local cursor, tracks, items = r.GetCursorPositionEx(0), {}, {}
  local from, to = r.GetSet_ArrangeView2(0, false, 0, 0)
  for i = 0, r.CountTracks(0) - 1 do local t = r.GetTrack(0, i) tracks[i + 1] = { t, r.IsTrackSelected(t), r.GetMediaTrackInfo_Value(t, "I_RECARM") } end
  for i = 0, r.CountSelectedMediaItems(0) - 1 do items[i + 1] = r.GetSelectedMediaItem(0, i) end
  -- A track of its own for a moment, so nobody else's items are touched
  local index = r.CountTracks(0)
  r.InsertTrackAtIndex(index, false)
  local own = r.GetTrack(0, index)
  local ok, problem = xpcall(function()
    r.SetMediaTrackInfo_Value(own, "I_RECINPUT", input) r.SetMediaTrackInfo_Value(own, "I_RECMON", 0) r.SetMediaTrackInfo_Value(own, "I_RECARM", 1)
    r.SetOnlyTrackSelected(own)
    local function fetch(action)
      r.SetEditCurPos2(0, r.GetProjectLength(0) + 10.0625, false, false)
      local put = r.GetCursorPositionEx(0)
      r.Main_OnCommandEx(action, 0, 0)
      local item = r.GetTrackMediaItem(own, 0)
      if not item then return end
      local notes, free = read_item(item), math.abs(r.GetMediaItemInfo_Value(item, "D_POSITION") - put) < .001
      r.DeleteTrackMediaItem(own, item)
      return notes, free
    end
    local every = fetch(EVERYTHING)
    if every then
      phrases = L.phrases(every)
      for _, p in ipairs(phrases) do
        p.others = {}
        for _, e in ipairs(every.others) do if e.at >= p[1].at - .5 and e.at <= p[#p].at + L.GAP then p.others[#p.others + 1] = e end end
      end
    end
    local recent, free = fetch(RECENT)
    if recent and not free and #recent > 0 then -- played with the song, and still where it was played
      local function beats(t) return r.TimeMap2_timeToQN(0, t) end
      for _, n in ipairs(recent) do n.at, n.off = beats(n.at), beats(n.off) end
      for _, e in ipairs(recent.others) do e.at = beats(e.at) end
      table.sort(recent, function(a, b) return a.at < b.at end)
      local _, start, stop = r.TimeMap_QNToMeasures(0, recent[1].at + .12)
      recent.along, recent.zero, recent.bar = true, start, stop - start
      -- The same notes are in the whole history too
      local left = #recent
      while #phrases > 0 and #phrases[#phrases] <= left do
        local p, same = phrases[#phrases], true
        for i, n in ipairs(p) do if recent[left - #p + i].pitch ~= n.pitch or recent[left - #p + i].velocity ~= n.velocity then same = false end end
        if not same then break end
        left, phrases[#phrases] = left - #p, nil
      end
      phrases[#phrases + 1] = recent
    end
  end, debug.traceback)
  r.DeleteTrack(own)
  for _, t in ipairs(tracks) do r.SetTrackSelected(t[1], t[2]) end
  for _, t in ipairs(tracks) do if r.GetMediaTrackInfo_Value(t[1], "I_RECARM") ~= t[3] then r.SetMediaTrackInfo_Value(t[1], "I_RECARM", t[3]) end end
  r.SelectAllMediaItems(0, false)
  for _, i in ipairs(items) do if r.ValidatePtr2(0, i, "MediaItem*") then r.SetMediaItemSelected(i, true) end end
  r.SetEditCurPos2(0, cursor, false, false)
  r.GetSet_ArrangeView2(0, true, 0, 0, from, to)
  r.Undo_EndBlock2(0, "Capture MIDI: look", 0)
  r.PreventUIRefresh(-1)
  if not ok then error(problem, 0) end
  return phrases, #phrases == 0 and "Nothing has been played yet" or nil
end

function L.project()
  local at = r.GetCursorPositionEx(0)
  local top, bottom, tempo = r.TimeMap_GetTimeSigAtTime(0, at)
  local empty = r.CountMediaItems(0) == 0 and r.CountTempoTimeSigMarkers(0) == 0
  return { tempo = tempo, bar = 4 * top / bottom, empty = empty, markers = r.CountTempoTimeSigMarkers(0) > 0 }
end

-- Puts the loop in the project. how "set" changes the project's tempo first.
function L.insert(phrase, found, how, tighten)
  local notes, others, length = L.cut(phrase, found, tighten)
  if #notes == 0 then return nil, "There are no notes in the loop" end
  r.Undo_BeginBlock2(0)
  r.PreventUIRefresh(1)
  local track = L.target()
  if not track then
    r.InsertTrackAtIndex(r.CountTracks(0), true)
    track = r.GetTrack(0, r.CountTracks(0) - 1)
    r.SetOnlyTrackSelected(track)
  end
  local start -- in beats
  if how == "along" then start = found.zero + found.loop.from * found.bar
  else
    local cursor = r.TimeMap2_timeToQN(0, r.GetCursorPositionEx(0)) -- the bar it is in stays the same when the tempo changes
    if how == "set" then r.SetCurrentBPM(0, L.tidy_tempo(found.beat, found.span), false) end
    _, start = r.TimeMap_QNToMeasures(0, cursor + .001)
  end
  local function seconds(beat) return r.TimeMap2_QNToTime(0, start + beat) end
  local item = r.CreateNewMIDIItemInProj(track, start, start + length, true)
  local take = r.GetActiveTake(item)
  local function ppq(beat) return math.floor(r.MIDI_GetPPQPosFromProjQN(take, start + beat) + .5) end
  for _, n in ipairs(notes) do r.MIDI_InsertNote(take, false, false, ppq(n.at), math.max(ppq(n.at) + 1, ppq(n.off)), n.channel, n.pitch, n.velocity, true) end
  for _, e in ipairs(others) do r.MIDI_InsertEvt(take, false, false, ppq(e.at), e.bytes) end
  r.MIDI_Sort(take)
  r.GetSetMediaItemTakeInfo_String(take, "P_NAME", "Captured", true)
  r.SelectAllMediaItems(0, false) r.SetMediaItemSelected(item, true)
  r.PreventUIRefresh(-1)
  r.UpdateArrange() r.UpdateTimeline()
  r.Undo_EndBlock2(0, "Capture MIDI", -1)
  return item, nil, seconds(0)
end

return L
