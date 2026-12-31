-- Tests Key_lib.lua inside REAPER, in a new project tab that it closes again.
-- Run it as an action. Results go to REAPER's console, or to a file named by the global RESULT.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])")
local K = dofile(dir .. "../Scripts/Grayman/Key_lib.lua")
local passed, failed = 0, {}
local function check(ok, what) if ok then passed = passed + 1 else failed[#failed + 1] = what end end

check(K.mask("102034050607") == 0xab5 and K.mask("102304056070") == 0x5ad, "scale digits")
check(K.mask("nonsense") == nil and K.mask("") == nil, "bad digits")
check(K.notes({ root = 2, mask = 0x6ad }) == K.notes({ root = 0, mask = 0xab5 }), "D Dorian is C major")

local home = r.EnumProjects(-1)
r.Main_OnCommand(40859, 0) -- new project tab
local project = r.EnumProjects(-1)
if project == home then return end
local ok, err = xpcall(function()
r.InsertTrackAtIndex(0, false)
local item = r.CreateNewMIDIItemInProj(r.GetTrack(0, 0), 0, 4, false)
r.SetMediaItemSelected(item, true)
r.Main_OnCommand(40153, 0) -- Open in built-in MIDI editor
local editor = r.MIDIEditor_GetActive()
local was = K.editor(editor)
local snap = K.snapping(editor)
if not snap then r.MIDIEditor_OnCommand(editor, 42471) end

local modes = { 0xab5, 0x5ad, 0x9ad, 0xaad, 0x6ad, 0x5ab, 0xad5, 0x6b5, 0x56b, 0x5b3, 0x295, 0x4a9, 0x4e9 }
for _, mask in ipairs(modes) do
  for root = 0, 11 do
    local key = { root = root, mask = mask }
    check(K.set_editor(editor, key) and K.notes(K.editor(editor)) == K.notes(key), ("set %d %x"):format(root, mask))
    if mask == 0xab5 or mask == 0x5ad then check(K.editor(editor).root == root, "same root " .. root) end
  end
end
K.set_editor(editor, { root = 4, mask = 0xab5 })
local steady = K.editor(editor)
local none = K.set_editor(editor, { root = 0, mask = 0x003 })
check(none == false and K.notes(K.editor(editor)) == K.notes(steady), "an unknown scale changes nothing")

local state = {}
K.sync(state) check(K.read(project) == nil, "no key is invented")
K.write(project, { root = 9, mask = 0x5ad }) K.sync(state) K.sync(state)
check(K.editor(editor).root == 9 and K.editor(editor).mask == 0x5ad, "the editor follows the project")
K.write(project, { root = 0, mask = 0xab5 }) K.sync(state) K.write(project, { root = 9, mask = 0x5ad }) K.sync(state)
check(K.editor(editor).root == 9, "the same notes from another root")
K.write(project, { root = 0, mask = 0x555 }) K.sync(state) check(state.failed and K.read(project).mask == 0x555, "whole tone isn't in the list, and stays in the project")
K.write(project, { root = 9, mask = 0x5ad }) K.sync(state)
r.MIDIEditor_OnCommand(editor, 43503) K.sync(state)
check(K.read(project).root == 2 and K.read(project).mask == 0x5ad, "the project follows the editor")
K.write(project, { root = 2, mask = 0x6ad }) K.sync(state) K.sync(state)
check(K.read(project).mask == 0x6ad and K.read(project).root == 2, "a mode keeps its name in the project")
r.MIDIEditor_OnCommand(editor, 42471) r.MIDIEditor_OnCommand(editor, 43508) K.sync(state)
check(K.read(project).root == 2, "with key snap off, the editor's key isn't used")
state = {} K.sync(state) check(K.notes(K.editor(editor)) == K.notes(K.read(project)), "the project's key wins at first")

-- a Scales track: the scale at the edit cursor is the one that counts
local Song = dofile(dir .. "../Scripts/Grayman/Song_lib.lua")
K.write(project, { root = 5, mask = 0xab5 })
Song.add(project, "scales", { { from = 0, to = 4, text = "D dorian" }, { from = 4, to = 8, text = "Eb major" } }, "Scales")
local function go(beat) r.SetEditCurPos2(project, r.TimeMap2_QNToTime(project, beat), false, false) K.sync(state) end
r.MIDIEditor_OnCommand(editor, 42471)
state = {} go(1) check(K.notes(K.editor(editor)) == 0xab5, "the editor shows the first scale")
go(5) check(K.editor(editor).root == 3 and K.editor(editor).mask == 0xab5, "and the second")
go(9) check(K.editor(editor).root == 5, "and the project's key after them")
go(5) K.set_editor(editor, { root = 10, mask = 0xab5 }) K.sync(state)
check(Song.read(project).scales[2].text == "Bb major" and K.read(project).root == 5, "a scale chosen in the editor changes the one at the cursor")
check(Song.read(project).scales[1].text == "D dorian", "and no other")
r.Undo_DoUndo2(project) check(Song.read(project).scales[2].text == "Eb major", "with one undo") K.sync(state)
check(K.editor(editor).root == 3, "which the editor follows")

if was then K.set_editor(editor, was) end
if K.snapping(editor) ~= snap then r.MIDIEditor_OnCommand(editor, 42471) end
r.MIDIEditor_OnCommand(editor, 2)
end, debug.traceback)
r.SelectProjectInstance(project)
r.Main_openProject("noprompt:template:") -- an empty project, so closing asks nothing
r.Main_OnCommand(40860, 0) -- close this tab
r.SelectProjectInstance(home)
if not ok then failed[#failed + 1] = err end
local text = ("%d checks passed, %d failed\n%s\n"):format(passed, #failed, table.concat(failed, "\n"))
if RESULT then local f = io.open(RESULT, "w") f:write(text, "DONE\n") f:close() else r.ShowConsoleMsg(text) end
