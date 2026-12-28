-- Tests Remote_lib.lua inside REAPER. It sends itself CCs from the virtual keyboard, on channel 16.
-- Run it as an action. Results go to REAPER's console, or to a file named by the global RESULT.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])")
local M = dofile(dir .. "../Scripts/Grayman/Remote_lib.lua")
local passed, failed = 0, {}
local function check(ok, what) if ok then passed = passed + 1 else failed[#failed + 1] = what .. " (line " .. debug.getinfo(2, "l").currentline .. ")" end end
local function near(a, b) return a and math.abs(a - b) < 1e-6 end

check(M.guess({ 1, 1, 2, 1, 127, 127 }) == "twos" and M.guess({ 127, 127, 126, 127 }) == "twos", "two's complement")
check(M.guess({ 65, 65, 63, 63, 65 }) == "offset" and M.guess({ 1, 1, 65, 65, 1 }) == "sign", "the other endless kinds")
check(M.guess({ 60, 61, 62, 63, 64, 65 }) == "absolute" and M.guess({ 1, 2, 3, 4, 5, 6 }) == "absolute" and M.guess({ 1, 1 }) == "absolute" and M.guess({ 30, 30, 31, 31, 32 }) == "absolute", "positions")
check(near(M.step("twos", 127), -1 / 128) and near(M.step("offset", 66), 2 / 128) and near(M.step("sign", 67), -3 / 128) and near(M.step("sign", 3), 3 / 128), "steps")

local map = { mode = "absolute", pickup = true }
local hand = {}
check(M.turn(map, hand, .5, 10) == nil and M.turn(map, hand, .5, 40) == nil, "waits below")
check(near(M.turn(map, hand, .5, 70), 70 / 127) and hand.has, "crossing picks it up")
hand.set = 70 / 127 check(near(M.turn(map, hand, 70 / 127, 90), 90 / 127), "then follows")
hand.set = 90 / 127 check(M.turn(map, hand, .1, 95) == nil, "lets go when something else moves it")
hand = {} check(near(M.turn(map, hand, .5, 64), 64 / 127), "already there")
map.pickup = false check(near(M.turn(map, {}, .5, 0), 0), "or jumps, if asked")
map.mode = "twos" hand = {} check(near(M.turn(map, hand, .5, 1), .5 + 1 / 128) and near(M.turn(map, hand, 0, 127), 0), "endless")
hand = { set = .505 } check(near(M.turn(map, hand, .5, 1), .505 + 1 / 128), "small steps add up on a stepped control")

local learning, done = M.learn_knobs(), nil
for k = 1, 8 do for _, v in ipairs({ 1, 1, 127, 1 }) do check(not done, "not yet") done = M.learn(learning, { control = "3:176:" .. 20 + k, value = v, cc = true }) end M.learn(learning, { control = "3:144:60", value = 100 }) end
check(done == learning and learning.knobs[1] == "3:176:21" and learning.knobs[8] == "3:176:28" and M.voted(learning) == "twos", "eight knobs")
check(M.learn({ button = "next_page" }, { control = "3:144:60", value = 0 }) == nil and M.learn({ button = "next_page" }, { control = "3:144:60", value = 9 }).control == "3:144:60", "a button's press, not its release")
check(M.describe("3:176:21") == "CC 21, channel 1" and M.describe("3:145:60") == "Note 60, channel 2", "names")

local kept = r.GetExtState("GraymanRemoteControls", "controller")
M.save({ mode = "sign", pickup = false, knobs = { "3:176:21", nil, "3:176:23" }, buttons = { next_page = "3:144:60" } })
local back = M.load() check(back.mode == "sign" and not back.pickup and back.knobs[1] == "3:176:21" and not back.knobs[2] and back.knobs[3] == "3:176:23" and back.buttons.next_page == "3:144:60" and M.any(back), "saved")
if kept == "" then r.DeleteExtState("GraymanRemoteControls", "controller", true) check(not M.any(M.load()), "nothing at first") else r.SetExtState("GraymanRemoteControls", "controller", kept, true) end

local read = M.reader() check(#read() == 0, "nothing new")
for v = 1, 30 do r.StuffMIDIMessage(0, 0xBF, 85, v) end
r.StuffMIDIMessage(0, 0x9F, 60, 90) r.StuffMIDIMessage(0, 0x8F, 60, 0)
local wait = 0
local function finish()
  wait = wait + 1
  if wait < 6 then return r.defer(finish) end
  local got = read()
  local ordered = #got == 32
  for v = 1, 30 do ordered = ordered and got[v].value == v and got[v].cc and got[v].control:find(":191:85$") ~= nil end
  check(ordered, "messages in order: " .. #got)
  check(ordered and got[31].value == 90 and got[32].value == 0 and got[31].control == got[32].control, "a note")
  check(#read() == 0, "each only once")
  local text = ("%d checks passed, %d failed\n%s\n"):format(passed, #failed, table.concat(failed, "\n"))
  if RESULT then local f = io.open(RESULT, "w") f:write(text, "DONE\n") f:close() else r.ShowConsoleMsg(text) end
end
r.defer(finish)
