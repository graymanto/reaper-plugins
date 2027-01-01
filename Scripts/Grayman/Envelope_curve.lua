-- @noindex
-- The curves of the Envelope Editor. Needs neither REAPER nor ReaImGui, and never changes a list it is given.
-- A curve is a list of points in order of time: { t = seconds, u = height from 0 to 1, shape = REAPER's shape, tension }.
-- A point's shape is that of the line that follows it.

local V = {}
V.LINEAR, V.SQUARE, V.SLOW, V.FAST_START, V.FAST_END, V.BEZIER = 0, 1, 2, 3, 4, 5
local EPS = 1e-9

local function clamp(v, low, high) return math.max(low, math.min(high, v)) end
V.clamp = clamp
function V.point(t, u, shape, tension) return { t = t, u = u, shape = shape or 0, tension = tension or 0 } end
local point = V.point
local function copy(p, t, u) return { t = t or p.t, u = u or p.u, shape = p.shape, tension = p.tension, selected = p.selected } end
function V.copy(points) local list = {} for i, p in ipairs(points) do list[i] = copy(p) end return list end

-- Where the two handles of a bezier are, as shares of its time and height. REAPER has one number for both.
function V.handles(tension)
  local s = math.abs(tension)
  if tension >= 0 then return .25 + .75 * s, .125 * (1 - s), .75 + .25 * s, .875 * (1 - s) end -- measured from REAPER
  return .25 * (1 - s), .125 + .875 * s, .75 * (1 - s), .875 + .125 * s
end
-- The tension that brings handle 1 or 2 nearest to a place. w and h: the size of the line on screen, for what near means.
function V.tension_at(which, x, y, w, h)
  local best, least = 0, math.huge
  local function try(tension)
    local x1, y1, x2, y2 = V.handles(tension)
    if which == 2 then x1, y1 = x2, y2 end
    local off = ((x1 - x) * w) ^ 2 + ((y1 - y) * h) ^ 2
    if off < least - 1e-12 then best, least = tension, off end
  end
  for i = -40, 40 do try(i / 40) end
  for _, step in ipairs { .01, .002 } do local from = best for i = -4, 4 do try(clamp(from + i * step, -1, 1)) end end
  return best
end

-- How far along the height a line is, from 0 to 1, when it is x of the way through its time
function V.ease(shape, tension, x)
  if x <= 0 then return 0 elseif x >= 1 then return 1 end
  if shape == 1 then return 0 end
  if shape == 2 then return x * x * (3 - 2 * x) end
  if shape == 3 then return 1 - (1 - x) ^ 3 end
  if shape == 4 then return x ^ 3 end
  if shape ~= 5 then return x end
  local x1, y1, x2, y2 = V.handles(tension)
  local low, high, m = 0, 1, .5
  for _ = 1, 26 do
    m = (low + high) / 2
    if 3 * m * (1 - m) ^ 2 * x1 + 3 * m * m * (1 - m) * x2 + m ^ 3 < x then low = m else high = m end
  end
  return 3 * m * (1 - m) ^ 2 * y1 + 3 * m * m * (1 - m) * y2 + m ^ 3
end
local function between(p, q, t) return p.u + (q.u - p.u) * V.ease(p.shape, p.tension, (t - p.t) / (q.t - p.t)) end

-- The last point at or before t, or 0
function V.before(points, t)
  local low, high = 0, #points
  while low < high do local mid = (low + high + 1) // 2 if points[mid].t <= t then low = mid else high = mid - 1 end end
  return low
end
-- The height at t. Where two points share a time it is that of the later one, or of the earlier one if arriving is set.
function V.at(points, t, arriving)
  if #points == 0 then return 0 end
  local i = V.before(points, t)
  if arriving then while i > 0 and points[i].t >= t do i = i - 1 end end
  if i == 0 then return points[1].u end
  local p, q = points[i], points[i + 1]
  return q and between(p, q, t) or p.u
end

-- Fewer points, all lines straight, never further than tolerance from the line there was
function V.thin(points, tolerance)
  local keep, stack = { [1] = true, [#points] = true }, { { 1, #points } }
  while #stack > 0 do
    local from, to = table.unpack(table.remove(stack))
    local p, q, worst, at = points[from], points[to], tolerance, nil
    for i = from + 1, to - 1 do
      local x = points[i]
      local line = q.t - p.t > EPS and p.u + (q.u - p.u) * (x.t - p.t) / (q.t - p.t) or p.u
      local off = math.abs(x.u - line)
      if off > worst then worst, at = off, i end
    end
    if at then keep[at] = true stack[#stack + 1] = { from, at } stack[#stack + 1] = { at, to } end
  end
  local list = {}
  for i, p in ipairs(points) do if keep[i] then list[#list + 1] = copy(p) end end
  return list
end

-- Part of a bent line as short straight ones
local function straight(p, q, from, to)
  local times, steps = {}, 48
  for i = 0, steps do times[i + 1] = from + (to - from) * i / steps end
  if p.shape == 5 then -- a sharp bend is over in no time, at one end of the line
    for i = 1, 24 do
      local x = (i / 25) ^ 5 * (q.t - p.t)
      for _, t in ipairs { p.t + x, q.t - x } do if t > from and t < to then times[#times + 1] = t end end
    end
    table.sort(times)
  end
  local list = {}
  for i, t in ipairs(times) do list[i] = point(t, between(p, q, t)) end
  return V.thin(list, .0015)
end
local PLACES = { .003, .012, .035, .08, .17, .29, .42, .58, .71, .83, .92, .965, .988, .997 }
-- The single bent line that is nearest to part of another, if one is near enough
local function alike(p, q, from, to)
  local a, b = between(p, q, from), between(p, q, to)
  if math.abs(b - a) < 1e-6 then return nil end
  local wanted = {}
  for i, x in ipairs(PLACES) do wanted[i] = (between(p, q, from + (to - from) * x) - a) / (b - a) end
  local allowed = .003 / math.max(.003, math.abs(b - a))
  local best, least = 0, 9
  local function off(shape, tension)
    local worst = 0
    for i, x in ipairs(PLACES) do worst = math.max(worst, math.abs(V.ease(shape, tension, x) - wanted[i])) if worst > least then break end end
    return worst
  end
  for i = -10, 10 do local o = off(5, i / 10) if o < least then best, least = i / 10, o end end
  for _, step in ipairs { .05, .025, .012, .006, .003 } do
    for _, t in ipairs { best - step, best + step } do if math.abs(t) <= 1 then local o = off(5, t) if o < least then best, least = t, o end end end
  end
  if least <= allowed then return { point(from, a, 5, best), point(to, b, 5, best) } end
end
-- One line, from t = from to t = to, as points. A bent one becomes one or two others, or short straight ones.
local function piece(p, q, from, to)
  if p.shape <= 1 or p.shape > 5 then return { point(from, between(p, q, from), p.shape), point(to, p.shape == 1 and p.u or between(p, q, to), p.shape) } end
  if from <= p.t and to >= q.t then return { copy(p, from), point(to, q.u, p.shape, p.tension) } end
  local one = alike(p, q, from, to)
  if one then return one end
  for i = 2, 8, 2 do
    local mid = from + (to - from) * i / 10
    local a = alike(p, q, from, mid)
    local b = a and alike(p, q, mid, to)
    if b then return { a[1], b[1], b[2] } end
  end
  return straight(p, q, from, to)
end
function V.flat(points) -- with straight and square lines only
  local list = {}
  for i, p in ipairs(points) do
    local q = points[i + 1]
    if q and p.shape > 1 and q.t - p.t > EPS then
      local bits = straight(p, q, p.t, q.t)
      for k = 1, #bits - 1 do list[#list + 1] = bits[k] end
    else list[#list + 1] = copy(p) end
  end
  return list
end

-- What lies between two times, with a point at each end. Nothing changes its look.
function V.clip(points, from, to)
  if #points == 0 then return {} end
  local list = {}
  local function add(p) list[#list + 1] = p end
  local first = V.before(points, from)
  while first > 1 and points[first].t >= from do first = first - 1 end
  if first == 0 then add(point(from, points[1].u)) end
  for i = math.max(1, first), #points do
    local p, q = points[i], points[i + 1]
    if p.t > to then break end
    if p.t >= from then add(copy(p)) end
    if q and q.t > from and q.t - p.t > EPS and (p.t < from or q.t > to) then
      if p.t >= from then table.remove(list) end
      local bits = piece(p, q, math.max(from, p.t), math.min(to, q.t))
      for k = 1, #bits do if k < #bits or q.t > to then add(bits[k]) end end
      if q.t > to then return list end
    end
  end
  if #list == 0 or list[1].t > from then table.insert(list, 1, point(from, V.at(points, from))) end
  if list[#list].t < to then add(point(to, list[#list].u)) end
  return list
end

-- A section taken out of a curve: what comes before, inside and after it.
function V.cut(points, from, to)
  local last = points[#points]
  local inner = V.clip(points, from, to)
  local cut = { from = from, to = to, inner = inner, points = points, left = {}, right = {} }
  if last then
    cut.left = V.clip(points, math.min(points[1].t, from), from)
    while #cut.left > 1 and cut.left[#cut.left - 1].t >= from do table.remove(cut.left) end
    cut.right = V.clip(points, to, math.max(last.t, to))
    while #cut.right > 1 and cut.right[2].t <= to do table.remove(cut.right, 1) end
    cut.left[#cut.left].u = V.at(points, from, true)
  end
  return cut
end

-- Puts something in the section. Where it starts or ends at another height than the curve around it, ramp is how
-- long, in seconds, it takes to get there, so that it doesn't click.
function V.join(cut, inner, ramp)
  local list, from, to = {}, cut.from, cut.to
  local before, after = cut.left[#cut.left], cut.right[1]
  ramp = math.min(ramp or 0, (to - from) / 2)
  if ramp > 0 and #inner > 0 then
    local first = before and math.abs(before.u - inner[1].u) > 1e-4 and from + ramp or from
    local last = after and math.abs(after.u - inner[#inner].u) > 1e-4 and to - ramp or to
    -- A long bent line only starts or ends a little later. Cutting it would take many points to draw.
    inner = V.copy(inner)
    local a, b, y, z = inner[1], inner[2], inner[#inner - 1], inner[#inner]
    if first > from and b and a.shape > 1 and b.t - a.t > ramp * 4 then a.t = first end
    if last < to and y and y.shape > 1 and z.t - y.t > ramp * 4 then z.t = last end
    if first > a.t or last < z.t then inner = V.clip(inner, math.max(first, a.t), math.min(last, z.t)) end
  end
  for i, p in ipairs(cut.left) do list[i] = copy(p) end
  local steps = #inner > 0 and inner[1].shape == 1 and inner[#inner].shape == 1
  if #list > 0 and not steps then list[#list].shape = 0 end
  for _, p in ipairs(inner) do list[#list + 1] = copy(p) end
  if #inner > 0 and not steps then list[#list].shape = 0 end
  for _, p in ipairs(cut.right) do list[#list + 1] = copy(p) end
  return V.tidy(list)
end
-- Without points that say the same as their neighbours
function V.tidy(points)
  local list = {}
  for i, p in ipairs(points) do
    local last, two = list[#list], list[#list - 1]
    if last and math.abs(last.t - p.t) < EPS and math.abs(last.u - p.u) < 1e-6 then
      last.shape, last.tension, last.selected = p.shape, p.tension, last.selected or p.selected
    elseif last and two and math.abs(two.t - p.t) < EPS then list[#list] = copy(p) -- only the outer two of three at once are heard
    else list[#list + 1] = copy(p) end
  end
  return list
end

-- A section without its points: a straight line across, or what it was before for an envelope that is only on or off
function V.cleared(cut, steps)
  if steps and #cut.points > 0 then
    local i = V.before(cut.points, cut.from)
    while i > 1 and cut.points[i].t >= cut.from - EPS do i = i - 1 end
    return V.stepped(V.join(cut, V.stepped(V.level(cut, cut.points[math.max(1, i)].u)), 0))
  end
  return V.join(cut, {}, 0)
end
-- Moves what is in a section, or a copy of it, to another place. place gives the new time of each time.
-- o: copy, steps, ramp, rise (how much higher, as far as it fits). What was at the new place is replaced, and a straight line stays behind.
function V.carried(points, from, to, place, o)
  local cut, inner = V.cut(points, from, to), {}
  local low, high = V.bounds(cut.inner)
  local rise = clamp(o.rise or 0, -low, 1 - high)
  for i, p in ipairs(cut.inner) do inner[i] = copy(p, place(p.t), p.u + rise) end
  local a, b = place(from), place(to)
  inner[1].t, inner[#inner].t = a, b
  local list = V.join(V.cut(o.copy and points or V.cleared(cut, o.steps), a, b), inner, o.steps and 0 or o.ramp)
  if o.steps then return V.stepped(list) end
  -- The ends of both places need no point where the line goes straight on
  local function own(t) for _, p in ipairs(points) do if math.abs(p.t - t) < EPS then return true end end end
  for _, t in ipairs { from, to, a, b } do
    for i = 2, #list - 1 do
      local p, q, s = list[i - 1], list[i], list[i + 1]
      if math.abs(q.t - t) < EPS and not own(t) and p.shape == 0 and q.shape == 0 and q.t - p.t > EPS and s.t - q.t > EPS and math.abs(q.u - p.u - (s.u - p.u) * (q.t - p.t) / (s.t - p.t)) < 1e-6 then table.remove(list, i) break end
    end
  end
  return list
end

-- ------------------------------------------------------------- a section's own changes ---

function V.level(cut, u) return { point(cut.from, u), point(cut.to, u) } end

function V.bounds(points)
  local low, high = 1, 0
  for _, p in ipairs(points) do low, high = math.min(low, p.u), math.max(high, p.u) end
  return low, high
end
-- Heights changed by a function, with the lines kept inside 0 and 1
local function reshaped(points, f)
  local list = {}
  for i, p in ipairs(points) do
    local q = points[i + 1]
    local u, v = f(p.u, p.t), q and f(q.u, q.t)
    list[#list + 1] = copy(p, nil, clamp(u, 0, 1))
    if q and p.shape == 0 and q.t - p.t > EPS then
      local at = {}
      for _, edge in ipairs { 0, 1 } do if (u - edge) * (v - edge) < 0 then at[#at + 1] = { (edge - u) / (v - u), edge } end end
      table.sort(at, function(a, b) return a[1] < b[1] end)
      for _, c in ipairs(at) do list[#list + 1] = point(p.t + (q.t - p.t) * c[1], c[2]) end
    end
  end
  return list
end
-- scale is around the middle of what the section covers, and may be negative.
function V.adjust(points, scale, offset)
  local low, high = V.bounds(points)
  local mid = (low + high) / 2
  return reshaped(points, function(u) return mid + (u - mid) * scale + offset end)
end
-- Only on and off, for envelopes such as mute
function V.stepped(points)
  local list = {}
  for i, p in ipairs(V.flat(points)) do
    local u, q = p.u >= .5 and 1 or 0, list[#list]
    if q and p.t - q.t < EPS then q.u = u elseif not q or q.u ~= u or i == #points then list[#list + 1] = point(p.t, u, 1) end
  end
  local out = {}
  for i, p in ipairs(list) do if i == 1 or p.u ~= out[#out].u then out[#out + 1] = p end end
  local last = points[#points]
  if #out > 0 and last.t > out[#out].t then out[#out + 1] = point(last.t, out[#out].u, 1) end
  return out
end
function V.reversed(points)
  local list, from, to = {}, points[1].t, points[#points].t
  local function mirror(t) return from + to - t end
  for i = #points, 1, -1 do
    local p, before = points[i], points[i - 1]
    local shape, tension = before and before.shape or 0, before and before.tension or 0
    if shape == 1 then -- it holds the earlier height, so the jump comes first now
      list[#list + 1] = point(mirror(p.t), p.u) list[#list + 1] = point(mirror(p.t), before.u)
    else list[#list + 1] = point(mirror(p.t), p.u, shape == 3 and 4 or shape == 4 and 3 or shape, -tension) end
  end
  return V.tidy(list)
end
function V.stretched(points, k)
  local list, from = {}, points[1].t
  for i, p in ipairs(points) do list[i] = copy(p, from + (p.t - from) * k) end
  return list
end
-- Rounds off everything shorter than about width seconds
function V.smoothed(points, width, tolerance)
  local from, to = points[1].t, points[#points].t
  if width <= 0 or to - from <= EPS then return V.copy(points) end
  local steps = math.floor(clamp((to - from) / width * 12, 32, 6000))
  local dt, values, i = (to - from) / steps, {}, 1
  for k = 0, steps do
    local t = from + k * dt
    while points[i + 1] and points[i + 1].t <= t do i = i + 1 end
    values[k] = points[i + 1] and between(points[i], points[i + 1], t) or points[i].u
  end
  local reach = math.max(1, math.floor(width / dt / 2 + .5))
  for _ = 1, 3 do -- three moving averages are close to a bell curve
    local sums, sum = {}, 0
    for k = -reach, steps + reach do sum = sum + values[clamp(k, 0, steps)] sums[k] = sum end
    for k = 0, steps do values[k] = (sums[k + reach] - (sums[k - reach - 1] or 0)) / (2 * reach + 1) end
  end
  local list = {}
  for k = 0, steps do list[k + 1] = point(from + k * dt, clamp(values[k], 0, 1)) end
  return V.thin(list, tolerance or .002)
end

-- -------------------------------------------------------------------- repeating shapes ---

local function noise(n, seed) -- the same number every time, from 0 to 1
  local x = math.sin(n * 127.1 + seed * 311.7) * 43758.5453
  return x - math.floor(x)
end
-- One round of each shape: { how far through, height from 0 to 1, shape, tension }
V.WAVES = {
  sine = function() return { { 0, 0, 2 }, { .5, 1, 2 }, { 1, 0 } } end,
  triangle = function() return { { 0, 0 }, { .5, 1 }, { 1, 0 } } end,
  up = function() return { { 0, 0 }, { 1, 1 } } end,
  down = function() return { { 0, 1 }, { 1, 0 } } end,
  square = function(_, o) return { { 0, 1 }, { o.width or .5, 1 }, { o.width or .5, 0 }, { 1, 0 } } end,
  steps = function(n, o) local u = noise(n, o.seed or 1) return { { 0, u }, { 1, u } } end,
  drift = function(n, o) return { { 0, noise(n, o.seed or 1), 2 }, { 1, noise(n + 1, o.seed or 1) } } end,
}
-- o: wave, rounds in the section, depth, centre, phase from 0 to 1, grow from -1 (fades away) to 1 (grows from nothing),
-- edge: how long a jump takes in seconds, width, seed, saved: a shape from V.pattern(). time: the time of a number of
-- rounds from the start of the section, for a tempo that changes.
function V.fill(from, to, o, time)
  local list, phase = {}, o.phase or 0
  local rounds = math.max(1e-6, o.rounds)
  time = time or function(n) return from + (to - from) * n / rounds end
  local wave = o.saved and function() return o.saved end or V.WAVES[o.wave]
  local whole = {}
  for n = math.floor(phase), math.ceil(rounds + phase) - 1 do
    for _, w in ipairs(wave(n, o)) do whole[#whole + 1] = point(n + w[1] - phase, w[2], w[3], w[4]) end
  end
  whole = V.tidy(V.clip(whole, 0, rounds))
  local grow = o.grow or 0
  for _, p in ipairs(whole) do
    local x = p.t / rounds
    local share = grow < 0 and 1 + grow * x or 1 - grow * (1 - x)
    list[#list + 1] = copy(p, time(p.t), (o.centre or .5) + (p.u - .5) * (o.depth or 1) * share)
  end
  list[1].t, list[#list].t = from, to
  local edge = o.edge or 0
  if edge > 0 then
    for i = 1, #list - 1 do
      local p, q, after = list[i], list[i + 1], list[i + 2]
      if q.t - p.t < EPS and after then q.t = p.t + math.min(edge, (after.t - q.t) / 4) end
    end
  end
  return reshaped(list, function(u) return u end)
end
-- A section as a shape that V.fill() can repeat, stretched to the whole height
function V.pattern(points)
  local flat, low, high = V.flat(points), V.bounds(points)
  local from, length, list = flat[1].t, flat[#flat].t - flat[1].t, {}
  for i, p in ipairs(flat) do list[i] = { (p.t - from) / length, high - low > 1e-6 and (p.u - low) / (high - low) or .5, p.shape } end
  return list
end
function V.pattern_text(name, pattern)
  local out = { (name:gsub("[|;\n]", " ")) }
  for _, w in ipairs(pattern) do out[#out + 1] = ("%.5g,%.5g,%d"):format(w[1], w[2], w[3]) end
  return table.concat(out, "|")
end
function V.pattern_from(text)
  local name, list = text:match("^([^|]*)|"), {}
  if not name then return nil end
  for x, u, shape in text:gmatch("|([%d%.e%-]+),([%d%.e%-]+),(%d)") do list[#list + 1] = { clamp(tonumber(x) or 0, 0, 1), clamp(tonumber(u) or 0, 0, 1), tonumber(shape) } end
  for i = 2, #list do if list[i][1] < list[i - 1][1] then return nil end end
  if #list < 2 or list[1][1] ~= 0 or list[#list][1] ~= 1 then return nil end
  return name, list
end

-- ------------------------------------------------------------------------- single points ---

-- Selects the points in a box, and with add also keeps what was selected
function V.boxed(points, t1, t2, u1, u2, add)
  if t1 > t2 then t1, t2 = t2, t1 end
  if u1 > u2 then u1, u2 = u2, u1 end
  local list = V.copy(points)
  for _, p in ipairs(list) do p.selected = p.t >= t1 and p.t <= t2 and p.u >= u1 and p.u <= u2 or add and p.selected or nil end
  return list
end
-- Which lines follow the selected points: { [shape] = how many }, and how many in all. The last point has none.
function V.lines_after(points)
  local counts, all = {}, 0
  for i = 1, #points - 1 do local p = points[i] if p.selected then counts[p.shape], all = (counts[p.shape] or 0) + 1, all + 1 end end
  return counts, all
end
-- Moves the selected points together, but not past the ones that stay, or below or above the limits
function V.moved(points, dt, du)
  local list, low, high = V.copy(points), -math.huge, math.huge
  local down, up = -math.huge, math.huge
  for i, p in ipairs(points) do
    if p.selected then
      local a, b = points[i - 1], points[i + 1]
      if a and not a.selected then low = math.max(low, a.t - p.t) end
      if b and not b.selected then high = math.min(high, b.t - p.t) end
      low = math.max(low, -p.t)
      down, up = math.max(down, -p.u), math.min(up, 1 - p.u)
    end
  end
  dt, du = clamp(dt, low, math.max(low, high)), clamp(du, math.min(down, 0), math.max(up, 0))
  for _, p in ipairs(list) do if p.selected then p.t, p.u = p.t + dt, p.u + du end end
  return list
end
function V.added(points, t, u, shape)
  local list, i = V.copy(points), V.before(points, t)
  for _, p in ipairs(list) do p.selected = nil end
  local p = point(t, clamp(u, 0, 1), shape or (list[i] and list[i].shape or 0), list[i] and list[i].tension)
  p.selected = true
  table.insert(list, i + 1, p)
  return list
end
function V.without_selected(points)
  local list = {}
  for _, p in ipairs(points) do if not p.selected then list[#list + 1] = copy(p) end end
  return list
end
-- Freehand: a line from one spot to the next, over what the stroke has drawn so far
function V.stroke(so_far, t1, u1, t2, u2)
  if t2 < t1 then t1, u1, t2, u2 = t2, u2, t1, u1 end
  if #so_far == 0 or t2 - t1 < EPS and #so_far == 1 then return { point(t1, u1), point(t2, u2) } end
  local first, last = so_far[1].t, so_far[#so_far].t
  local list = {}
  for _, p in ipairs(so_far) do if p.t < t1 then list[#list + 1] = p end end
  list[#list + 1] = point(t1, u1)
  if t2 > t1 then list[#list + 1] = point(t2, u2) end
  if last > t2 then for _, p in ipairs(so_far) do if p.t > t2 then list[#list + 1] = p end end end
  return list
end

return V
