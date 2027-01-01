-- Tests for Envelope_curve.lua, and in REAPER for Envelope_lib.lua too: lua tests/Envelope_test.lua
local here = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or "./"
local V = dofile(here .. "../Scripts/Grayman/Envelope_curve.lua")
local out, passed, failed = {}, 0, 0
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 out[#out + 1] = ("FAILED: %s (line %d)"):format(what, debug.getinfo(2, "l").currentline) end end
local function near(a, b, by) return a and b and math.abs(a - b) <= (by or 1e-6) end
local function curve(...) local list = {} for i, p in ipairs { ... } do list[i] = V.point(table.unpack(p)) end return list end
local function in_order(points) for i = 2, #points do if points[i].t < points[i - 1].t - 1e-9 then return false end end return true end
local function furthest(a, b, from, to) local worst = 0 for i = 0, 997 do local t = from + (to - from) * (i + .37) / 998 worst = math.max(worst, math.abs(V.at(a, t) - V.at(b, t))) end return worst end
local seed = 7
local function random() seed = (seed * 1103515245 + 12345) % 2147483648 return seed / 2147483648 end
local function any(n) local list, t = {}, random() for i = 1, n do list[i] = V.point(t, random(), math.floor(random() * 6), random() * 2 - 1) t = t + (random() < .15 and 0 or random()) end return list end

-- Shapes, against what REAPER 7.86 gives
check(near(V.ease(2, 0, .1), .028) and near(V.ease(3, 0, .1), .271) and near(V.ease(4, 0, .1), .001), "bent shapes")
for _, x in ipairs { { -1, .1, .8461 }, { -.5, .3, .6735 }, { 0, .1, .0699 }, { .5, .7, .3265 }, { 1, .9, .1539 } } do check(near(V.ease(5, x[1], x[2]), x[3], 1e-4), "bezier " .. x[1]) end
local jump = curve({ 0, .2 }, { 1, .2 }, { 1, .8 }, { 2, .8 })
check(near(V.at(jump, 1), .8) and near(V.at(jump, 1, true), .2) and near(V.at(jump, -5), .2) and near(V.at(jump, 9), .8), "two points at one time")

-- Taking a section out and putting it back must leave the curve as it looked, whatever it was
local worst, tidy = 0, true
for i = 1, 400 do
  local points = any(2 + math.floor(random() * 12))
  local span = points[#points].t + 1
  local from = random() * span local to = from + .01 + random() * span
  local cut = V.cut(points, from, to)
  local back = V.join(cut, cut.inner, 0)
  worst = math.max(worst, furthest(points, back, -.5, span + 1)) tidy = tidy and in_order(back)
  local set = V.join(cut, V.level(cut, .5), .02)
  tidy = tidy and in_order(set)
  worst = math.max(worst, furthest(points, set, -.5, from - 1e-6), furthest(points, set, to + 1e-6, to + span))
  tidy = tidy and near(V.at(set, (from + to) / 2), .5)
end
check(worst < .004, ("the rest of the curve stays put (%.4f)"):format(worst)) check(tidy, "in order")

-- Bent lines are cut into few others
local total, most = 0, 0
for i = 1, 200 do
  local shape = 2 + i % 4
  local bent = curve({ 0, random(), shape, random() * 1.6 - .8 }, { 1, random() })
  local at = .1 + random() * .8
  local halves = V.join(V.cut(bent, at, 1), V.cut(bent, at, 1).inner, 0)
  total = total + #halves most = math.max(most, furthest(bent, halves, 0, 1))
end
check(total / 200 < 8.5 and most < .004, ("cut in few pieces: %.1f points, %.4f off"):format(total / 200, most))
out[#out + 1] = ("A bent line cut in two takes %.1f points, %.4f off at most"):format(total / 200, most)

-- Setting a level, with ramps
local flat = curve({ 0, .7 }, { 10, .7 })
local cut = V.cut(flat, 2, 4)
local zero = V.join(cut, V.level(cut, 0), .1)
check(near(V.at(zero, 2), .7) and near(V.at(zero, 2.05), .35) and near(V.at(zero, 2.1), 0) and near(V.at(zero, 3.95), .35) and near(V.at(zero, 4), .7) and near(V.at(zero, 1.9), .7) and #zero == 6, "zero with ramps")
check(near(V.at(V.join(cut, V.level(cut, 0), 0), 2.0001), 0), "without ramps it jumps")
check(#V.join(cut, V.level(cut, .7), .1) == 4 and near(V.at(V.join(cut, V.level(cut, 0), 99), 3), 0), "no ramp where none is needed, and never past the middle")
local wave = V.join(cut, V.fill(2, 4, { wave = "sine", rounds = 4 }), .01) check(#wave == 13 and near(V.at(wave, 2.25), 1) and near(V.at(wave, 2.01), 0) and near(V.at(wave, 3.99), 0), "a ramp leaves bent lines whole: " .. #wave)
local empty = V.cut({}, 1, 2) check(#V.join(empty, V.level(empty, .3), .1) == 2, "an envelope without points")

-- Shapes that repeat
local sine = V.fill(0, 4, { wave = "sine", rounds = 4 })
check(#sine == 9 and near(sine[1].u, 0) and near(V.at(sine, .5), 1) and near(V.at(sine, 1), 0) and near(V.at(sine, 3.5), 1), "sine")
local off = 0 for i = 0, 400 do off = math.max(off, math.abs(V.at(sine, i / 100) - (.5 - .5 * math.cos(i / 100 * 2 * math.pi)))) end check(off < .012, "close to a true sine")
local shifted = V.fill(0, 4, { wave = "sine", rounds = 4, phase = .3 })
off = 0 for i = 0, 396 do off = math.max(off, math.abs(V.at(shifted, i / 100) - V.at(sine, (i / 100 + .3) % 1))) end check(off < .004, "phase")
local square = V.fill(0, 2, { wave = "square", rounds = 2, width = .25, depth = .5, centre = .5, edge = .01 })
check(near(V.at(square, .1), .75) and near(V.at(square, .5), .25) and near(V.at(square, .255), .5) and near(V.at(square, 1.1), .75) and in_order(square), "square with edges")
local on = V.stepped(V.fill(2, 4, { wave = "square", rounds = 4 })) check(#on == 9 and on[1].u == 1 and on[2].u == 0 and near(on[2].t, 2.25) and on[2].shape == 1, "on and off: " .. #on)
check(#V.join(V.cut(curve({ 0, 1, 1 }), 2, 4), V.stepped(V.level(cut, 0)), 0) <= 5 and near(V.at(V.join(V.cut(curve({ 0, 1, 1 }), 2, 4), V.stepped(V.level(cut, 0)), 0), 3.9), 0), "off for a while")
local fade = V.fill(0, 8, { wave = "triangle", rounds = 8, grow = -1 })
check(near(V.at(fade, 7.5), .5 + .5 * .0625) and near(V.at(fade, 8), .5), "fades away")
check(near(V.at(V.fill(0, 8, { wave = "triangle", rounds = 8, grow = 1 }), 0), .5), "grows from nothing")
local steps = V.fill(0, 4, { wave = "steps", rounds = 4, seed = 3 }) check(near(V.at(steps, .1), V.at(steps, .9)) and not near(V.at(steps, .5), V.at(steps, 1.5), 1e-3), "random steps")
local drift = V.fill(0, 4, { wave = "drift", rounds = 4, seed = 3 }) check(near(V.at(drift, .999999, true), V.at(drift, 1), 1e-3), "random drift has no jumps")
local late = V.fill(0, 4, { wave = "up", rounds = 2 }, function(n) return n <= 1 and n * 3 or 3 + (n - 1) end) check(near(V.at(late, 1.5), .5) and near(V.at(late, 3.5), .5), "a tempo that changes")
check(near(select(2, V.bounds(V.fill(0, 4, { wave = "sine", rounds = 4, centre = .9 }))), 1), "stays inside")
for wave in pairs(V.WAVES) do for i = 1, 40 do local rounds = .1 + random() * 9 local list = V.fill(1, 3, { wave = wave, rounds = rounds, phase = random(), depth = random(), centre = random(), grow = random() * 2 - 1, edge = random() * .1, width = .05 + random() * .9 }) local low, high = V.bounds(list) check(in_order(list) and low >= 0 and high <= 1 and near(list[1].t, 1) and near(list[#list].t, 3), wave) end end

-- Changing a section
local part = curve({ 0, .4, 3 }, { 1, .6, 1 }, { 2, .5, 5, .4 }, { 4, .4 })
check(near(V.bounds(V.adjust(part, .5, 0)), .45) and near(V.at(V.adjust(part, -1, 0), 0), .6) and near(V.at(V.adjust(part, 1, .1), 1.5), .7), "scale, invert and offset")
local clipped = V.adjust(curve({ 0, 0 }, { 1, 1 }), 1, .5) check(near(V.at(clipped, .25), .75) and near(V.at(clipped, .5), 1) and near(V.at(clipped, .75), 1), "a limit keeps the line straight up to it")
local back = V.reversed(part) check(near(V.at(back, .7), V.at(part, 3.3)) and near(V.at(back, 2.5), V.at(part, 1.5)) and near(V.at(back, 3.4), V.at(part, .6)), "reversed")
check(near(V.at(V.stretched(part, 2), 1), V.at(part, .5)), "stretched")
local rough = {} for i = 0, 2000 do rough[i + 1] = V.point(i / 100, .5 + .3 * math.sin(i / 200) + .02 * (random() - .5)) end
local smooth = V.smoothed(rough, .5) off = 0 for i = 100, 1900 do off = math.max(off, math.abs(V.at(smooth, i / 100) - (.5 + .3 * math.sin(i / 200)))) end check(off < .02 and #smooth < 120, ("smoothed to %d points, %.3f off"):format(#smooth, off))
local thinned = V.thin(rough, .03) check(#thinned < 150 and furthest(rough, thinned, 0, 20) <= .0301, "thinned to " .. #thinned)

-- Saved shapes
local name, again = V.pattern_from(V.pattern_text("My|shape", V.pattern(part)))
check(name == "My shape" and #again > 4, "kept as text") local twice = V.fill(0, 8, { saved = again, rounds = 2 }) check(near(V.at(twice, 5.5), 1, .01) and near(V.at(twice, 1.5), 1, .01), "a saved shape repeats")
check(not V.pattern_from("x") and not V.pattern_from("x|0,0,0") and not V.pattern_from("x|0,1,0|2") and not V.pattern_from("x|0,1,0|.5,1,0|.2,1,0|1,1,0"), "damaged text is refused")

-- Points
local four = curve({ 0, .1 }, { 1, .5 }, { 2, .9 }, { 3, .5 }) four[2].selected, four[3].selected = true, true
local moved = V.moved(four, 5, .3) check(near(moved[3].t, 3) and near(moved[2].t, 2) and near(moved[3].u, 1) and near(moved[2].u, .6), "together, and not past the others")
check(#V.without_selected(four) == 2 and #V.added(four, 1.5, 2) == 5 and near(V.added(four, 1.5, 2)[3].u, 1), "added and removed") check(four[2].t == 1 and #four == 4, "the list given stays as it was")
local s = {} local x, y = 0, .5 for i = 1, 300 do local nx, ny = x + (random() - .4) * .1, random() s = V.stroke(s, x, y, nx, ny) check(in_order(s) and near(V.at(s, nx, true), ny, 1e-6) or nx == x, "stroke") x, y = nx, ny end

-- Handles: dragging one to where it can be gives the same bend back, and the nearest one otherwise
for i = -20, 20 do local x1, y1, x2, y2 = V.handles(i / 20) check(near(V.tension_at(1, x1, y1, 200, 90), i / 20, .003) and near(V.tension_at(2, x2, y2, 200, 90), i / 20, .003), "handle at " .. i / 20) end
check(near(V.tension_at(1, 3, -2, 100, 100), 1, .01) and near(V.tension_at(1, -1, 4, 100, 100), -1, .01), "a handle stops at its ends")
-- Boxes
local grid = curve({ 0, .1 }, { 1, .5, 5 }, { 2, .9, 1 }, { 3, .5 }) local boxed = V.boxed(grid, 2.5, .5, .95, .4)
check(not boxed[1].selected and boxed[2].selected and boxed[3].selected and not boxed[4].selected and not grid[2].selected, "a box, from any corner") check(V.boxed(boxed, -1, .5, 0, 1, true)[3].selected and V.boxed(boxed, -1, .5, 0, 1, true)[1].selected and not V.boxed(boxed, -1, .5, 0, 1)[3].selected, "and adding to it")
do local counts, all = V.lines_after(V.boxed(grid, 0, 9, 0, 1)) check(all == 3 and counts[0] == 1 and counts[5] == 1 and counts[1] == 1, "the lines after") end
-- Moving a section
local bump = curve({ 0, .5 }, { 4, .5 }, { 5, 1, 5, .3 }, { 6, .5 }, { 20, .5 })
local function by(d) return function(t) return t + d end end
local went = V.carried(bump, 4, 6, by(6), { ramp = .01 }) check(near(V.at(went, 5), .5) and near(V.at(went, 11), 1) and near(V.at(went, 11.4), V.at(bump, 5.4), 1e-6) and near(V.at(went, 15), .5), "moved")
local twice_ = V.carried(bump, 4, 6, by(6), { ramp = .01, copy = true }) check(near(V.at(twice_, 5), 1) and near(V.at(twice_, 11), 1), "copied") check(near(V.at(V.carried(bump, 4, 6, by(.5), { ramp = .01 }), 5.5), 1) and near(V.at(V.carried(bump, 4, 6, by(-4), { ramp = .01 }), 1), 1), "over itself, and to the start")
check(#V.carried(bump, 3, 7, by(0), { ramp = .01 }) == #bump, "nothing added where it goes straight on: " .. #V.carried(bump, 3, 7, by(0), { ramp = .01 }))
local risen = V.carried(bump, 4, 6, by(6), { ramp = .01, rise = -.3 }) check(near(V.at(risen, 11), .7) and near(V.at(risen, 10.02), .21) and near(V.at(risen, 9.9), .5) and near(V.at(risen, 12.1), .5), "moved and lower")
check(near(V.at(V.carried(bump, 4, 6, by(0), { ramp = .01, rise = -.9 }), 5), .5) and near(V.at(V.carried(bump, 4, 6, by(0), { ramp = .01, rise = .9 }), 5), 1), "no further than it fits")
local gate = V.stepped(curve({ 0, 1, 1 }, { 2, 0, 1 }, { 3, 1, 1 }, { 9, 1, 1 })) local later_ = V.carried(gate, 2, 3, by(3), { steps = true }) check(near(V.at(later_, 2.5), 1) and near(V.at(later_, 5.5), 0) and near(V.at(later_, 6.5), 1) and near(V.at(later_, 4.9), 1), "a mute moves as a step")
for i = 1, 300 do
  local points = any(2 + math.floor(random() * 12)) local span = points[#points].t + 1
  local from = random() * span local to = from + .05 + random() * span local d = (random() - .3) * span d = math.max(d, -from)
  local copied = random() < .5 local list = V.carried(points, from, to, by(d), { ramp = 0, copy = copied })
  local worst = furthest(V.carried(points, from, to, by(d), { ramp = 0, copy = true }), list, from + d + 1e-4, to + d - 1e-4)
  for k = 1, 60 do local t = from + (to - from) * (k - .5) / 60 worst = math.max(worst, math.abs(V.at(list, t + d) - V.at(points, t))) end
  check(in_order(list) and worst < .005, ("carried anywhere (%.4f)"):format(worst))
  if copied and d > to - from then check(furthest(points, list, 0, from + d - 1e-4) < .005, "a copy leaves the rest") end
end

if reaper and ENVELOPE_LIVE ~= false then dofile(here .. "Envelope_live.lua")(check, near, out, V) end
out[#out + 1] = ("%d checks passed, %d failed"):format(passed, failed)
if RESULT then local f = io.open(RESULT, "w") f:write(table.concat(out, "\n"), "\nDONE\n") f:close() elseif reaper then reaper.ShowConsoleMsg(table.concat(out, "\n") .. "\n") else print(table.concat(out, "\n")) os.exit(failed == 0) end
