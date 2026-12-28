-- @noindex
-- Remote controls: reads a hardware MIDI controller's knobs and buttons for the Device Strip.
-- Load with: local M = dofile(script_dir .. "Remote_lib.lua")

local r = reaper
local M = {}
local SECTION, KEY = "GraymanRemoteControls", "controller"
M.KNOBS = 8
M.BUTTONS = { { "prev_page", "Previous page" }, { "next_page", "Next page" }, { "prev_device", "Previous device" }, { "next_device", "Next device" } }
-- How a knob reports its movement. Endless ones send steps, not positions.
M.MODES = { { "absolute", "Position (most knobs)" }, { "twos", "Endless, 1 up and 127 down" }, { "offset", "Endless, 65 up and 63 down" }, { "sign", "Endless, 1 up and 65 down" } }

-- A control's address, such as "3:176:20" for device 3, CC on channel 1, number 20.
local function address(device, status, number) return device .. ":" .. status .. ":" .. number end
function M.describe(control)
  local _, status, number = control:match("^(%d+):(%d+):(%d+)$")
  status = tonumber(status)
  return (status & 0xf0 == 0xb0 and "CC " or "Note ") .. number .. ", channel " .. (status & 15) + 1
end

function M.load()
  local map = { knobs = {}, buttons = {}, mode = "absolute", pickup = true }
  for key, value in r.GetExtState(SECTION, KEY):gmatch("([%w_]+)=([^;]+)") do
    local n = tonumber(key:match("^knob(%d)$"))
    if n then map.knobs[n] = value
    elseif key == "mode" then map.mode = value
    elseif key == "pickup" then map.pickup = value == "1"
    else map.buttons[key] = value end
  end
  return map
end
function M.save(map)
  local out = { "mode=" .. map.mode, "pickup=" .. (map.pickup and 1 or 0) }
  for i = 1, M.KNOBS do if map.knobs[i] then out[#out + 1] = "knob" .. i .. "=" .. map.knobs[i] end end
  for _, b in ipairs(M.BUTTONS) do if map.buttons[b[1]] then out[#out + 1] = b[1] .. "=" .. map.buttons[b[1]] end end
  r.SetExtState(SECTION, KEY, table.concat(out, ";"), true)
end
function M.any(map) return next(map.knobs) ~= nil or next(map.buttons) ~= nil end

-- Everything that came in since the last call, oldest first: { control, value, cc }
function M.reader()
  local last = r.MIDI_GetRecentInputEvent(0)
  return function()
    local found, newest, i = {}, nil, 0
    while i < 500 do
      local seq, bytes, _, device = r.MIDI_GetRecentInputEvent(i)
      if not seq or seq == 0 or seq == last then break end
      newest = newest or seq
      if bytes and #bytes >= 3 then
        local status, number, value = bytes:byte(1, 3)
        local kind = status & 0xf0
        -- A note's release shares its address with the press.
        if kind == 0xb0 then found[#found + 1] = { control = address(device, status, number), value = value, cc = true }
        elseif kind == 0x90 or kind == 0x80 then found[#found + 1] = { control = address(device, 0x90 | status & 15, number), value = kind == 0x90 and value or 0 } end
      end
      i = i + 1
    end
    last = newest or last
    for a = 1, #found // 2 do found[a], found[#found + 1 - a] = found[#found + 1 - a], found[a] end
    return found
  end
end

-- Guesses the mode from what one knob sent while it was turned.
function M.guess(values)
  if #values < 4 then return "absolute" end
  local seen, kinds, twos, offset, sign = {}, 0, true, true, true
  for _, v in ipairs(values) do
    if not seen[v] then seen[v] = true kinds = kinds + 1 end
    twos = twos and (v >= 1 and v <= 8 or v >= 120)
    offset = offset and v >= 56 and v <= 72 and v ~= 64
    sign = sign and (v >= 1 and v <= 8 or v >= 65 and v <= 72)
  end
  if kinds > #values / 2 then return "absolute" end -- positions change with every message, steps repeat
  if sign and not twos and not offset then return "sign" end
  return twos and "twos" or offset and "offset" or "absolute"
end
-- A step from an endless knob, as a share of its whole range.
function M.step(mode, value)
  local d
  if mode == "twos" then d = value < 64 and value or value - 128
  elseif mode == "offset" then d = value - 64
  else d = value < 64 and value or 64 - value end
  return d / 128
end

-- Learning: the knobs in turn, or one button. Returns nil until it is finished.
function M.learn_knobs() return { knobs = {}, values = {}, used = {} } end
function M.learn(learning, event)
  if learning.button then
    if event.value == 0 then return end
    return { button = learning.button, control = event.control }
  end
  if not event.cc then return end
  local n = learning.used[event.control]
  if not n then
    n = #learning.knobs + 1
    if n > M.KNOBS then return end
    learning.knobs[n], learning.used[event.control], learning.values[n] = event.control, n, {}
  end
  local values = learning.values[n]
  values[#values + 1] = event.value
  return #learning.knobs == M.KNOBS and #values >= 4 and learning or nil
end
-- The knobs vote on the mode, because a single one can be turned too little to tell.
function M.voted(learning)
  local votes, best = {}, "absolute"
  for _, values in ipairs(learning.values) do
    local g = M.guess(values)
    if g ~= "absolute" then votes[g] = (votes[g] or 0) + 1 end
  end
  local most = 0
  for mode, n in pairs(votes) do if n > most and n >= #learning.knobs / 4 then most, best = n, mode end end
  return best
end

-- What a knob does to a control. hand keeps, for each knob, where it is and whether it has the control.
-- Returns the control's new share, or nil when the knob hasn't reached it yet.
function M.turn(map, hand, share, value)
  if map.mode ~= "absolute" then return math.max(0, math.min(1, (hand.set and math.abs(hand.set - share) < .02 and hand.set or share) + M.step(map.mode, value))) end
  local at, before = value / 127, hand.at
  hand.at = at
  if hand.set and math.abs(hand.set - share) > .02 then hand.has = false end -- moved by something else
  if not map.pickup or math.abs(at - share) <= .02 or (before and (before - share) * (at - share) <= 0) then hand.has = true end
  return hand.has and at or nil
end
return M
