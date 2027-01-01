-- Quits REAPER, if that loses nothing. Used by install.sh. Lists the open projects, so they can be opened again.
local r, problems, names = reaper, {}, {}
if r.GetPlayState() & 4 ~= 0 then problems[1] = "REAPER is recording" end
for i = 0, 99 do
  local p, name = r.EnumProjects(i)
  if not p then break end
  if name:sub(1, #OUT) ~= OUT then
    if name ~= "" then names[#names + 1] = name end
    if r.IsProjectDirty(p) ~= 0 or name == "" and r.CountTracks(p) > 0 then problems[#problems + 1] = "Unsaved changes in " .. (name == "" and "an unnamed project" or name) end
  end
end
if #problems > 0 then say("NOT QUIT. " .. table.concat(problems, ". ")) return end
say(table.concat(names, "\n"))
-- test projects can go
for i = 99, 0, -1 do
  local p, name = r.EnumProjects(i)
  if p and name:sub(1, #OUT) == OUT then r.SelectProjectInstance(p) r.Main_openProject("noprompt:" .. OUT .. "blank.RPP") end
end
local at = r.time_precise() + .6 -- after run.sh has read the answer
local function quit() if r.time_precise() < at then r.defer(quit) else r.Main_OnCommand(40004, 0) end end
r.defer(quit)
