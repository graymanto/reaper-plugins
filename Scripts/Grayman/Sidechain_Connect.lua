-- @description Sidechain: connect two selected tracks
-- @author Graham
-- @version 0.1
-- @about Select two tracks and run this. A menu offers every sidechain between them. It doesn't need ReaImGui.

local r = reaper
local TITLE = "Sidechain: connect"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local L = dofile(dir .. "Sidechain_lib.lua")
if r.CountSelectedTracks(0) ~= 2 then r.MB("Select two tracks: the trigger, and the one with the plugin.", TITLE, 0) return end

local items, actions = {}, {}
local function add(text, action) items[#items + 1] = text:gsub("[|#!<>]", " ") actions[#actions + 1] = action end
local a, b = r.GetSelectedTrack(0, 0), r.GetSelectedTrack(0, 1)
for _, way in ipairs({ { a, b }, { b, a } }) do
  local src, dst = way[1], way[2]
  local to = L.track_name(src) .. " to " .. L.track_name(dst) .. ": "
  if L.can_connect(src, dst) then
    for _, e in ipairs(L.listeners(dst)) do
      for _, input in ipairs(e.inputs) do add(to .. e.name .. (#e.inputs > 1 and " - " .. input.name or ""), function() return L.connect(src, e, input) end) end
    end
    add(to .. "add ReaComp", function() return L.connect_new(src, dst, "ReaComp") end)
  end
end
if #items == 0 then r.MB("These tracks already feed each other, so a sidechain would be feedback.", TITLE, 0) return end

local x, y = r.GetMousePosition()
gfx.init(TITLE, 1, 1, 0, x, y) -- the menu needs a window to belong to
gfx.x, gfx.y = gfx.mouse_x, gfx.mouse_y
local choice = gfx.showmenu(table.concat(items, "|"))
gfx.quit()
if choice > 0 then
  local ok, why = actions[choice]()
  if not ok then r.MB(why or "That didn't work.", TITLE, 0) end
end
