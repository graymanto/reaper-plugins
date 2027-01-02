-- Puts the scripts of menu.txt in REAPER's action lists, and says their ids. Used by menu.sh.
local r, folder = reaper, reaper.GetResourcePath() .. "/Scripts/Grayman/"
for l in io.lines(ROOT .. "tests/tools/menu.txt") do
  local script, midi = l:match("^(%a[%w_]*) |.*|%s*(%w*)%s*$")
  if script then
    for _, section in ipairs(midi == "midi" and { 0, 32060 } or { 0 }) do
      local id = r.AddRemoveReaScript(true, section, folder .. script .. ".lua", true)
      say(script, section, id > 0 and "_" .. r.ReverseNamedCommandLookup(id) or "MISSING")
    end
  end
end
-- and the ids of those that go, if REAPER knows them
local goes = {}
for l in io.lines(ROOT .. "tests/tools/menu.txt") do goes[l:match("^%- ([%w_]+)") or ""] = true end
for l in io.lines(r.GetResourcePath() .. "/reaper-kb.ini") do
  local section, id, script = l:match('^SCR %d+ (%d+) (%S+) .*Grayman/([%w_]+)%.lua"?%s*$')
  if script and goes[script] then say(script, section, "_" .. id) end
end
