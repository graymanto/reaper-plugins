-- @description MIDI editor: keep key snap in the project's key
-- @author Graham
-- @version 0.1
-- @about Runs in the background. The MIDI editor's key follows the project key set in Note FX, and choosing a key in the editor changes the project key. Run it again to stop.

local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local K = dofile(dir .. "Key_lib.lua")
r.set_action_options(1 | 4) -- running it again stops it, and the action shows as on
r.atexit(function() r.set_action_options(8) end)

local state, last = {}, 0
local function loop()
  local now = r.time_precise()
  if now - last > 0.25 then
    last = now
    K.sync(state)
    if state.failed then
      state.failed = false
      r.TrackCtl_SetToolTip("The MIDI editor has no scale with the notes of the project's key,\nso its key snap was left alone.", select(1, r.GetMousePosition()) + 16, select(2, r.GetMousePosition()) + 16, true)
      state.tip = now
    elseif state.tip and now - state.tip > 5 then
      state.tip = nil
      r.TrackCtl_SetToolTip("", 0, 0, false)
    end
  end
  r.defer(loop)
end
loop()
