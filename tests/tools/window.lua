-- The REAPER side of window.sh. ReaImGui reads the real mouse, so clicks sent to a background window never arrive.
-- This puts itself between the window's script and ReaImGui, and answers its questions about the mouse and keyboard.
--
-- A job is Lua that queues steps, which then run one per frame. A place is {x, y}, in pixels from the window's contents.
--   click(p, o)  drag(p, q, o)  hover(p)   o: { b = 1 for the right button, double = true, mods = { Shortcut = true } }
--                                          Shortcut is Cmd on a Mac. early = true lets the modifier go before the button.
--   drop()                                 ends a drag made with { hold = true }, so it can be looked at halfway
--   menu("Text")                           picks an item from the open menu, by its text
--   key("Delete", mods)  wheel(1)          one key press, one step of the wheel
--   typed("##id", "text")  find("text")    fills a text field, or the search field
--   size(w, h)                             resizes the window
--   say(function(S, X) return ... end)     adds to the answer. S and X come from the window's own probe, if it has one.
--   run(function(S, X) ... end)  pause(n)
--   shot(w, h)                             gives the window a new name and place, which makes REAPER repaint it, even when
--                                          it is covered. Then take the picture with the computer-use tools.
--   quit()
local r = reaper
package.path = r.ImGui_GetBuiltinPath() .. "/?.lua;" .. package.path
local real = require "imgui" "0.9"
local fake = setmetatable({}, { __index = real })
local V = { x = -1, y = -1, mods = {}, title = "Test window" }
local ctx, last, pushed, top, pictures = nil, nil, nil, 0, 0
local wx, wy, queue, out, busy = 0, 0, {}, {}, true
local S, X

local function add(...) for _, f in ipairs { ... } do queue[#queue + 1] = f end end
local function answer()
  local f = io.open(OUT .. "result.tmp", "w") f:write(table.concat(out, "\n"), V.bad and "\nNO SIZE: " .. V.bad or "", "\nDONE\n") f:close()
  os.rename(OUT .. "result.tmp", OUT .. "result.txt")
  out, busy, V.bad = {}, false, nil
end
local function step()
  V.press, V.release, V.double = nil, nil, nil
  if V.up then V.up, pushed = nil, nil end
  if #queue > 0 then
    local ok, problem = pcall(table.remove(queue, 1), S, X)
    if not ok then out[#out + 1] = "ERROR " .. tostring(problem) end
    return
  end
  if busy then answer() end
  local f = io.open(OUT .. "job.lua") if not f then return end
  f:close()
  local job, problem = loadfile(OUT .. "job.lua") os.remove(OUT .. "job.lua")
  busy = true
  if job then local ok, e = pcall(job) if not ok then out[#out + 1] = "ERROR " .. tostring(e) end else out[#out + 1] = "ERROR " .. problem end
end
-- Windows with a probe give it their state.
local function probe(s, x) S, X = s, x end
ENVELOPE_PROBE, CHAIN_PROBE, SONG_PROBE, LIBRARY_PROBE = probe, probe, probe, probe

local function inside()
  local a, b = real.GetItemRectMin(ctx) local c, d = real.GetItemRectMax(ctx)
  return V.on and V.x + wx >= a and V.x + wx < c and V.y + wy >= b and V.y + wy < d
end
function fake.Begin(c, _, ...)
  step()
  local visible, open = real.Begin(c, V.title, ...)
  ctx, wx, wy = c, real.GetWindowPos(c)
  if visible then top = select(2, real.GetCursorScreenPos(c)) - wy end
  return visible, open and not V.quit
end
function fake.SetNextWindowSize(c, w, h, cond) if V.size then real.SetNextWindowSize(c, V.size[1], V.size[2], real.Cond_Always) else real.SetNextWindowSize(c, w, h, cond) end end
function fake.SetNextWindowSizeConstraints(c, ...)
  if V.pos then real.SetNextWindowPos(c, V.pos[1], V.pos[2], real.Cond_Always) V.pos = nil end
  real.SetNextWindowSizeConstraints(c, ...)
end
function fake.SetNextWindowDockID() end
function fake.GetMousePos(c) if V.on then return V.x + wx, V.y + wy end return real.GetMousePos(c) end
function fake.GetMouseDragDelta() return V.x - (V.x0 or V.x), V.y - (V.y0 or V.y) end
function fake.GetMouseWheel() local w = V.wheel or 0 V.wheel = nil return w, 0 end
function fake.IsItemHovered(_, flags) if flags then return false end return inside() and (not pushed or pushed == last) or false end
function fake.IsWindowHovered(c, ...) return V.on or real.IsWindowHovered(c, ...) end
function fake.IsWindowFocused() return true end
function fake.InvisibleButton(c, id, w, h, flags)
  last, V.act = id, nil
  if w <= 0 or h <= 0 then V.bad = (V.bad or "") .. id .. " " end -- ReaImGui stops the script for this
  real.InvisibleButton(c, id, w, h, flags)
  if V.press == 0 and inside() then pushed, V.act = id, "on" end
  if V.release == 0 and pushed == id then V.act = "off" return inside() end
  return false
end
function fake.IsItemActivated() return V.act == "on" end
function fake.IsItemDeactivated() return V.act == "off" end
function fake.IsItemActive(c) return last and pushed == last and V.down == 0 or real.IsItemActive(c) end
function fake.IsItemClicked(_, b) return V.press == (b or 0) and inside() end
function fake.IsMouseClicked(_, b) return V.press == b end
function fake.IsMouseDown(_, b) return V.down == b end
function fake.IsMouseReleased(_, b) return V.release == b end
function fake.IsMouseDoubleClicked(_, b) return V.double and b == 0 or false end
function fake.IsKeyDown(_, k) for m in pairs(V.mods) do if k == real["Mod_" .. m] then return true end end return false end
function fake.IsKeyPressed(_, k) if V.key and k == real["Key_" .. V.key] then V.key = nil return true end return false end
local function picked(c, text) if V.menu and text:match("^[^#]*") == V.menu then V.menu = nil real.CloseCurrentPopup(c) return true end end
function fake.MenuItem(c, text, ...) return picked(c, text) or real.MenuItem(c, text, ...) end
function fake.Selectable(c, text, ...) return picked(c, text) or real.Selectable(c, text, ...) end
function fake.InputText(c, id, text, ...)
  last = id
  local changed, new = real.InputText(c, id, text, ...)
  if V.type and V.type[1] == id then new, V.type = V.type[2], nil return true, new end
  return changed, new
end
function fake.InputTextWithHint(c, id, hint, text, ...)
  last = id
  local changed, new = real.InputTextWithHint(c, id, hint, text, ...)
  if V.find or V.type and V.type[1] == id then new, V.find, V.type = V.find or V.type[2], nil, nil return true, new end
  return changed, new
end
package.loaded.imgui = function() return fake end

local function at(p) V.on, V.x, V.y = true, p[1], p[2] + top end
function pause(n) for _ = 1, n or 1 do add(function() end) end end
local function let_go(b) add(function() V.release, V.down, V.up = b, nil, true end) pause(2) add(function() V.mods = {} end) end
local function press(p, o) add(function() V.mods = o.mods or {} at(p) end, function() end, function() V.press, V.down, V.double, V.x0, V.y0 = o.b or 0, o.b or 0, o.double, V.x, V.y end) end
function click(p, o) o = o or {} press(p, o) let_go(o.b or 0) end
function drag(p, q, o)
  o = o or {} press(p, o)
  for i = 1, 4 do add(function() at { p[1] + (q[1] - p[1]) * i / 4, p[2] + (q[2] - p[2]) * i / 4 } end) end
  pause(1)
  if o.early then add(function() V.mods = {} end) pause(3) end
  if not o.hold then let_go(o.b or 0) end
end
function drop() let_go(0) end
function hover(p) add(function() at(p) end) pause(2) end
function menu(text) add(function() V.menu = text end) pause(3) add(function() if V.menu then V.menu = nil error("no item \"" .. text .. "\" in an open menu") end end) end
function key(k, mods) add(function() V.mods, V.key = mods or {}, k end) pause(2) add(function() V.mods, V.key = {}, nil end) end
function wheel(n) add(function() V.wheel = n end) pause(1) end
function typed(id, text) add(function() V.type = { id, text } end) pause(3) end
function find(text) add(function() V.find = text end) pause(3) end
function size(w, h) add(function() V.size = { w, h } end) pause(3) end
function run(f) add(f) pause(2) end
function say(f) add(function(...) out[#out + 1] = type(f) == "function" and tostring(f(...)) or tostring(f) end) end
function shot(w, h)
  add(function() pictures = pictures + 1 V.title, V.pos = "Test picture " .. pictures, { 280, 262 } if w then V.size = { w, h } end end) pause(4)
  say(function() return ("Picture ready: the window called \"%s\""):format(V.title) end)
end
function quit() add(function() answer() V.quit = true end) end

pause(3) out[1] = "Opened " .. WINDOW
dofile(ROOT .. "Scripts/Grayman/" .. WINDOW)
