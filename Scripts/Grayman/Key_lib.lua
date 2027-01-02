-- @noindex
-- The project's key, as Note FX keeps it, and REAPER's key for the MIDI editor.
-- A key is { root = 0..11, mask = bit n set when the note n semitones above the root belongs to it }.
local r = reaper
local K = {}
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local Song = dofile(dir .. "Song_lib.lua")
local SECTION, NAME = "GraymanProjectKey", "key"
local ROOTS = { [0] = 43500, 43501, 43503, 43505, 43506, 43507, 43508, 43510, 43512, 43513, 43515, 43516 } -- MIDI editor: Key snap root note
local NEXT_SCALE = 40757 -- MIDI editor: Select next key signature

function K.read(project)
  local _, text = r.GetProjExtState(project, SECTION, NAME)
  local root, mask = text:match("^(%d+) (%d+)$")
  root, mask = tonumber(root), tonumber(mask)
  if root and root < 12 and mask > 0 and mask < 4096 and mask & 1 == 1 then return { root = root, mask = mask } end
end
function K.write(project, key)
  r.SetProjExtState(project, SECTION, NAME, key.root .. " " .. key.mask)
  r.MarkProjectDirty(project)
end
function K.clear(project) r.SetProjExtState(project, SECTION, NAME, "") r.MarkProjectDirty(project) end

-- The key where the edit cursor is: the scale on the Scales track, or else the project's. The second result is the part of the track it came from.
function K.here(project)
  local part = Song.at(Song.read(project).scales, Song.cursor(project))
  if part then return part.key, part end
  return K.read(project)
end
-- Changes that one, wherever it came from.
function K.write_here(project, key)
  local _, part = K.here(project)
  if part then Song.rename(project, part, Song.H.scale_name(key), "Change scale") else K.write(project, key) end
end

-- The notes themselves, so that D Dorian and C major count as the same.
function K.notes(key) return ((key.mask << key.root) | (key.mask >> (12 - key.root))) & 0xfff end

-- REAPER writes a scale as twelve digits, 0 for a note that doesn't belong.
function K.mask(scale)
  if #scale ~= 12 or scale:find("[^%x]") then return nil end
  local mask = 0
  for i = 1, 12 do if scale:sub(i, i) ~= "0" then mask = mask | 1 << (i - 1) end end
  return mask & 1 == 1 and mask or nil
end

local function scale_of(editor) return select(2, r.MIDIEditor_GetSetting_str(editor, "scale", "")) end
function K.editor(editor)
  local mask = K.mask(scale_of(editor))
  return mask and { root = r.MIDIEditor_GetSetting_int(editor, "scale_root") % 12, mask = mask }
end
function K.snapping(editor) return r.MIDIEditor_GetSetting_int(editor, "scale_enabled") == 1 end

-- Gives the editor the same notes as key, with the same root if its list of scales allows. Returns false if no scale in the list has those notes.
function K.set_editor(editor, key)
  local want, first = K.notes(key), scale_of(editor)
  local best, name
  local steps = 0
  repeat
    local scale = scale_of(editor)
    local mask = K.mask(scale)
    for i = 0, mask and 11 or -1 do
      local root = (key.root + i) % 12
      if K.notes({ root = root, mask = mask }) == want and (not best or i < best) then best, name = i, scale end
    end
    r.MIDIEditor_OnCommand(editor, NEXT_SCALE)
    steps = steps + 1
  until scale_of(editor) == first or steps > 2000
  local target = name or first
  for _ = 1, 2000 do if scale_of(editor) == target then break end r.MIDIEditor_OnCommand(editor, NEXT_SCALE) end
  if not best then return false end
  local root = (key.root + best) % 12
  if r.MIDIEditor_GetSetting_int(editor, "scale_root") ~= root then r.MIDIEditor_OnCommand(editor, ROOTS[root]) end
  return true
end

-- One look at both sides. Whichever changed since the last look is copied to the other. At first the project's key wins.
function K.sync(state)
  local editor = r.MIDIEditor_GetActive()
  local take = editor and r.MIDIEditor_GetTake(editor)
  if not take or not r.ValidatePtr(take, "MediaItem_Take*") then return end
  local project = r.GetItemProjectContext(r.GetMediaItemTake_Item(take))
  local key, shown = K.here(project), K.editor(editor)
  if not shown then return end
  local now, seen = key and K.notes(key), K.notes(shown)
  if project ~= state.project then state.project, state.key, state.editor = project, nil, seen end
  if now and now ~= state.key then
    local same = shown.root == key.root and shown.mask == key.mask
    state.failed = not same and not K.set_editor(editor, key) -- even for the same notes, to show the root that was chosen
    seen = K.notes(K.editor(editor))
  elseif seen ~= state.editor and K.snapping(editor) then
    K.write_here(project, shown)
    now = seen
  end
  state.key, state.editor = now, seen
end
return K
