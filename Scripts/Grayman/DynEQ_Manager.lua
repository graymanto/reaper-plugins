-- @description DynEQ Manager (ReaImGui): view, edit and create sidechain dynamic EQ connections
-- @author Graham
-- @version 0.3
-- @about
--   Requires ReaImGui 0.9 or newer (ReaPack: ReaTeam Extensions > ReaImGui).
--   * Connections tab: every sidechained DynEQ band in the project, editable, with live gain meters
--   * Each trigger gets its own sidechain pair (3/4, 5/6, 7/8, 9/10) on the target;
--     the Trigger column picks which one a band listens to
--   * Matrix tab: triggers (rows) x targets (columns); click + to prefill a connection,
--     click a filled cell to prefill it, right-click a filled cell to disconnect
--   * New connection form at the top

local r = reaper
local TITLE = "DynEQ Manager"

if not r.ImGui_GetBuiltinPath then
  r.MB("DynEQ Manager needs ReaImGui 0.9 or newer.\n\n"
    .. "Install it with ReaPack: Extensions > ReaPack > Browse packages > search \"ReaImGui\".", TITLE, 0)
  return
end
package.path = r.ImGui_GetBuiltinPath() .. "/?.lua;" .. package.path
local ImGui = require "imgui" "0.9"

local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local L = dofile(dir .. "DynEQ_lib.lua")

r.gmem_attach(L.GMEM)
local ctx = ImGui.CreateContext(TITLE)

-- Colours close to the CurveSuite Dark REAPER theme (reaperthemes/palette.json).
local COL_OK   = 0x89D5A6FF
local COL_WARN = 0xE8BD69FF
local COL_DIM  = 0x778496FF
local COL_ERR  = 0xF16D83FF
local COL_CELL = 0x2B5F5CFF
local COL_CELL_HOVER = 0x3A7D77FF

-- Funnel Sans (falls back to ImGui's own font when it is not installed), sized like
-- the 13 px default because its lowercase is shorter.
local FONT = ImGui.CreateFont("Funnel Sans", 14)
ImGui.Attach(ctx, FONT)

local STYLE_COLOURS = {
  Text = 0xDEE3EBFF, TextDisabled = 0x778496FF,
  WindowBg = 0x15171EFF, ChildBg = 0x00000000, PopupBg = 0x1C2029FF,
  Border = 0x394351FF, Separator = 0x394351FF,
  FrameBg = 0x191D25FF, FrameBgHovered = 0x252B36FF, FrameBgActive = 0x303846FF,
  TitleBg = 0x15171EFF, TitleBgActive = 0x1C2029FF, TitleBgCollapsed = 0x15171EFF,
  Button = 0x252B36FF, ButtonHovered = 0x303846FF, ButtonActive = 0x38525CFF,
  Header = 0x252B36FF, HeaderHovered = 0x303846FF, HeaderActive = 0x38525CFF,
  Tab = 0x1C2029FF, TabHovered = 0x303846FF, TabActive = 0x2B5F5CFF, TabSelected = 0x2B5F5CFF,
  CheckMark = 0x62E6CFFF, SliderGrab = 0x62E6CFFF, SliderGrabActive = 0x8AF0DEFF,
  TableHeaderBg = 0x1C2029FF, TableBorderStrong = 0x394351FF, TableBorderLight = 0x232831FF,
  TableRowBgAlt = 0xFFFFFF06, TextSelectedBg = 0x62E6CF44, ScrollbarBg = 0x15171EFF,
  ScrollbarGrab = 0x394351FF, ScrollbarGrabHovered = 0x4A5566FF, ScrollbarGrabActive = 0x62E6CFFF,
  ResizeGrip = 0x39435166, ResizeGripHovered = 0x62E6CF88, ResizeGripActive = 0x62E6CFFF,
  PlotHistogram = 0x62E6CFFF,
}
local STYLE_VARS = { FrameRounding = 5, GrabRounding = 5, TabRounding = 5, PopupRounding = 5 }

-- The ImGui module raises an error for names it lacks (they differ between ReaImGui
-- versions), so look them up once, quietly.
local function lookup(name)
  local ok, id = pcall(function() return ImGui[name] end)
  return ok and id or nil
end
local COLOUR_IDS, VAR_IDS = {}, {}
for name, col in pairs(STYLE_COLOURS) do
  local id = lookup("Col_" .. name)
  if id then COLOUR_IDS[#COLOUR_IDS + 1] = { id, col } end
end
for name, v in pairs(STYLE_VARS) do
  local id = lookup("StyleVar_" .. name)
  if id then VAR_IDS[#VAR_IDS + 1] = { id, v } end
end

local function push_style()
  for _, c in ipairs(COLOUR_IDS) do ImGui.PushStyleColor(ctx, c[1], c[2]) end
  for _, v in ipairs(VAR_IDS) do ImGui.PushStyleVar(ctx, v[1], v[2]) end
  local colours, vars = #COLOUR_IDS, #VAR_IDS
  ImGui.PushFont(ctx, FONT)
  return colours, vars
end

local function pop_style(colours, vars)
  ImGui.PopFont(ctx)
  ImGui.PopStyleVar(ctx, vars)
  ImGui.PopStyleColor(ctx, colours)
end

local S = {
  targets = {}, change = -1, scan_t = 0, force = true,
  show_all = false, matrix_all = false,
  form = { src = nil, dst = nil, band = 0, freq = 100, q = 1.5, range = -6, thresh = -30, det = 1 },
  msg = nil, msg_col = COL_OK, msg_t = 0,
  hb = {},
}

-- ------------------------------------------------------------ helpers ------

local function status(text, col)
  S.msg, S.msg_col, S.msg_t = text, col or COL_OK, r.time_precise()
end

local function tooltip(text)
  if ImGui.IsItemHovered(ctx) then ImGui.SetTooltip(ctx, text) end
end

local function rescan_if_needed()
  local now = r.time_precise()
  local cc = r.GetProjectStateChangeCount(0)
  if S.force or (cc ~= S.change and now - S.scan_t > 0.2) or now - S.scan_t > 2 then
    if L.assign_instance_ids() > 0 then cc = r.GetProjectStateChangeCount(0) end
    S.targets = L.scan()
    S.change, S.scan_t, S.force = cc, now, false
  end
end

local function target_valid(t)
  return L.valid_track(t.track) and t.fx < r.TrackFX_GetCount(t.track) and L.is_dyneq(t.track, t.fx)
end

-- live dynamic gain for a band, or nil when the instance isn't processing
local function meter_value(t, b)
  if not t.id or t.id < 1 then return nil end
  local v, hb = L.meter(t.id, b)
  local now = r.time_precise()
  local h = S.hb[t.id]
  if not h then
    h = { count = hb, t = 0 }
    S.hb[t.id] = h
  elseif h.count ~= hb then
    h.count, h.t = hb, now
  end
  if now - h.t > 0.5 then return nil end
  return v
end

local function draw_meter(v, range)
  if v == nil then
    ImGui.TextColored(ctx, COL_DIM, "idle")
    tooltip("Not processing. Start playback (or enable 'Run FX when stopped').")
    return
  end
  local span = math.abs(range or 0)
  local frac = span > 0 and math.min(1, math.abs(v) / span) or 0
  ImGui.ProgressBar(ctx, frac, 90, 0, ("%+.1f dB"):format(v))
end

local function track_combo(label, cur)
  local preview = L.valid_track(cur) and L.track_label(cur) or "(none)"
  local changed = false
  if ImGui.BeginCombo(ctx, label, preview) then
    for i = 0, r.CountTracks(0) - 1 do
      local tr = r.GetTrack(0, i)
      if ImGui.Selectable(ctx, L.track_label(tr) .. "##trk" .. i, tr == cur) then
        cur, changed = tr, true
      end
    end
    ImGui.EndCombo(ctx)
  end
  return changed, cur
end

local function prefill(src, dst)
  S.form.src, S.form.dst = src, dst
  status(("Form set: %s -> %s"):format(L.track_name(src), L.track_name(dst)))
end

-- one editable numeric parameter of a band
local function band_drag(t, b, name, speed, vmin, vmax, fmt, flags, width)
  local v = L.bget(t.track, t.fx, t.map, b, name)
  if v == nil then ImGui.TextDisabled(ctx, "-") return end
  ImGui.SetNextItemWidth(ctx, width or 80)
  local rv, nv = ImGui.DragDouble(ctx, "##" .. name, v, speed, vmin, vmax, fmt, flags or 0)
  if rv then L.bset(t.track, t.fx, t.map, b, name, nv) end
  if ImGui.IsItemDeactivatedAfterEdit(ctx) then r.Undo_OnStateChange("DynEQ: edit " .. name) end
end

-- ----------------------------------------------------------- form ----------

local function draw_form()
  local f = S.form
  if not L.valid_track(f.src) then f.src = nil end
  if not L.valid_track(f.dst) then f.dst = nil end
  local _

  ImGui.SetNextItemWidth(ctx, 200)
  _, f.src = track_combo("Trigger", f.src)
  ImGui.SameLine(ctx)
  if ImGui.Button(ctx, "Swap") then f.src, f.dst = f.dst, f.src end
  ImGui.SameLine(ctx)
  ImGui.SetNextItemWidth(ctx, 200)
  _, f.dst = track_combo("Target", f.dst)
  ImGui.SameLine(ctx)
  if ImGui.Button(ctx, "From selection") then
    local n = r.CountSelectedTracks(0)
    if n >= 2 then
      f.src, f.dst = r.GetSelectedTrack(0, 0), r.GetSelectedTrack(0, 1)
    elseif n == 1 then
      f.dst = r.GetSelectedTrack(0, 0)
    else
      status("No tracks selected.", COL_WARN)
    end
  end
  tooltip("First selected track becomes the trigger, second the target.\nWith one track selected it becomes the target.")

  ImGui.SetNextItemWidth(ctx, 70)
  _, f.band = ImGui.Combo(ctx, "Band", f.band, "Auto\0B1\0B2\0B3\0B4\0")
  tooltip("Auto = first band that is switched off on the target")
  ImGui.SameLine(ctx)
  ImGui.SetNextItemWidth(ctx, 100)
  _, f.freq = ImGui.DragDouble(ctx, "Freq", f.freq, 1, 20, 20000, "%.0f Hz", ImGui.SliderFlags_Logarithmic)
  ImGui.SameLine(ctx)
  ImGui.SetNextItemWidth(ctx, 70)
  _, f.q = ImGui.DragDouble(ctx, "Q", f.q, 0.01, 0.1, 10, "%.2f", ImGui.SliderFlags_Logarithmic)
  ImGui.SameLine(ctx)
  ImGui.SetNextItemWidth(ctx, 80)
  _, f.range = ImGui.DragDouble(ctx, "Range", f.range, 0.1, -24, 24, "%+.1f dB")
  tooltip("Maximum dynamic gain. Negative = cut (ducking), positive = boost.")
  ImGui.SameLine(ctx)
  ImGui.SetNextItemWidth(ctx, 80)
  _, f.thresh = ImGui.DragDouble(ctx, "Thresh", f.thresh, 0.1, -80, 0, "%.1f dB")
  ImGui.SameLine(ctx)
  ImGui.SetNextItemWidth(ctx, 90)
  local rv, di = ImGui.Combo(ctx, "Detector", f.det - 1, "SC band\0SC wide\0")
  if rv then f.det = di + 1 end
  tooltip("SC band: trigger filtered to the band's frequency\nSC wide: whole trigger signal")

  local ready = f.src and f.dst and f.src ~= f.dst
  ImGui.BeginDisabled(ctx, not ready)
  if ImGui.Button(ctx, "Connect", 120, 0) then
    local ok, res, pair = L.connect(f.src, f.dst, {
      band = f.band, freq = f.freq, q = f.q, range = f.range, thresh = f.thresh, det = f.det,
    })
    if ok then
      status(("Connected: %s ducks %s, band %d via %s"):format(
        L.track_name(f.src), L.track_name(f.dst), res, L.pair_label(pair)))
    else
      status(res, COL_ERR)
    end
    S.force = true
  end
  ImGui.EndDisabled(ctx)
  if f.src and f.dst and f.src == f.dst then
    ImGui.SameLine(ctx)
    ImGui.TextColored(ctx, COL_WARN, "Trigger and target must differ.")
  end
end

-- ------------------------------------------------------- connections -------

local LIST_COLS = { "On", "Target", "Band", "Trigger", "Detector", "Freq", "Q", "Thresh", "Range", "Live", "Link", "" }

local function draw_row(t, b)
  local tr, fx, map = t.track, t.fx, t.map
  ImGui.PushID(ctx, t.guid .. "_" .. b)
  ImGui.TableNextRow(ctx)

  ImGui.TableNextColumn(ctx)
  local en = (L.bget(tr, fx, map, b, "Enable") or 0) >= 0.5
  local rv, nv = ImGui.Checkbox(ctx, "##en", en)
  if rv then
    L.bset(tr, fx, map, b, "Enable", nv and 1 or 0)
    r.Undo_OnStateChange("DynEQ: toggle band")
  end

  ImGui.TableNextColumn(ctx)
  if ImGui.Selectable(ctx, L.track_label(tr), false) then r.SetOnlyTrackSelected(tr) end
  tooltip("Click to select this track")

  ImGui.TableNextColumn(ctx)
  ImGui.Text(ctx, "B" .. b)

  ImGui.TableNextColumn(ctx)
  local det = math.floor((L.bget(tr, fx, map, b, "Detector") or 0) + 0.5)
  local pair = L.band_pair(tr, fx, map, b)
  if det == 0 then
    ImGui.TextDisabled(ctx, "(self)")
  else
    local function names(p)
      local n = {}
      for _, s in ipairs(t.sources[p]) do n[#n + 1] = L.track_name(s) end
      return #n > 0 and table.concat(n, " + ") or "(none)"
    end
    if t.pairs_ok then
      local items = {}
      for p = 1, L.NUM_PAIRS do items[#items + 1] = L.pair_label(p) .. ": " .. names(p) end
      local multi, none = #t.sources[pair] > 1, #t.sources[pair] == 0
      ImGui.SetNextItemWidth(ctx, -1)
      if multi or none then ImGui.PushStyleColor(ctx, ImGui.Col_Text, COL_WARN) end
      local prv, np = ImGui.Combo(ctx, "##pair", pair - 1, table.concat(items, "\0") .. "\0")
      if multi or none then ImGui.PopStyleColor(ctx) end
      if prv then
        L.set_band_pair(tr, fx, b, np + 1)
        S.force = true
      end
      tooltip(none and "Nothing is sent to this pair. Pick another trigger, or connect one with the form."
        or multi and "Several triggers share this pair (left over from v0.2) and are summed.\nUse 'Split' above the table to give each trigger its own pair."
        or "Which trigger this band listens to (its sidechain pair)")
    else
      ImGui.TextColored(ctx, COL_WARN, "3/4: " .. names(1))
      tooltip("This DynEQ instance is older than v0.3 and only has the 3/4 sidechain.\n"
        .. "Replace it with a fresh instance to use separate pairs.")
    end
  end

  ImGui.TableNextColumn(ctx)
  ImGui.SetNextItemWidth(ctx, 85)
  local drv, ndet = ImGui.Combo(ctx, "##det", det, "Self\0SC band\0SC wide\0")
  if drv then
    L.bset(tr, fx, map, b, "Detector", ndet)
    r.Undo_OnStateChange("DynEQ: detector")
    S.force = true
  end

  ImGui.TableNextColumn(ctx)
  band_drag(t, b, "Freq", 1, 20, 20000, "%.0f Hz", ImGui.SliderFlags_Logarithmic, 80)
  ImGui.TableNextColumn(ctx)
  band_drag(t, b, "Q", 0.01, 0.1, 10, "%.2f", ImGui.SliderFlags_Logarithmic, 55)
  ImGui.TableNextColumn(ctx)
  band_drag(t, b, "Threshold", 0.1, -80, 0, "%.1f dB", 0, 75)
  ImGui.TableNextColumn(ctx)
  band_drag(t, b, "Range", 0.1, -24, 24, "%+.1f dB", 0, 75)

  ImGui.TableNextColumn(ctx)
  if en then draw_meter(meter_value(t, b), L.bget(tr, fx, map, b, "Range")) else ImGui.TextDisabled(ctx, "off") end

  ImGui.TableNextColumn(ctx)
  local lk = math.floor((L.bget(tr, fx, map, b, "Link group") or 0) + 0.5)
  ImGui.SetNextItemWidth(ctx, 45)
  local lrv, nlk = ImGui.DragInt(ctx, "##lk", lk, 0.1, 0, 16, lk == 0 and "-" or "%d")
  if lrv then L.bset(tr, fx, map, b, "Link group", nlk) end
  if ImGui.IsItemDeactivatedAfterEdit(ctx) then r.Undo_OnStateChange("DynEQ: link group") end
  tooltip("Link group (0 = off). Bands in the same group on any track share frequency and Q.")

  ImGui.TableNextColumn(ctx)
  if ImGui.SmallButton(ctx, "FX") then r.TrackFX_Show(tr, fx, 3) end
  tooltip("Open the DynEQ window")
  ImGui.SameLine(ctx)
  if det >= 1 then
    if ImGui.SmallButton(ctx, "Remove") then
      L.disconnect_band(tr, fx, b)
      status(("Removed band %d on %s"):format(b, L.track_name(tr)))
      S.force = true
    end
    tooltip("Switch this band off and back to Self.\nThe sidechain send is removed once no band on the track uses it.")
  end

  ImGui.PopID(ctx)
end

local function draw_list()
  local _
  _, S.show_all = ImGui.Checkbox(ctx, "Show self-detecting bands too", S.show_all)

  local rows = {}
  for _, t in ipairs(S.targets) do
    if target_valid(t) then
      for b = 1, L.NUM_BANDS do
        local bd = t.bands[b]
        if bd.det >= 1 or (S.show_all and bd.enabled) then rows[#rows + 1] = { t, b } end
      end
    else
      S.force = true
    end
  end

  for _, t in ipairs(S.targets) do
    if t.shared and target_valid(t) then
      ImGui.TextColored(ctx, COL_WARN, ("%s: several triggers share one sidechain pair."):format(L.track_label(t.track)))
      ImGui.SameLine(ctx)
      ImGui.PushID(ctx, "split" .. t.guid)
      if ImGui.SmallButton(ctx, "Split") then
        local moved, stuck = L.split_shared(t.track)
        if stuck < 0 then
          status("That DynEQ is older than v0.3. Replace it to use separate pairs.", COL_ERR)
        else
          status(("Moved %d trigger(s) to their own pair%s. Re-point bands in the Trigger column if needed."):format(
            moved, stuck > 0 and (" (%d had no free pair)"):format(stuck) or ""), stuck > 0 and COL_WARN or COL_OK)
        end
        S.force = true
      end
      tooltip("Moves every trigger except the first onto its own free pair.")
      ImGui.PopID(ctx)
    end
  end

  if #rows == 0 then
    ImGui.TextDisabled(ctx, "No sidechained bands yet. Use the form above or the Matrix tab.")
    return
  end

  local flags = ImGui.TableFlags_Borders | ImGui.TableFlags_RowBg | ImGui.TableFlags_SizingFixedFit
  if ImGui.BeginTable(ctx, "list", #LIST_COLS, flags) then
    for i, name in ipairs(LIST_COLS) do
      ImGui.TableSetupColumn(ctx, name, name == "Triggers" and ImGui.TableColumnFlags_WidthStretch or 0)
    end
    ImGui.TableHeadersRow(ctx)
    for _, row in ipairs(rows) do draw_row(row[1], row[2]) end
    ImGui.EndTable(ctx)
  end
end

-- ------------------------------------------------------------- matrix ------

local function sc_bands_on(dst_entries, pair)
  local out = {}
  for _, t in ipairs(dst_entries or {}) do
    if target_valid(t) then
      for b = 1, L.NUM_BANDS do
        if t.bands[b].det >= 1 and t.bands[b].pair == pair then
          out[#out + 1] = {
            b = b,
            freq = L.bget(t.track, t.fx, t.map, b, "Freq") or 0,
            range = L.bget(t.track, t.fx, t.map, b, "Range") or 0,
            enabled = t.bands[b].enabled,
          }
        end
      end
    end
  end
  return out
end

local function draw_matrix()
  local _
  _, S.matrix_all = ImGui.Checkbox(ctx, "Include all tracks", S.matrix_all)
  ImGui.SameLine(ctx)
  ImGui.TextDisabled(ctx, "(otherwise: connected tracks + current selection)")

  local set, list = {}, {}
  local function add(tr)
    if L.valid_track(tr) and not set[tr] then set[tr] = true; list[#list + 1] = tr end
  end
  if S.matrix_all then
    for i = 0, r.CountTracks(0) - 1 do add(r.GetTrack(0, i)) end
  else
    for _, t in ipairs(S.targets) do
      if t.bands then
        local any = false
        for b = 1, L.NUM_BANDS do if t.bands[b].det >= 1 then any = true end end
        for p = 1, L.NUM_PAIRS do
          if #t.sources[p] > 0 then any = true end
          for _, s in ipairs(t.sources[p]) do add(s) end
        end
        if any then add(t.track) end
      end
    end
    for i = 0, r.CountSelectedTracks(0) - 1 do add(r.GetSelectedTrack(0, i)) end
  end
  table.sort(list, function(a, b) return L.track_num(a) < L.track_num(b) end)

  if #list < 2 then
    ImGui.TextDisabled(ctx, "Select two or more tracks (or tick 'Include all tracks') to see them here.")
    return
  end
  if #list > 64 then
    ImGui.TextColored(ctx, COL_WARN, ("Showing the first 64 of %d tracks."):format(#list))
    for i = #list, 65, -1 do list[i] = nil end
  end

  local by_track = {}
  for _, t in ipairs(S.targets) do
    by_track[t.track] = by_track[t.track] or {}
    table.insert(by_track[t.track], t)
  end

  ImGui.TextDisabled(ctx, "Rows = trigger, columns = target (track number). "
    .. "+ prefills the form; teal = connected (click: prefill, right-click: disconnect).")

  local flags = ImGui.TableFlags_Borders | ImGui.TableFlags_RowBg | ImGui.TableFlags_SizingFixedFit
  if ImGui.BeginTable(ctx, "matrix", #list + 1, flags) then
    ImGui.TableSetupColumn(ctx, "Trigger \\ Target")
    for _, tr in ipairs(list) do ImGui.TableSetupColumn(ctx, tostring(L.track_num(tr))) end
    ImGui.TableHeadersRow(ctx)

    for ri, src in ipairs(list) do
      ImGui.TableNextRow(ctx)
      ImGui.TableNextColumn(ctx)
      ImGui.Text(ctx, L.track_label(src))
      for ci, dst in ipairs(list) do
        ImGui.TableNextColumn(ctx)
        ImGui.PushID(ctx, ("c%d_%d"):format(ri, ci))
        if src == dst then
          ImGui.TextDisabled(ctx, " -")
        elseif L.has_sc_send(src, dst) then
          local _, pair = L.find_sc_send(src, dst)
          local bands = sc_bands_on(by_track[dst], pair)
          local labels, lines = {}, {}
          for _, bd in ipairs(bands) do
            labels[#labels + 1] = "B" .. bd.b
            lines[#lines + 1] = ("B%d  %.0f Hz  range %+.1f dB%s"):format(bd.b, bd.freq, bd.range, bd.enabled and "" or "  (off)")
          end
          ImGui.PushStyleColor(ctx, ImGui.Col_Button, COL_CELL)
          ImGui.PushStyleColor(ctx, ImGui.Col_ButtonHovered, COL_CELL_HOVER)
          if ImGui.SmallButton(ctx, #labels > 0 and table.concat(labels, " ") or "send") then prefill(src, dst) end
          ImGui.PopStyleColor(ctx, 2)
          if ImGui.IsItemClicked(ctx, ImGui.MouseButton_Right) then
            L.disconnect(src, dst)
            status(("Disconnected %s -> %s"):format(L.track_name(src), L.track_name(dst)))
            S.force = true
          end
          tooltip(("%s -> %s via %s\n%s\n\nClick: prefill form   Right-click: disconnect"):format(
            L.track_name(src), L.track_name(dst), L.pair_label(pair),
            #lines > 0 and table.concat(lines, "\n") or "Send exists, but no band listens to this pair."))
        else
          if ImGui.SmallButton(ctx, "+") then prefill(src, dst) end
          tooltip(("%s ducks %s"):format(L.track_name(src), L.track_name(dst)))
        end
        ImGui.PopID(ctx)
      end
    end
    ImGui.EndTable(ctx)
  end
end

-- --------------------------------------------------------------- main ------

local function draw()
  rescan_if_needed()

  ImGui.Text(ctx, ("DynEQ v%s   %d instance(s)"):format(L.VERSION, #S.targets))
  ImGui.SameLine(ctx)
  if ImGui.SmallButton(ctx, "Rescan") then S.force = true end
  if S.msg and r.time_precise() - S.msg_t < 6 then
    ImGui.SameLine(ctx)
    ImGui.TextColored(ctx, S.msg_col, S.msg)
  end
  ImGui.Separator(ctx)

  if ImGui.CollapsingHeader(ctx, "New connection", nil, ImGui.TreeNodeFlags_DefaultOpen) then
    draw_form()
    ImGui.Spacing(ctx)
  end

  if ImGui.BeginTabBar(ctx, "tabs") then
    if ImGui.BeginTabItem(ctx, "Connections") then
      draw_list()
      ImGui.EndTabItem(ctx)
    end
    if ImGui.BeginTabItem(ctx, "Matrix") then
      draw_matrix()
      ImGui.EndTabItem(ctx)
    end
    ImGui.EndTabBar(ctx)
  end
end

local function loop()
  ImGui.SetNextWindowSize(ctx, 980, 460, ImGui.Cond_FirstUseEver)
  local colours, vars = push_style()
  local visible, open = ImGui.Begin(ctx, TITLE, true)
  if visible then
    draw()
    ImGui.End(ctx)
  end
  pop_style(colours, vars)
  if open then r.defer(loop) end
end

r.defer(loop)
