-- The REAPER side of run.sh. Errors are written down, because an error dialog would block every later script.
local r = reaper
r.defer(function() end) -- without this, REAPER adds the undo step "ReaScript: Run" to the open project
local before, lines = {}, {}
for i = 0, 99 do local p = r.EnumProjects(i) if not p then break end before[p] = true end
local own = r.EnumProjects(-1)

function say(...) local t = table.pack(...) for i = 1, t.n do t[i] = tostring(t[i]) end lines[#lines + 1] = table.concat(t, "  ") end
local function close_tabs()
  for i = 99, 0, -1 do
    local p = r.EnumProjects(i)
    if p and not before[p] then
      r.SelectProjectInstance(p)
      r.Main_openProject("noprompt:" .. OUT .. "blank.RPP") -- an unchanged project, so closing asks nothing
      r.Main_OnCommand(40860, 0)
    end
  end
  if r.ValidatePtr(own, "ReaProject*") then r.SelectProjectInstance(own) end
end
function finish()
  if NEW_TAB then close_tabs() end
  local f = io.open(OUT .. "result.tmp", "w") f:write(table.concat(lines, "\n"), "\nDONE\n") f:close()
  os.rename(OUT .. "result.tmp", OUT .. "result.txt")
end

RESULT = OUT .. "test.txt" os.remove(RESULT) -- where the files in tests/ write their result
if NEW_TAB then r.Main_OnCommand(41929, 0) end
local ok, problem = xpcall(function() dofile(RUN) end, debug.traceback)
if not ok then say("ERROR " .. problem) end
-- a test may carry on with defer, until it writes its result
local started = r.time_precise()
local function test_result()
  local f = io.open(RESULT) local text = f and f:read("a") or "" if f then f:close() end
  if text:find("DONE\n$") then say((text:gsub("\n?DONE\n$", ""))) finish()
  elseif r.time_precise() - started > 80 then say("ERROR The test wrote no result") finish()
  else r.defer(test_result) end
end
if ok and TEST then test_result() elseif not (ok and LATER) then finish() end
