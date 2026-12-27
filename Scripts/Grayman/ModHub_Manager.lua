-- ModHub v1.1 - independent 8x32 FX switch grid + modulation gate grid.
-- No SWS/ReaImGui dependencies. This script is not the real-time modulator.
-- Supported: normal, top-level track/master FX on the same track as the JSFX.

local APP = 'ModHub Manager v1.2 - Scenes'
local FX_MARKER = 'ModHub Hub v1.2'

-- Look: close to the CurveSuite Dark REAPER theme (reaperthemes/palette.json), not bound to it.
-- Every colour goes through gfx.set, so it is mapped once here: blue-grey panels and text keep
-- their lightness but lose some of their blue cast, teal highlights move to the theme accent
-- (#62E6CF), and other hues (amber, pink, purple) keep their meaning unchanged.
do
  local raw_set = gfx.set
  gfx_set_theme = raw_set -- exact theme colours, bypassing the mapping below
  local ACCENT = {0x62/255, 0xE6/255, 0xCF/255}
  local SELECTED = {0x38/255, 0x52/255, 0x5C/255}
  function gfx.set(r, g, b, a, ...)
    if g == nil then g, b = r, r end
    local hi, lo = math.max(r, g, b), math.min(r, g, b)
    local chroma = hi - lo
    local luma = .299*r + .587*g + .114*b
    if chroma > .25 and g > r + .2 and math.abs(g - b) < .12 then
      -- Teal: same lightness on the accent hue; dark teals (selected tabs, cards) on the
      -- theme's selection hue instead.
      local hue = luma < .45 and SELECTED or ACCENT
      local k = luma / (.299*hue[1] + .587*hue[2] + .114*hue[3])
      r, g, b = math.min(1, hue[1]*k), math.min(1, hue[2]*k), math.min(1, hue[3]*k)
    elseif b >= r and b >= g - .05 and chroma < .3 then
      -- Blue-grey: keep 60% of the colour around its luminance.
      r, g, b = luma + (r - luma)*.6, luma + (g - luma)*.6, luma + (b - luma)*.6
      if luma > .45 then
        -- Text and light lines: 30% toward near-white. gfx draws at 1x on Retina screens,
        -- and the upscaled strokes read dimmer than their colour suggests.
        r, g, b = r + (.94 - r)*.3, g + (.95 - g)*.3, b + (.97 - b)*.3
      end
    end
    return raw_set(r, g, b, a, ...)
  end
end

-- Retina: gfx is drawn at 1x and upscaled unless gfx.ext_retina is set before gfx.init; then
-- (ext_retina = 2 on a Retina screen) sizes, mouse and drawing are in physical pixels. The
-- script keeps working in points: ui_frame() refreshes UI_W/UI_H/UI_MX/UI_MY each frame,
-- and the few drawing calls it uses are wrapped here to scale, lines and outlines at the
-- physical thickness of one point. Globals: the main chunk is at Lua's 200-local limit.
UI_S, UI_W, UI_H, UI_MX, UI_MY = 1, 0, 0, 0, 0
gfx.ext_retina = 1
do
  local rect, line, circle, roundrect = gfx.rect, gfx.line, gfx.circle, gfx.roundrect
  local setfont, drawstr, measurestr, showmenu = gfx.setfont, gfx.drawstr, gfx.measurestr, gfx.showmenu
  local function px(v) return math.floor(v*UI_S + .5) end
  local function thick() return math.max(1, math.floor(UI_S + .5)) end
  function ui_frame()
    UI_S = math.max(1, gfx.ext_retina or 1)
    UI_W, UI_H = gfx.w/UI_S, gfx.h/UI_S
    UI_MX, UI_MY = gfx.mouse_x/UI_S, gfx.mouse_y/UI_S
  end
  function gfx.rect(x,y,w,h,f)
    local X, Y = px(x), px(y)
    return rect(X, Y, px(x+w)-X, px(y+h)-Y, f)
  end
  function gfx.line(x1,y1,x2,y2,aa)
    local horizontal = math.abs(x2-x1) >= math.abs(y2-y1)
    for i = 0, thick()-1 do
      local dx, dy = horizontal and 0 or i, horizontal and i or 0
      line(px(x1)+dx, px(y1)+dy, px(x2)+dx, px(y2)+dy, aa)
    end
  end
  function gfx.circle(x,y,r,fill,aa)
    if fill and fill ~= 0 then return circle(px(x), px(y), r*UI_S, fill, aa) end
    for i = 0, thick()-1 do circle(px(x), px(y), r*UI_S - i, 0, aa) end
  end
  function gfx.roundrect(x,y,w,h,rad,aa)
    local X, Y, W, H = px(x), px(y), px(w), px(h)
    for i = 0, thick()-1 do roundrect(X+i, Y+i, W-2*i, H-2*i, math.max(0, rad*UI_S - i), aa) end
  end
  function gfx.setfont(idx, face, size, flags)
    if size then return setfont(idx, face, px(size), flags) end
    return setfont(idx, face)
  end
  function gfx.drawstr(str)
    gfx.x, gfx.y = px(gfx.x), px(gfx.y)
    drawstr(str)
    gfx.x, gfx.y = gfx.x/UI_S, gfx.y/UI_S
  end
  function gfx.measurestr(str)
    local w, h = measurestr(str)
    return w/UI_S, h/UI_S
  end
  function gfx.showmenu(str)
    gfx.x, gfx.y = gfx.mouse_x, gfx.mouse_y -- open at the mouse (physical pixels)
    return showmenu(str)
  end
  -- Filled rounded rectangle in the current colour (gfx only has an outline version),
  -- computed in physical pixels so the corners meet the edges exactly.
  function ui_fill_round(x,y,w,h,rad)
    local X, Y = px(x), px(y)
    local W, H = px(x+w)-X, px(y+h)-Y
    local R = math.min(px(rad), math.floor(math.min(W, H)/2))
    if R < 2 then rect(X, Y, W, H, 1) return end
    rect(X+R, Y, W-2*R, H, 1)
    rect(X, Y+R, R, H-2*R, 1); rect(X+W-R, Y+R, R, H-2*R, 1)
    local r1 = R - 1
    circle(X+r1, Y+r1, r1, 1, 1); circle(X+W-R, Y+r1, r1, 1, 1)
    circle(X+r1, Y+H-R, r1, 1, 1); circle(X+W-R, Y+H-R, r1, 1, 1)
  end
end

-- Funnel Sans Medium when installed (gfx falls back to its default face otherwise), 1.2x to
-- sit at the same visual size as the Arial it replaced, with a little extra for readability.
function ui_font(size) UI_FONT = size; gfx.setfont(1, 'Funnel Sans Medium', math.floor(size*1.2 + .5)) end
local FX_INSTALL = 'JS:ModHub_Hub.jsfx'
local NUM_LANES = 8
local OUTPUT_BASE = 76  -- JSFX slider77, zero-based param index
local BYPASS_OUTPUT_BASE = 248 -- JSFX slider249; 8 native FX switch outputs, zero based
-- Packed masks (exact integers <2^40) preserve every legacy parameter ID:
-- 1st: lower 16 mod steps + next 16 independent FX steps;
-- 2nd: lower 16 mod steps + 8-bit wet fade + upper 16 FX steps.
local SWITCH_MODE_SHIFT, SWITCH_LOW_MASK = 65536, 65535
local FX_HIGH_SHIFT = 16777216
local FX_INIT_FLAG, FX_INDEPENDENT_FLAG, FX_OFF_FLAG = 4, 2, 8
local LANE_BASE = 28    -- JSFX slider29, zero-based param index
local SOURCE_NAMES = {'Off','LFO 1','LFO 2','LFO 3','LFO 4','XY X','XY Y','Random','Follower','Curve','Steps'}
local DEPTH_TARGET_NAMES = {'Off','LFO 1 depth','LFO 2 depth','LFO 3 depth','LFO 4 depth','Curve depth','Steps depth'}
local MATRIX_BASE, MATRIX_SLOTS = 180, 12 -- zero-based params: slider181..
local MATRIX_TARGET_NAMES = {'Off'}
for _,property in ipairs({'Rate','Phase','Depth'}) do
  for n=1,4 do MATRIX_TARGET_NAMES[#MATRIX_TARGET_NAMES+1] = ('LFO %d %s'):format(n,property) end
end
for _,name in ipairs({'Curve rate','Curve phase','Curve depth','Steps rate','Steps phase','Steps depth'}) do
  MATRIX_TARGET_NAMES[#MATRIX_TARGET_NAMES+1] = name
end
for _,kind in ipairs({'Amount A','Amount B','Bias','Span'}) do
  for n=1,8 do MATRIX_TARGET_NAMES[#MATRIX_TARGET_NAMES+1] = ('Lane %d %s'):format(n,kind) end
end
for n=1,12 do MATRIX_TARGET_NAMES[#MATRIX_TARGET_NAMES+1] = ('Route %02d amount'):format(n) end
assert(#MATRIX_TARGET_NAMES == 63)

local CURVE_POINTS, STEPS_POINTS = 64, 16
local CURVE_BASE, STEPS_BASE = 89, 158 -- zero-based point parameter IDs
local SECTION = 'ModHub_v02'
local SCENE_PARAM, SCENE_COUNT = 247, 16 -- JSFX slider248; 0..15, native automation

local track = reaper.GetSelectedTrack(0, 0) or reaper.GetTrack(0, 0) or reaper.GetMasterTrack(0)
local hub = -1
local links = {}
local bypass_links = {}
local bypass_selected_lane = 1
local bypass_target_page = 0
local message = 'Choose a modulation source or assign an FX parameter in the Routing tab.'
local drag_param = nil
local old_mouse = 0
local last_scan = 0
local need_scan = true
local win_w, win_h = 1260, 790
local tab = 4  -- 1: LFOs, 2: XY/Random/Follower, 3: Matrix, 4: Patchbay
local row_scroll = 0
local selected_lane = 1
local selected_target = 1
local dest_scroll = 0
local drag_endpoint = nil
local right_clicked = false
local paint_drag = nil
local source_scroll = 0
local matrix_page = 0
local MATRIX_PER_PAGE = 6
-- The Flow view is a visualization/control layer only: no new JSFX parameters.
local matrix_view = 'rows' -- rows | flow | nodes
local flow_selected_slot = 1
local mouse_released = false
local grid_selected_lane = 1
local fx_grid_selected_lane = 1
local grid_paint = nil
local GRID_MASK_BASE, GRID_ENABLE, GRID_LENGTH, GRID_FADE, GRID_PLAYHEAD = 228,244,245,246,247
local GRID_BARS = {1,2,4,8,16,32}
local node_positions = {}
local node_context = nil
local node_gesture = nil
local node_port_list = {}
local node_page = 0
local precision_zoom = 16
local precision_page = 0
local precision_selected = 0
local precision_drag = false
local scene_event_page = 0
local scene_selected = 0
local flow_last_sample = -1
local flow_sample_pos = 0
local flow_sample_count = 0
local flow_history = {}
for i=1,NUM_LANES do flow_history[i]={} end

local function say(s) message = s end
local function tr_name(tr)
  if not tr then return 'No track' end
  if tr == reaper.GetMasterTrack(0) then return 'MASTER' end
  local _, n = reaper.GetTrackName(tr)
  return n ~= '' and n or 'Unnamed track'
end

local function fx_name(idx)
  local _, name = reaper.TrackFX_GetFXName(track, idx, '')
  return name or ('FX ' .. tostring(idx+1))
end

local function param_name(fx, p)
  local _, n = reaper.TrackFX_GetParamName(track, fx, p, '')
  return n or ('Parameter ' .. tostring(p+1))
end

local function find_hub()
  if not track then return -1 end
  for i = 0, reaper.TrackFX_GetCount(track)-1 do
    local name = fx_name(i)
    local ok, original = reaper.TrackFX_GetNamedConfigParm(track, i, 'original_name')
    if name:find(FX_MARKER, 1, true) or (ok and original:find(FX_MARKER, 1, true)) then
      return i
    end
  end
  return -1
end

local function ensure_hub()
  hub = find_hub()
  if hub >= 0 then return true end
  reaper.Undo_BeginBlock()
  local idx = reaper.TrackFX_AddByName(track, FX_INSTALL, false, -1000)
  if idx < 0 then
    idx = reaper.TrackFX_AddByName(track, 'JS: ModHub Hub v1.2 (scenes + modulation + FX sequencer)', false, -1000)
  end
  reaper.Undo_EndBlock('ModHub: add modulation hub', -1)
  if idx < 0 then
    say('Could not find ModHub_Hub.jsfx. Install it in the REAPER resource Effects folder first.')
    return false
  end
  hub = find_hub()
  if hub < 0 then hub = idx end
  need_scan = true
  say('Added the modulation hub to the start of the FX chain.')
  return true
end

local function cfg(fx, p, key)
  local ok, v = reaper.TrackFX_GetNamedConfigParm(track, fx, 'param.'..p..'.'..key)
  return ok and v or nil
end

local function set_cfg(fx, p, key, v)
  return reaper.TrackFX_SetNamedConfigParm(track, fx, 'param.'..p..'.'..key, tostring(v))
end

local function state_key(fx, p)
  return (reaper.TrackFX_GetFXGUID(track, fx) or 'unknown') .. ':' .. tostring(p)
end

-- Every ordinary track FX has wrapper :bypass and :wet parameters.
-- Resolve them dynamically instead of guessing plugin-specific indices.
local function wrapper_param(fx,ident)
  if not reaper.TrackFX_GetParamFromIdent then return -1 end
  local p=reaper.TrackFX_GetParamFromIdent(track,fx,ident)
  return type(p)=='number' and p or -1
end
local function bypass_param(fx) return wrapper_param(fx,':bypass') end
local function wet_param(fx) return wrapper_param(fx,':wet') end

local function switch_fade_ms(lane)
  if hub<0 then return 0 end
  local p=GRID_MASK_BASE+(lane-1)*2+1
  local v=math.floor((reaper.TrackFX_GetParam(track,hub,p) or 65535)+.5)
  return math.max(0,math.min(250,(v//SWITCH_MODE_SHIFT)%256))
end
local function switch_mode(lane) return switch_fade_ms(lane)>0 and 'wet' or 'bypass' end
local function switch_link_lane(fx,p)
  if p<0 then return nil end
  if tonumber(cfg(fx,p,'plink.active'))~=1 then return nil end
  if tonumber(cfg(fx,p,'plink.effect'))~=hub then return nil end
  local src=tonumber(cfg(fx,p,'plink.param'))
  if src and src>=BYPASS_OUTPUT_BASE and src<BYPASS_OUTPUT_BASE+NUM_LANES then
    return src-BYPASS_OUTPUT_BASE+1
  end
  return nil
end
local function bypass_lane(fx,p) return switch_link_lane(fx,p) end
local function fx_switch_assignment(fx)
  local bp=bypass_param(fx)
  local wp=wet_param(fx)
  local bl=switch_link_lane(fx,bp)
  local wl=switch_link_lane(fx,wp)
  if bl then return bl,'bypass',bp end
  if wl then return wl,'wet',wp end
  return nil,nil,nil
end
local function already_hub_linked(fx, p)
  return tonumber(cfg(fx,p,'plink.active')) == 1
     and tonumber(cfg(fx,p,'plink.effect')) == hub
     and (tonumber(cfg(fx,p,'plink.param')) or -1) >= OUTPUT_BASE
     and (tonumber(cfg(fx,p,'plink.param')) or -1) < OUTPUT_BASE + NUM_LANES
end

local function assign(lane, fx, p)
  if not ensure_hub() then return end
  if fx == hub or fx < 0 or fx >= reaper.TrackFX_GetCount(track) then
    say('Choose a destination FX other than ModHub.') return
  end
  if fx < hub then
    say('The destination precedes ModHub. Move ModHub to the first FX slot before linking.') return
  end
  if p < 0 or p >= reaper.TrackFX_GetNumParams(track, fx) then
    say('Parameter is not valid.') return
  end
  local existing = tonumber(cfg(fx,p,'plink.active')) == 1
  if not existing and (tonumber(cfg(fx,p,'lfo.active')) == 1 or tonumber(cfg(fx,p,'acs.active')) == 1) then
    say('Parameter already has native LFO or audio modulation. Disable that before assigning ModHub.')
    return
  end
  if existing and not already_hub_linked(fx,p) then
    say('Protected existing parameter link: '..fx_name(fx)..' / '..param_name(fx,p))
    return
  end
  if tonumber(cfg(fx,p,'plink.effect')) == hub
     and tonumber(cfg(fx,p,'plink.param')) == OUTPUT_BASE+lane-1 and existing then
    say('This parameter is already linked to lane '..lane..'.') return
  end
  local key = state_key(fx,p)
  local exists, stored = reaper.GetProjExtState(0,SECTION,key)
  if exists == 0 or stored == '' then
    local baseline = cfg(fx,p,'mod.baseline') or '0'
    local modactive = cfg(fx,p,'mod.active') or '0'
    reaper.SetProjExtState(0,SECTION,key,baseline..','..modactive)
  end

  reaper.Undo_BeginBlock()
  local success = set_cfg(fx,p,'mod.active',1)
    and set_cfg(fx,p,'mod.baseline',0)
    and set_cfg(fx,p,'plink.effect',hub)
    and set_cfg(fx,p,'plink.param',OUTPUT_BASE+lane-1)
    and set_cfg(fx,p,'plink.scale',1)
    and set_cfg(fx,p,'plink.offset',0)
    and set_cfg(fx,p,'plink.active',1)
  if not success then
    set_cfg(fx,p,'plink.active',0)
    reaper.Undo_EndBlock('ModHub: failed link attempt',-1)
    say('REAPER rejected a link field. Check the target FX/parameter.')
    return
  end
  reaper.Undo_EndBlock('ModHub: link lane '..lane..' to '..fx_name(fx), -1)
  need_scan = true
  say('Linked lane '..lane..' to '..fx_name(fx)..' / '..param_name(fx,p))
end

local function unlink(fx, p)
  if not already_hub_linked(fx,p) then
    say('This target is not currently linked to ModHub.') return
  end
  local key = state_key(fx,p)
  local found, saved = reaper.GetProjExtState(0,SECTION,key)
  reaper.Undo_BeginBlock()
  set_cfg(fx,p,'plink.active',0)
  if found ~= 0 and saved ~= '' then
    local baseline, active = saved:match('^([^,]+),([^,]+)$')
    if baseline then set_cfg(fx,p,'mod.baseline',baseline) end
    if active then set_cfg(fx,p,'mod.active',active) end
    reaper.SetProjExtState(0,SECTION,key,'')
  else
    -- This case occurs for a manually configured link, not created by this manager.
    -- Only disable the link; do not guess the original modulation baseline.
    say('Unlinked. Previous modulation baseline was not stored by ModHub; review it in REAPER if needed.')
  end
  reaper.Undo_EndBlock('ModHub: remove parameter link',-1)
  need_scan = true
  say('Removed link from '..fx_name(fx)..' / '..param_name(fx,p))
end

local function set_fx_switch_range(fx,p,mode,inverted)
  -- Source=0 when step ON, source=1 when step OFF.
  -- bypass: 0=enabled, 1=bypassed; wet: 1=fully wet, 0=dry.
  local base=((mode=='wet') ~= inverted) and 1 or 0
  local scale=base==1 and -1 or 1
  return set_cfg(fx,p,'mod.baseline',base)
     and set_cfg(fx,p,'plink.scale',scale)
     and set_cfg(fx,p,'plink.offset',0)
end

local function switch_row_fade(lane,ms)
  if not ensure_hub() then return end
  if lane<1 or lane>NUM_LANES then return end
  ms=math.floor(tonumber(ms) or 0)
  if ms<0 or ms>250 then say('Fade must be 0 (Hard) or 1–250 milliseconds.') return end
  local old=switch_fade_ms(lane)
  if old==ms then return end
  if (old==0)~=(ms==0) and #(bypass_links[lane] or {})>0 then
    say('Unlink FX on this switch row before changing Hard/Wet mode. Existing links were not altered.')
    return
  end
  local p=GRID_MASK_BASE+(lane-1)*2+1
  local packed=math.floor((reaper.TrackFX_GetParam(track,hub,p) or 65535)+.5)
  local other_bits=packed & (~(255<<16))
  reaper.Undo_BeginBlock()
  reaper.TrackFX_SetParam(track,hub,p,other_bits+(ms<<16))
  reaper.Undo_EndBlock('ModHub: FX switch row '..lane..' fade '..ms..' ms',-1)
  say(('Switch row %d: %s'):format(lane,ms>0 and ('smooth wet/dry, '..ms..' ms') or 'hard bypass'))
end

local function link_fx_bypass(lane,fx)
  if not ensure_hub() then return end
  if fx==hub or fx<=hub or fx>=reaper.TrackFX_GetCount(track) then
    say('Choose a top-level FX AFTER ModHub. Move ModHub before the destination.') return
  end
  local mode=switch_mode(lane)
  local p=(mode=='wet') and wet_param(fx) or bypass_param(fx)
  if p<0 then say('REAPER does not expose the '..mode..' wrapper parameter for this FX.') return end
  local old_lane,old_mode=fx_switch_assignment(fx)
  if old_lane and old_mode~=mode then
    say('FX is linked in '..old_mode..' mode. Unlink it before assigning to a '..mode..' row.') return
  end
  if old_lane==lane then say('That FX is already on switch row '..lane..'.') return end
  local linked=tonumber(cfg(fx,p,'plink.active'))==1
  if linked and not old_lane then
    say('Protected existing FX '..mode..' parameter link. Remove it in REAPER first.') return
  end
  if not old_lane and (tonumber(cfg(fx,p,'lfo.active'))==1 or tonumber(cfg(fx,p,'acs.active'))==1) then
    say('Protected existing REAPER modulation on the FX '..mode..' parameter.') return
  end
  -- Wet mode must not override an unrelated bypass state/link (the FX must
  -- be enabled for its wet control to have any audible effect).
  if mode=='wet' then
    local bp=bypass_param(fx)
    if bp>=0 and bp~=p then
      if tonumber(cfg(fx,bp,'plink.active'))==1 or tonumber(cfg(fx,bp,'lfo.active'))==1 or tonumber(cfg(fx,bp,'acs.active'))==1 then
        say('Cannot assign wet mode: FX bypass has existing parameter modulation.') return
      end
    end
  end
  local key=(mode=='wet' and 'wet:' or 'bypass:')..state_key(fx,p)
  if not old_lane then
    local exists,stored=reaper.GetProjExtState(0,SECTION,key)
    if exists==0 or stored=='' then
      local prior_enabled=reaper.TrackFX_GetEnabled(track,fx) and '1' or '0'
      local prior_value=reaper.TrackFX_GetParamNormalized(track,fx,p)
      reaper.SetProjExtState(0,SECTION,key,
        (cfg(fx,p,'mod.baseline') or '0')..','..
        (cfg(fx,p,'mod.active') or '0')..','..prior_enabled..','..tostring(prior_value or .5))
    end
  end
  reaper.Undo_BeginBlock()
  local ok=set_cfg(fx,p,'mod.active',1)
    and set_fx_switch_range(fx,p,mode,false)
    and set_cfg(fx,p,'plink.effect',hub)
    and set_cfg(fx,p,'plink.param',BYPASS_OUTPUT_BASE+lane-1)
    and set_cfg(fx,p,'plink.active',1)
  if ok and mode=='wet' then
    -- A bypassed FX cannot be made audible by its wet knob.
    reaper.TrackFX_SetEnabled(track,fx,true)
  end
  if not ok then
    if not old_lane then set_cfg(fx,p,'plink.active',0) end
    reaper.Undo_EndBlock('ModHub: FX switch link failed',-1)
    say('REAPER rejected the '..mode..' link. Check host support and target FX.') return
  end
  reaper.Undo_EndBlock('ModHub: assign '..mode..' switch row '..lane,-1)
  need_scan=true
  say('FX switch '..lane..' / '..mode..': '..fx_name(fx)..' (grid ON = effect ON)')
end

local function unlink_fx_bypass(fx)
  local lane,mode,p=fx_switch_assignment(fx)
  if not lane then say('FX is not linked to a ModHub switch row.') return end
  local key=(mode=='wet' and 'wet:' or 'bypass:')..state_key(fx,p)
  local found,saved=reaper.GetProjExtState(0,SECTION,key)
  reaper.Undo_BeginBlock()
  set_cfg(fx,p,'plink.active',0)
  if found~=0 and saved~='' then
    -- v0.9 stored 3 fields; v1.0 stores a fourth original parameter value.
    local baseline,active,enabled,value=saved:match('^([^,]+),([^,]+),([01]),([^,]+)$')
    if not baseline then baseline,active,enabled=saved:match('^([^,]+),([^,]+),([01])$') end
    if baseline then set_cfg(fx,p,'mod.baseline',baseline) end
    if active then set_cfg(fx,p,'mod.active',active) end
    if value then reaper.TrackFX_SetParamNormalized(track,fx,p,tonumber(value) or 0) end
    if enabled then reaper.TrackFX_SetEnabled(track,fx,enabled=='1') end
    reaper.SetProjExtState(0,SECTION,key,'')
  else
    say('Unlinked; original switch state was not recorded. Check FX manually.')
  end
  reaper.Undo_EndBlock('ModHub: remove FX switch link',-1)
  need_scan=true
end

local function invert_fx_bypass(fx)
  local lane,mode,p=fx_switch_assignment(fx)
  if not lane then return end
  local normal_base=(mode=='wet') and 1 or 0
  local inverted=(tonumber(cfg(fx,p,'mod.baseline')) or normal_base)~=normal_base
  reaper.Undo_BeginBlock()
  local ok=set_fx_switch_range(fx,p,mode,not inverted)
  reaper.Undo_EndBlock('ModHub: invert FX switch',-1)
  need_scan=true
  say(ok and (inverted and 'Normal: grid ON enables FX.' or 'Inverted: grid ON disables FX.')
    or 'Unable to invert FX switch link.')
end

local function rescan()
  hub = find_hub()
  links = {}
  bypass_links = {}
  for lane=1,NUM_LANES do links[lane]={}; bypass_links[lane]={} end
  if hub < 0 then return end
  for fx=0,reaper.TrackFX_GetCount(track)-1 do
    if fx ~= hub then
      for p=0,reaper.TrackFX_GetNumParams(track,fx)-1 do
        if already_hub_linked(fx,p) then
          local lane = tonumber(cfg(fx,p,'plink.param')) - OUTPUT_BASE + 1
          local t = links[lane]
          t[#t+1] = {fx=fx, p=p, name=fx_name(fx)..' / '..param_name(fx,p)}
        end
      end
      local lane,mode,p=fx_switch_assignment(fx)
      if lane then
        local t=bypass_links[lane]
        local normal_base=(mode=='wet') and 1 or 0
        t[#t+1]={fx=fx,p=p,name=fx_name(fx),mode=mode,
          inverted=(tonumber(cfg(fx,p,'mod.baseline')) or normal_base)~=normal_base}
      end
    end
  end
  selected_target = math.max(1,math.min(selected_target,#(links[selected_lane] or {})))
  need_scan = false
  last_scan = reaper.time_precise()
end

local function touched()
  if not reaper.GetTouchedOrFocusedFX then
    say('REAPER version does not expose GetTouchedOrFocusedFX.') return nil end
  local ok, ti, item, take, fx, p = reaper.GetTouchedOrFocusedFX(0)
  if not ok or item ~= -1 or fx < 0 or fx >= 0x1000000 or p < 0 then
    say('First touch a parameter of a regular track FX (not take/input/container FX).')
    return nil
  end
  local tr = (ti == -1) and reaper.GetMasterTrack(0) or reaper.GetTrack(0, ti)
  if tr ~= track then
    say('Last touched parameter belongs to another track. Use Track... to select it.')
    return nil
  end
  if fx == hub then
    say('Touch a parameter on the destination plugin, not ModHub.') return nil
  end
  return fx, p
end

local function clean(s)
  return (s or ''):gsub('[|<>!#]',' '):gsub('[\r\n]',' ')
end

-- Paginate menus so FX with hundreds of parameters remain usable.
-- Menu selection is implemented below; this local forward declaration is captured by callers.
local choose_number

local function browse(lane)
  if not ensure_hub() then return end
  local fxs={}
  for fx=0,reaper.TrackFX_GetCount(track)-1 do
    if fx~=hub then fxs[#fxs+1]={name=(fx+1)..': '..fx_name(fx), value=fx} end
  end
  local fx=choose_number(fxs,'Destination FX')
  if not fx then return end
  local params={}
  for p=0,reaper.TrackFX_GetNumParams(track,fx)-1 do
    params[#params+1]={name=(p+1)..': '..param_name(fx,p),value=p}
  end
  local p=choose_number(params,'Destination parameter')
  if p~=nil then assign(lane,fx,p) end
end

local function browse_fx_switch(lane)
  if not ensure_hub() then return end
  if not reaper.TrackFX_GetParamFromIdent then
    say('This REAPER version lacks TrackFX_GetParamFromIdent.') return
  end
  local choices={}
  local mode=switch_mode(lane)
  for fx=hub+1,reaper.TrackFX_GetCount(track)-1 do
    if wrapper_param(fx,mode=='wet' and ':wet' or ':bypass')>=0 then
      choices[#choices+1]={name=(fx+1)..': '..fx_name(fx),value=fx}
    end
  end
  if #choices==0 then say('Add an FX after ModHub first.') return end
  local target=choose_number(choices,'Select FX to switch using row '..lane)
  if target~=nil then link_fx_bypass(lane,target) end
end

local function unassign_lane(lane)
  rescan()
  local targets=links[lane]
  if #targets==0 then say('No parameter is assigned to lane '..lane) return end
  if #targets==1 then unlink(targets[1].fx,targets[1].p) return end
  local menu={}
  for i,t in ipairs(targets) do menu[#menu+1]={name=t.name, value=i} end
  local picked=choose_number(menu,'Unlink from lane '..lane)
  if picked then unlink(targets[picked].fx,targets[picked].p) end
end

local function select_track()
  local choices={{name='MASTER',value=reaper.GetMasterTrack(0)}}
  for i=0,reaper.CountTracks(0)-1 do
    local tr=reaper.GetTrack(0,i)
    choices[#choices+1]={name=(i+1)..': '..tr_name(tr),value=tr}
  end
  local tr=choose_number(choices,'ModHub track')
  if tr then track=tr; need_scan=true; flow_sample_count=0;flow_last_sample=-1; say('Selected '..tr_name(track)) end
end

-- UI helpers. Only visual editing is deferred: parameter modulation is handled
-- by JSFX & native FX links, not by this drawing loop.
local function colors(r,g,b,a) gfx.set(r,g,b,a or 1) end
local function textat(x,y,s,r,g,b)
  colors(r or .84,g or .91,b or .97)
  gfx.x=x; gfx.y=y; gfx.drawstr(tostring(s))
end
local function rect(x,y,w,h,r,g,b)
  colors(r or .12,g or .16,b or .21)
  -- Soft corners: cards and panels 7px, smaller shapes up to half their height (thin
  -- bars become pills). 1px lines and the full-window background stay square.
  local rad = math.min(h >= 60 and 7 or 5, math.floor(math.min(w, h)/2))
  if w >= UI_W - 1 then rad = 0 end
  ui_fill_round(x,y,w,h,rad)
end
local function hit(x,y,w,h)
  return UI_MX>=x and UI_MX<x+w and UI_MY>=y and UI_MY<y+h
end
-- Buttons in the SampleLib style: rounded slate fill, centred text, lighter on hover;
-- the active one is a faint teal chip with a teal outline and teal text. style 'tab' is
-- for the editor tab strip.
local function btn(x,y,w,h,label,clicked,fn,active,style)
  local over = hit(x,y,w,h)
  local rad = math.min(6, math.floor(h/2))
  if style == 'tab' then
    -- Tabs sit in a strip: text only, a soft fill on hover, a raised fill when selected.
    if active then gfx_set_theme(.188,.220,.275); ui_fill_round(x,y,w,h,rad)
    elseif over then gfx_set_theme(.149,.173,.218); ui_fill_round(x,y,w,h,rad) end
    if active or over then gfx_set_theme(.94,.95,.97) else gfx_set_theme(.66,.70,.77) end
  elseif active then
    gfx_set_theme(.122,.227,.235); ui_fill_round(x,y,w,h,rad)
    gfx_set_theme(.384,.902,.812,.55); gfx.roundrect(x,y,w-1,h-1,rad,1)
    gfx_set_theme(.384,.902,.812)
  else
    if over then gfx_set_theme(.188,.220,.275) else gfx_set_theme(.145,.169,.212) end
    ui_fill_round(x,y,w,h,rad)
    if over then gfx_set_theme(.94,.95,.97) else gfx_set_theme(.80,.83,.88) end
  end
  label = tostring(label)
  local font = UI_FONT; ui_font(12) -- labels at body size whatever heading came before
  local tw, th = gfx.measurestr(label)
  gfx.x = math.floor(x + math.max(8, (w - tw)/2)); gfx.y = math.floor(y + (h - th)/2)
  gfx.drawstr(label)
  if font then ui_font(font) end
  if over and clicked and fn then fn() end
end
local function param_value(p)
  if hub<0 then return 0 end
  local v = reaper.TrackFX_GetParam(track,hub,p)
  return v or 0
end
local function param_norm(p)
  if hub<0 then return 0.5 end
  return reaper.TrackFX_GetParamNormalized(track,hub,p) or .5
end
-- Native REAPER PLINK output mapping (in normalized parameter coordinates):
-- destination = clamp(baseline + scale * (source + offset), 0, 1).
-- We keep offset at zero for editable endpoints; never touch non-ModHub links.
local function clamp(v,lo,hi) return math.max(lo,math.min(hi,v)) end
local function target_range(fx,p)
  local baseline = tonumber(cfg(fx,p,'mod.baseline')) or 0
  local scale = tonumber(cfg(fx,p,'plink.scale')) or 1
  local offset = tonumber(cfg(fx,p,'plink.offset')) or 0
  return clamp(baseline+scale*offset,0,1),clamp(baseline+scale*(1+offset),0,1)
end
local function raw_target_range(fx,p,start_value,end_value)
  if not already_hub_linked(fx,p) then return false end
  start_value = clamp(start_value,0,1)
  end_value = clamp(end_value,0,1)
  -- Zero the offset first, then update the mapping. This also makes endpoint
  -- controls intuitive for older links with nonzero native offsets.
  return set_cfg(fx,p,'plink.offset',0)
     and set_cfg(fx,p,'mod.baseline',start_value)
     and set_cfg(fx,p,'plink.scale',end_value-start_value)
end
local function set_target_range(fx,p,a,b,label)
  if not already_hub_linked(fx,p) then say('Destination is no longer linked to this ModHub.') return end
  reaper.Undo_BeginBlock()
  local ok=raw_target_range(fx,p,a,b)
  reaper.Undo_EndBlock('ModHub: '..(label or 'change destination range'),-1)
  if not ok then say('REAPER did not accept the requested link range.') end
end
local function selected_destination()
  local t=(links[selected_lane] or {})[selected_target]
  if t and already_hub_linked(t.fx,t.p) then return t end
  return nil
end
local function open_destination(t)
  if not t then return end
  reaper.TrackFX_Show(track,t.fx,3)
end
local function set_param(p,v,label)
  if hub<0 then say('Add ModHub to the track first.') return end
  reaper.Undo_BeginBlock()
  reaper.TrackFX_SetParam(track,hub,p,v)
  reaper.Undo_EndBlock('ModHub: '..(label or 'edit parameter'),-1)
end
local function edit_exact_parameter(p)
  if hub<0 or not reaper.GetUserInputs then return end
  local val,minv,maxv=reaper.TrackFX_GetParam(track,hub,p)
  minv=minv or 0; maxv=maxv or 1
  local ok,str=reaper.GetUserInputs('ModHub exact value',1,
    ('Parameter %d (%.3f to %.3f)'):format(p+1,minv,maxv)..',extrawidth=60',
    ('%.4f'):format(val or 0))
  if not ok then return end
  local n=tonumber(str)
  if not n then say('Enter a numeric parameter value.') return end
  set_param(p,clamp(n,minv,maxv),'enter exact parameter value')
end

local function edit_bar(x,y,w,h,p,clicked,down)
  local v=param_norm(p)
  -- Slider: recessed track, accent fill and a round handle; the whole box stays clickable.
  local cy=y+h/2
  local hx=x+6+(w-12)*math.min(1,math.max(0,v))
  gfx_set_theme(.075,.086,.110); ui_fill_round(x,cy-3,w,6,3)
  gfx_set_theme(.384,.902,.812); ui_fill_round(x,cy-3,math.max(6,hx-x),6,3)
  local over=hit(x,y,w,h) or drag_param==p
  if over then gfx_set_theme(1,1,1) else gfx_set_theme(.871,.890,.922) end
  gfx.circle(hx,cy,over and 7 or 6,1,1)
  if hub>=0 and right_clicked and hit(x,y,w,h) then
    edit_exact_parameter(p)
  end
  if hub>=0 and clicked and hit(x,y,w,h) then
    reaper.Undo_BeginBlock()
    drag_param=p
  end
  if drag_param==p and down and hub>=0 then
    local nv=math.min(1,math.max(0,(UI_MX-x)/w))
    if math.abs(nv-v)>0.002 then reaper.TrackFX_SetParamNormalized(track,hub,p,nv) end
  end
end
local function src_selector(p)
  if hub<0 then say('Add ModHub first.') return end
  local menu={}
  for v=0,#SOURCE_NAMES-1 do menu[#menu+1]={name=SOURCE_NAMES[v+1],value=v} end
  local picked=choose_number(menu,'Modulation source')
  if picked~=nil then set_param(p,picked,'select modulation source') end
end
local shapes={'Sine','Triangle','Rising saw','Falling saw','Square'}
local function shape_selector(p)
  if hub<0 then say('Add ModHub first.') return end
  local menu={}
  for i=1,#shapes do menu[#menu+1]={name=shapes[i],value=i-1} end
  local v=choose_number(menu,'LFO waveform')
  if v~=nil then set_param(p,v,'change LFO waveform') end
end
local function waveform(phase,sh)
  local t=phase-math.floor(phase)
  if sh==0 then return .5+.5*math.sin(t*math.pi*2)
  elseif sh==1 then return (t<.5) and 2*t or 2-2*t
  elseif sh==2 then return t
  elseif sh==3 then return 1-t
  else return (t<.5) and 1 or 0 end
end

-- The tables are parameters rather than Lua-only data, so curve and step presets,
-- arbitrary edits, and their undo/redo are saved in .RPP projects with the JSFX.
local function paint_preset(first,count,kind)
  if hub<0 then say('Add ModHub first.') return end
  reaper.Undo_BeginBlock()
  for i=0,count-1 do
    local phase=i/count
    local v
    if kind=='Sine' then v=.5+.5*math.sin(2*math.pi*phase)
    elseif kind=='Triangle' then v=phase<.5 and 2*phase or 2-2*phase
    elseif kind=='Ramp up' then v=phase
    elseif kind=='Ramp down' then v=1-phase
    elseif kind=='Square' then v=phase<.5 and 1 or 0
    elseif kind=='Pulse' then v=phase<.25 and 1 or 0
    elseif kind=='Random' then v=math.random()
    else v=.5 end
    reaper.TrackFX_SetParam(track,hub,first+i,v)
  end
  reaper.Undo_EndBlock('ModHub: '..kind..' pattern',-1)
end

-- Continuous pencil: fill all skipped cells/points between mouse events.
-- A 64-point curve is freely paintable, not just clickable at individual nodes.
local function point_editor(kind,first,count,x,y,w,h,clicked,down)
  rect(x,y,w,h,.088,.126,.174)
  colors(.20,.30,.39)
  for k=1,3 do
    local yy=y+k*h/4
    gfx.line(x,yy,x+w,yy)
  end
  for k=1,7 do
    local xx=x+k*w/8
    gfx.line(xx,y,xx,y+h)
  end
  if kind=='curve' then
    -- Preview the actual interpolation, including the 64->1 wrap.
    local values={}
    for i=0,count-1 do values[i]=clamp(param_value(first+i),0,1) end
    local mode=math.floor(param_value(88)+.5)
    colors(.36,.85,.81)
    local px,py
    local segments=math.max(192,math.min(512,math.floor(w/3)))
    for k=0,segments do
      local phase=k/segments*count
      local a=math.floor(phase)%count
      local blend=phase-math.floor(phase)
      if mode==0 then blend=0
      elseif mode==2 then blend=blend*blend*(3-2*blend) end
      local v=values[a]+(values[(a+1)%count]-values[a])*blend
      local xx=x+k/segments*w
      local yy=y+(1-v)*h
      if px then gfx.line(px,py,xx,yy,1) end
      px,py=xx,yy
    end
  else
    local barw=w/count
    for i=0,count-1 do
      local v=clamp(param_value(first+i),0,1)
      rect(x+i*barw+1,y+(1-v)*h,math.max(1,barw-2),v*h,.34,.69,.83)
    end
  end
  local can_hit = UI_MY >= 120 and UI_MY < UI_H-45
  if hub>=0 and clicked and can_hit and hit(x,y,w,h) then
    reaper.Undo_BeginBlock()
    paint_drag={kind=kind,first=first,count=count,index=nil,value=nil}
  end
  if down and paint_drag and paint_drag.kind==kind and hub>=0 then
    local ix=clamp(math.floor((UI_MX-x)/w*(count-1)+.5),0,count-1)
    local value=clamp(1-(UI_MY-y)/h,0,1)
    local oldi=paint_drag.index
    if oldi~=nil and oldi~=ix then
      local dist=math.abs(ix-oldi)
      for k=1,dist do
        local at=oldi+(ix>oldi and k or -k)
        local v=paint_drag.value+(value-paint_drag.value)*(k/dist)
        reaper.TrackFX_SetParamNormalized(track,hub,first+at,v)
      end
    else
      reaper.TrackFX_SetParamNormalized(track,hub,first+ix,value)
    end
    paint_drag.index=ix
    paint_drag.value=value
  end
end

local function interpolation_menu()
  local opts={{name='Hold (sharp edges)',value=0},{name='Linear',value=1},
    {name='Smooth (soft corners)',value=2}}
  local v=choose_number(opts,'Curve interpolation')
  if v~=nil then set_param(88,v,'change curve interpolation') end
end

local function depth_target_menu(p)
  if hub<0 then say('Add ModHub first.') return end
  local opts={}
  for i,name in ipairs(DEPTH_TARGET_NAMES) do
    opts[#opts+1]={name=name,value=i-1}
  end
  local v=choose_number(opts,'Depth-modulation destination')
  if v~=nil then set_param(p,v,'choose depth modulation target') end
end

local function draw_curve_steps(clicked,down)
  local off=source_scroll
  local graphx,graphw=24,math.max(220,UI_W-48)
  ui_font(18)
  textat(24,133-off,'FREE-DRAW CYCLIC CURVE',.89,.96,1)
  ui_font(12)
  textat(331,138-off,'64 project-saved points. Use Precision Editor for accurate values.',.56,.74,.82)
  btn(math.max(820,UI_W-213),126-off,185,29,'Precision editor...',clicked,function()tab=12 end)
  point_editor('curve',CURVE_BASE,CURVE_POINTS,graphx,164-off,graphw,202,clicked,down)
  local y=380-off
  local sync=param_value(85)>.5
  btn(24,y,112,28,sync and 'Beat sync' or 'Free run',clicked,function()
    set_param(85,sync and 0 or 1,'toggle curve sync')
  end,sync)
  textat(151,y+7,'Rate',.64,.78,.87)
  edit_bar(194,y+5,155,17,84,clicked,down)
  textat(357,y+7,('%.2f Hz'):format(param_value(84)),.76,.89,.96)
  textat(471,y+7,'Period',.64,.78,.87)
  edit_bar(523,y+5,145,17,86,clicked,down)
  textat(674,y+7,('%.2f beats'):format(param_value(86)),.76,.89,.96)
  textat(800,y+7,'Phase',.64,.78,.87)
  edit_bar(851,y+5,131,17,87,clicked,down)
  textat(989,y+7,('%.0f deg'):format(param_value(87)),.76,.89,.96)
  local interp=math.floor(param_value(88)+.5)
  btn(24,420-off,153,28,({'Hold','Linear','Smooth'})[interp+1] or 'Interpolation',clicked,interpolation_menu)
  textat(192,427-off,'Presets:',.57,.73,.84)
  local presets={'Sine','Triangle','Ramp up','Ramp down','Square','Pulse','Flat','Random'}
  for i,name in ipairs(presets) do
    local bx=265+(i-1)*105
    btn(bx,420-off,98,28,name,clicked,function()paint_preset(CURVE_BASE,CURVE_POINTS,name)end)
  end
  ui_font(18)
  textat(24,477-off,'16-STEP SEQUENCER',.89,.96,1)
  ui_font(12)
  textat(280,483-off,'Click or drag vertical levels. Glide transitions to next step.',.54,.73,.83)
  point_editor('steps',STEPS_BASE,STEPS_POINTS,graphx,510-off,graphw,113,clicked,down)
  local sy=639-off
  local ssync=param_value(154)>.5
  btn(24,sy,112,28,ssync and 'Beat sync' or 'Free run',clicked,function()
    set_param(154,ssync and 0 or 1,'toggle step sync')
  end,ssync)
  textat(151,sy+7,'Rate',.64,.78,.87)
  edit_bar(194,sy+5,155,17,153,clicked,down)
  textat(357,sy+7,('%.2f Hz'):format(param_value(153)),.76,.89,.96)
  textat(471,sy+7,'Period',.64,.78,.87)
  edit_bar(523,sy+5,145,17,155,clicked,down)
  textat(674,sy+7,('%.2f beats'):format(param_value(155)),.76,.89,.96)
  textat(800,sy+7,'Glide',.64,.78,.87)
  edit_bar(851,sy+5,131,17,157,clicked,down)
  textat(989,sy+7,('%.2f'):format(param_value(157)),.76,.89,.96)
  textat(24,687-off,'Step phase',.57,.74,.83)
  edit_bar(113,683-off,150,17,156,clicked,down)
  textat(274,687-off,('%.0f deg'):format(param_value(156)),.77,.89,.96)
  btn(382,678-off,98,27,'Up ramp',clicked,function()paint_preset(STEPS_BASE,STEPS_POINTS,'Ramp up')end)
  btn(488,678-off,98,27,'Pulse',clicked,function()paint_preset(STEPS_BASE,STEPS_POINTS,'Pulse')end)
  btn(594,678-off,98,27,'Random',clicked,function()paint_preset(STEPS_BASE,STEPS_POINTS,'Random')end)
  btn(700,678-off,98,27,'Flat',clicked,function()paint_preset(STEPS_BASE,STEPS_POINTS,'Flat')end)
  if source_scroll>0 then
    textat(math.max(20,UI_W-215),125,'Mouse wheel: scroll  |  '..source_scroll..' px',.52,.71,.82)
  end
end

local function draw_mod_mod(clicked,down)
  ui_font(18)
  textat(24,135,'MODULATE THE MODULATORS',.91,.96,1)
  ui_font(13)
  textat(24,169,'Two independent routing slots change another generator DEPTH around its midpoint (0.5).',.64,.81,.89)
  textat(24,191,'The source is the original, pre-modulated signal; cyclic routes cannot feed back.',.5,.70,.80)
  for n=0,1 do
    local base=174+3*n
    local source=math.floor(param_value(base)+.5)
    local target=math.floor(param_value(base+1)+.5)
    local amount=param_value(base+2)
    local y=227+n*196
    local w=math.max(730,UI_W-48)
    rect(24,y,w,178,.11,.15,.195)
    ui_font(17)
    textat(40,y+14,'DEPTH MOD  '..(n+1),.90,.97,1)
    ui_font(12)
    textat(40,y+55,'Source',.54,.72,.83)
    btn(113,y+47,185,31,SOURCE_NAMES[source+1] or '?',clicked,function()src_selector(base)end)
    colors(.35,.79,.77);gfx.line(306,y+62,355,y+62)
    rect(356,y+42,132,43,.17,.30,.37)
    textat(371,y+57,'DEPTH x',.86,.96,1)
    colors(.35,.79,.77);gfx.line(488,y+62,538,y+62)
    textat(544,y+55,'Modulator',.54,.72,.83)
    btn(627,y+47,185,31,DEPTH_TARGET_NAMES[target+1] or '?',clicked,function()depth_target_menu(base+1)end)
    textat(40,y+109,'Bipolar amount',.63,.79,.86)
    edit_bar(158,y+109,380,19,base+2,clicked,down)
    textat(553,y+109,('Amount %+.2f'):format(amount),.83,.95,.98)
    textat(40,y+150,(source==0 or target==0) and 'Select a source and a depth target to activate this route.'
      or '0 = unchanged depth. Positive/negative amount can boost or reduce the shape.',.53,.69,.78)
  end
  textat(24,642,'Example: LFO 2  >  LFO 1 depth  /  +1.00 gives rhythmic amplitude changes.',.73,.85,.92)
  textat(24,669,'Depth modulation currently does not alter free/tempo speed, phase or routing-lane amounts.',.56,.73,.82)
end

-- General Modulation Matrix: 12 project-stored routes. Uses RAW sources for
-- deterministic, bounded cross-modulation; no Lua polling is required for DSP.
local function matrix_target_menu(p)
  if hub<0 then say('Add ModHub first.') return end
  local options={}
  for i,name in ipairs(MATRIX_TARGET_NAMES) do
    options[#options+1]={name=('%02d  %s'):format(i-1,name),value=i-1}
  end
  local v=choose_number(options,'Matrix destination')
  if v~=nil then set_param(p,v,'change matrix destination') end
end
local function matrix_clear_slot(slot)
  if hub<0 then return end
  local p=MATRIX_BASE+(slot-1)*4
  reaper.Undo_BeginBlock()
  for k=0,3 do reaper.TrackFX_SetParam(track,hub,p+k,0) end
  reaper.Undo_EndBlock(('ModHub: clear matrix route %02d'):format(slot),-1)
  say(('Cleared matrix route %02d.'):format(slot))
end
local function matrix_preset(source,target,amount,mode)
  if hub<0 then say('Add ModHub first.') return end
  local slot=nil
  for i=1,MATRIX_SLOTS do
    local p=MATRIX_BASE+(i-1)*4
    if math.floor(param_value(p)+.5)==0 or math.floor(param_value(p+1)+.5)==0 then
      slot=i;break
    end
  end
  if not slot then
    say('All 12 matrix routes are in use. Clear a route before adding a preset.')
    return
  end
  local p=MATRIX_BASE+(slot-1)*4
  reaper.Undo_BeginBlock()
  reaper.TrackFX_SetParam(track,hub,p,source)
  reaper.TrackFX_SetParam(track,hub,p+1,target)
  reaper.TrackFX_SetParam(track,hub,p+2,amount)
  reaper.TrackFX_SetParam(track,hub,p+3,mode or 0)
  reaper.Undo_EndBlock(('ModHub: add modulation preset route %02d'):format(slot),-1)
  local per_page=math.max(2,math.min(MATRIX_PER_PAGE,math.floor((UI_H-277-89)/57)))
  matrix_page=math.floor((slot-1)/per_page)
  say(('Added modulation route %02d.'):format(slot))
end
local function draw_general_matrix(clicked,down)
  ui_font(18)
  textat(20,131,'GENERAL MODULATION MATRIX    /    12 ROUTES',.91,.97,1)
  btn(UI_W-436,127,104,32,'Gate Grid',clicked,function()tab=8 end)
  btn(UI_W-324,127,104,32,'Node graph',clicked,function()
    matrix_view='nodes';node_page=matrix_page end)
  btn(UI_W-212,127,192,32,'Signal Flow view',clicked,function()
    matrix_view='flow'; flow_selected_slot=matrix_page*6+1 end)
  ui_font(12)
  textat(20,163,'Each source can control rate, phase, depth, lane mixing or another route amount. All sources are snapshotted.',.59,.79,.87)
  textat(20,183,'Route-amount controls use a two-pass snapshot, not recursive feedback. Bipolar input = -1..+1; unipolar = 0..+1.',.49,.68,.78)
  local preset_y=213
  textat(20,preset_y+7,'QUICK ROUTES',.61,.8,.87)
  btn(132,preset_y,196,29,'LFO 2 -> LFO 1 rate',clicked,function()matrix_preset(2,1,.5,0)end)
  btn(336,preset_y,204,29,'Curve -> LFO 1 phase',clicked,function()matrix_preset(9,5,.5,0)end)
  btn(548,preset_y,211,29,'XY Y -> Lane 1 amount A',clicked,function()matrix_preset(6,19,.5,0)end)
  btn(767,preset_y,204,29,'Steps -> Lane 1 bias',clicked,function()matrix_preset(10,35,.5,0)end)
  local per_page=math.max(2,math.min(MATRIX_PER_PAGE,math.floor((UI_H-277-89)/57)))
  local page_count=math.ceil(MATRIX_SLOTS/per_page)
  matrix_page=math.max(0,math.min(page_count-1,matrix_page))
  btn(UI_W-211,preset_y,87,29,'Prev page',clicked,function()matrix_page=(matrix_page-1+page_count)%page_count end)
  btn(UI_W-115,preset_y,95,29,'Next page',clicked,function()matrix_page=(matrix_page+1)%page_count end)
  textat(20,255,('ROUTES %02d-%02d    /    PAGE %d of %d'):format(matrix_page*per_page+1,math.min(12,matrix_page*per_page+per_page),matrix_page+1,page_count),.65,.82,.9)
  local top=277
  local spacing=math.max(57,math.min(76,math.floor((UI_H-top-83)/per_page)))
  local amountx=math.max(730,math.min(826,UI_W-435))
  for row=0,per_page-1 do
    local slot=matrix_page*per_page+row+1
    if slot<=MATRIX_SLOTS then
      local p=MATRIX_BASE+(slot-1)*4
      local src=math.floor(param_value(p)+.5)
      local target=math.floor(param_value(p+1)+.5)
      local amount=param_value(p+2)
      local mode=math.floor(param_value(p+3)+.5)
      local y=top+row*spacing
      rect(19,y,math.max(1200,UI_W-38),spacing-5,(slot%2==0) and .11 or .13,.159,.207)
      textat(29,y+11,('%02d'):format(slot),.88,.95,1)
      btn(65,y+7,154,30,SOURCE_NAMES[src+1] or '?',clicked,function()src_selector(p)end)
      colors(.33,.79,.76);gfx.line(227,y+22,254,y+22)
      btn(261,y+7,235,30,MATRIX_TARGET_NAMES[target+1] or '?',clicked,function()matrix_target_menu(p+1)end)
      textat(505,y+15,'AMOUNT',.5,.69,.8)
      edit_bar(569,y+12,137,20,p+2,clicked,down)
      textat(713,y+14,('%+.2f'):format(amount),.80,.91,.98)
      btn(amountx,y+7,111,30,mode==0 and 'Bipolar' or 'Unipolar',clicked,function()
        set_param(p+3,1-mode,'change matrix input polarity') end,mode==1)
      btn(amountx+120,y+7,77,30,'Clear',clicked,function()matrix_clear_slot(slot)end)
      local extra = target>=1 and target<=4 or target==13 or target==16
      local detail = extra and 'Rate: ±1 amount = ×4 / ÷4; integrated timing.' or
        ((target>=5 and target<=8 or target==14 or target==17) and 'Phase: ±1 = ±180 degrees.' or
        (target>=9 and target<=12 or target==15 or target==18) and 'Depth: ±1 changes amplitude by ±100%.' or
        target>=51 and 'Route amount: changes another matrix route strength (bounded, non-recursive).' or
        target>=19 and 'Mix: modifies the existing lane control, without writing automation.' or
        'Choose source + target; zero amount means bypass.')
      textat(65,y+43,detail,.48,.67,.77)
    end
  end
  ui_font(12)
  textat(20,UI_H-79,'Speed is bounded to 1/16–16x; depth, phase, lane controls and route amounts are clamped.',.53,.72,.81)
end

-- Visual signal-flow view. Source nodes are the ten JSFX generators,
-- each route is a parameter-stored matrix slot, targets use the same IDs as
-- the Rows editor. Live lane scopes sample actual linked output parameters.
-- We deliberately do NOT simulate "live route signals" from DSP settings.
local function flow_target_color(target)
  if target>=1 and target<=18 then
    if target<=4 or target==13 or target==16 then return .97,.69,.34 end -- rate
    if target<=8 or target==14 or target==17 then return .70,.57,.96 end -- phase
    return .33,.82,.78 -- depth
  end
  if target>=19 and target<=50 then return .39,.66,.98 end -- lane controls
  if target>=51 and target<=62 then return .96,.78,.42 end -- route amount
  return .38,.47,.54
end
local function flow_wire(x1,y1,x2,y2,r,g,b,highlight)
  local bend=math.min(82,(x2-x1)*.4)
  local x0,y0=x1,y1
  colors(r,g,b)
  for k=1,18 do
    local t=k/18;local u=1-t
    local x=u*u*u*x1+3*u*u*t*(x1+bend)+3*u*t*t*(x2-bend)+t*t*t*x2
    local y=u*u*u*y1+3*u*u*t*y1+3*u*t*t*y2+t*t*t*y2
    gfx.line(x0,y0,x,y,1)
    if highlight then gfx.line(x0,y0+1,x,y+1,1) end
    x0,y0=x,y
  end
end
local function flow_snapshot()
  local now=reaper.time_precise()
  if hub<0 or now-flow_last_sample<.055 then return end
  flow_last_sample=now
  flow_sample_pos=flow_sample_pos%48+1
  flow_sample_count=math.min(48,flow_sample_count+1)
  for n=1,NUM_LANES do
    flow_history[n][flow_sample_pos]=clamp(param_norm(OUTPUT_BASE+n-1),0,1)
  end
end
local function flow_lane_meters(clicked,y)
  local narrow=UI_H<665
  local columns=narrow and 8 or 4
  local cellw=(UI_W-44)/columns
  local rows=narrow and 1 or 2
  for n=1,NUM_LANES do
    local col=(n-1)%columns
    local row=math.floor((n-1)/columns)
    local x=20+col*cellw;local yy=y+row*30
    rect(x,yy,cellw-5,27,.115,.161,.213)
    local value=param_norm(OUTPUT_BASE+n-1)
    if hub<0 then value=.5 end
    local count=#(links[n] or {})
    local active=flow_selected_slot>0 and selected_lane==n
    textat(x+6,yy+7,narrow and ('L%d'):format(n) or ('LANE %d'):format(n),
      active and .95 or .65,active and .98 or .83,1)
    local scopex=x+(narrow and 29 or 66)
    local scopew=math.max(16,cellw-(narrow and 74 or 129))
    rect(scopex,yy+5,scopew,17,.072,.109,.15)
    colors(.21,.31,.39);gfx.line(scopex,yy+13,scopex+scopew,yy+13)
    local hist=flow_history[n]
    if flow_sample_count>1 then
      colors(.37,.87,.81)
      local px,py
      for k=0,flow_sample_count-1 do
        local idx=(flow_sample_pos-flow_sample_count+1+k-1)%48+1
        local v=hist[idx] or .5
        local xx=scopex+scopew*k/math.max(1,flow_sample_count-1)
        local sy=yy+20-13*v
        if px then gfx.line(px,py,xx,sy,1) end
        px,py=xx,sy
      end
    else
      rect(scopex,yy+18-12*value,scopew,2,.37,.87,.81)
    end
    if not narrow then textat(scopex+scopew+6,yy+7,('%d FX'):format(count),.59,.78,.83) end
    if clicked and hit(x,yy,cellw-5,27) then
      selected_lane=n;selected_target=1;tab=4;need_scan=true
    end
  end
end
local function draw_flow_matrix(clicked,down)
  ui_font(18)
  textat(20,131,'SIGNAL FLOW  /  12 MATRIX ROUTES',.91,.97,1)
  ui_font(12)
  textat(20,161,'Click a source to assign it to the selected route. Click a route to inspect it; click a target to change it.',.57,.76,.84)
  local page_count=2
  matrix_page=clamp(matrix_page,0,page_count-1)
  btn(UI_W-231,172,98,28,'Prev 6',clicked,function()
    matrix_page=(matrix_page+page_count-1)%page_count
    flow_selected_slot=matrix_page*6+1
  end)
  btn(UI_W-125,172,105,28,'Next 6',clicked,function()
    matrix_page=(matrix_page+1)%page_count
    flow_selected_slot=matrix_page*6+1
  end)
  textat(math.max(505,UI_W-391),179,('ROUTES %02d-%02d'):format(matrix_page*6+1,matrix_page*6+6),.64,.82,.9)
  local gy=210
  local gh=math.max(186,UI_H-422)
  rect(20,gy,UI_W-40,gh,.088,.119,.166)
  local sourcex=33
  local sourcew=math.min(165,math.floor(UI_W*.18))
  local routex=math.floor(UI_W*.34)
  local targetx=math.floor(UI_W*.615)
  local routew=math.min(170,targetx-routex-45)
  local targetw=math.max(135,UI_W-targetx-36)
  textat(sourcex,gy+7,'SOURCES',.52,.72,.81)
  textat(routex,gy+7,'ROUTE SLOTS',.52,.72,.81)
  textat(targetx,gy+7,'DESTINATIONS',.52,.72,.81)
  local srcstep=(gh-51)/10
  local rtstep=(gh-48)/6
  local source_y={}
  local used={}
  for slot=1,12 do
    local src=math.floor(param_value(MATRIX_BASE+(slot-1)*4)+.5)
    if src>0 and src<=10 then used[src]=(used[src] or 0)+1 end
  end
  local sel_p=MATRIX_BASE+(flow_selected_slot-1)*4
  local chosen_src=math.floor(param_value(sel_p)+.5)
  for src=1,10 do
    local y=gy+29+(src-1)*srcstep
    local sourceh=math.max(11,math.min(29,srcstep-3))
    source_y[src]=y+sourceh*.5
    local chosen=chosen_src==src
    local live=(used[src] or 0)>0
    rect(sourcex,y,sourcew,sourceh,
      chosen and .18 or .12,chosen and .36 or .20,chosen and .40 or .26)
    textat(sourcex+7,y+3,SOURCE_NAMES[src+1],live and .87 or .55,live and .95 or .71,1)
    if used[src] and sourcew>=150 then
      textat(sourcex+sourcew-21,y+3,tostring(used[src]),.48,.79,.82)
    end
    if clicked and hit(sourcex,y,sourcew,sourceh) and hub>=0 then
      set_param(sel_p,src,'assign signal-flow source')
      say('Route '..flow_selected_slot..' now uses '..SOURCE_NAMES[src+1])
    end
  end
  local nodes={}
  for row=0,5 do
    local slot=matrix_page*6+row+1
    local p=MATRIX_BASE+(slot-1)*4
    local src=math.floor(param_value(p)+.5)
    local target=math.floor(param_value(p+1)+.5)
    local amount=param_value(p+2)
    local midy=gy+30+row*rtstep+(rtstep-9)/2
    local routeh=math.max(17,math.min(36,rtstep-4))
    local y=midy-routeh/2
    local selected=(flow_selected_slot==slot)
    local r,g,b=flow_target_color(target)
    nodes[row+1]={slot=slot,midy=midy,src=src,target=target,r=r,g=g,b=b}
    if src>0 and src<=10 then
      flow_wire(sourcex+sourcew,source_y[src],routex-9,midy,
        selected and .46 or .27,selected and .91 or .59,selected and .84 or .65,selected)
    end
    if target>0 then
      flow_wire(routex+routew+7,midy,targetx-9,midy,
        selected and r or r*.63,selected and g or g*.63,selected and b or b*.63,selected)
    end
    rect(routex,y,routew,routeh,selected and .21 or .14,selected and .36 or .22,selected and .44 or .29)
    rect(routex,y,4,routeh,r,g,b)
    if routeh>=29 then
      textat(routex+13,y+4,('ROUTE %02d'):format(slot),.89,.95,1)
      textat(routex+13,y+19,('%+.2f  %s'):format(amount,param_value(p+3)>.5 and 'uni' or 'bi'),.63,.79,.87)
    else
      textat(routex+13,y+2,('%02d  %+.2f'):format(slot,amount),.89,.95,1)
    end
    -- An amount-intensity strip is a configured level (not DSP telemetry).
    rect(routex+routew-6,y+3,3,(routeh-6)*clamp(math.abs(amount),0,1),r,g,b)
    if clicked and hit(routex,y,routew,routeh) then
      flow_selected_slot=slot
    end
    rect(targetx,y,targetw,routeh,target>0 and .15 or .103,target>0 and .23 or .16,target>0 and .31 or .21)
    rect(targetx,y,4,routeh,r,g,b)
    local label=MATRIX_TARGET_NAMES[target+1] or 'Unknown'
    local maxchars=math.max(12,math.floor((targetw-22)/7.0))
    if #label>maxchars then label=label:sub(1,maxchars-3)..'...' end
    textat(targetx+12,y+(routeh>=29 and 10 or 2),label,target>0 and .87 or .53,target>0 and .93 or .70,1)
    if clicked and hit(targetx,y,targetw,routeh) then
      flow_selected_slot=slot
      matrix_target_menu(p+1)
    end
  end
  local iy=gy+gh+9
  rect(20,iy,UI_W-40,68,.115,.157,.205)
  local slot=flow_selected_slot
  local p=MATRIX_BASE+(slot-1)*4
  local src=math.floor(param_value(p)+.5)
  local target=math.floor(param_value(p+1)+.5)
  local mode=math.floor(param_value(p+3)+.5)
  ui_font(13)
  textat(30,iy+5,('EDIT ROUTE %02d'):format(slot),.92,.97,1)
  ui_font(12)
  btn(30,iy+29,148,29,SOURCE_NAMES[src+1] or 'Source',clicked,function()src_selector(p)end)
  btn(188,iy+29,245,29,MATRIX_TARGET_NAMES[target+1] or 'Destination',clicked,function()matrix_target_menu(p+1)end)
  textat(448,iy+7,('AMOUNT %+.2f'):format(param_value(p+2)),.68,.85,.9)
  local controlx=math.max(608,UI_W-351)
  edit_bar(445,iy+35,math.max(100,math.min(215,controlx-460)),17,p+2,clicked,down)
  btn(controlx,iy+29,110,29,mode==0 and 'Bipolar' or 'Unipolar',clicked,function()
    set_param(p+3,1-mode,'change flow input mode') end,mode==1)
  btn(controlx+119,iy+29,91,29,'Clear',clicked,function()matrix_clear_slot(slot)end)
  btn(controlx+219,iy+29,100,29,'Nodes view',clicked,function()matrix_view='nodes';node_page=matrix_page end)
  local ly=iy+80
  textat(20,ly-13,'LIVE OUTPUTS  /  click a lane to open its destination patchbay',.56,.74,.83)
  flow_lane_meters(clicked,ly+3)
end

-- v1.1: separate modulation and FX 8x32 patterns. No additional JSFX sliders.
-- Bitwise editing preserves the *other grid* and existing per-row wet fade.
local function grid_flags() return math.floor(param_value(GRID_ENABLE)+.5) end
local function mod_grid_enabled() return (grid_flags() & 1)~=0 end
local function independent_fx_enabled() return (grid_flags() & FX_INDEPENDENT_FLAG)~=0 end
local function fx_grid_running() return independent_fx_enabled() and (grid_flags() & FX_OFF_FLAG)==0 end
local function mod_grid_length() return math.floor(param_value(GRID_LENGTH)+.5)%8 end
local function fx_grid_length() return (math.floor(param_value(GRID_LENGTH)+.5)//8)%8 end
local function set_grid_flag(flag,enabled,label)
  local old=grid_flags()
  local new=enabled and (old | flag) or (old & (~flag))
  if new~=old then set_param(GRID_ENABLE,new,label) end
end
local function set_grid_length(fx_grid,choice)
  local old=math.floor(param_value(GRID_LENGTH)+.5)
  local new=fx_grid and ((old & (~(7<<3))) | (choice<<3)) or ((old & (~7)) | choice)
  if new~=old then set_param(GRID_LENGTH,new,fx_grid and 'FX loop length' or 'modulation loop length') end
end
local function grid_mask_param(lane,cell)
  return GRID_MASK_BASE+(lane-1)*2+math.floor((cell-1)/16)
end
local function grid_bit(lane,cell,fx_grid)
  local mask=math.floor(param_value(grid_mask_param(lane,cell))+.5)
  local shift=((cell-1)%16)+(fx_grid and (cell<=16 and 16 or 24) or 0)
  return (mask & (1<<shift))~=0
end
local function grid_set_cell(lane,cell,on,fx_grid)
  if hub<0 or lane<1 or lane>8 or cell<1 or cell>32 then return end
  local p=grid_mask_param(lane,cell)
  local mask=math.floor(param_value(p)+.5)
  local shift=((cell-1)%16)+(fx_grid and (cell<=16 and 16 or 24) or 0)
  local bit=1<<shift
  local value=on and (mask | bit) or (mask & (~bit))
  if value~=mask then reaper.TrackFX_SetParam(track,hub,p,value) end
end
-- Compatibility aliases retained for previous mock tests and original Gate Grid.
local function gate_bit(lane,cell) return grid_bit(lane,cell,false) end
local function gate_set_cell(lane,cell,on) grid_set_cell(lane,cell,on,false) end
local function grid_preset(lane,mode,fx_grid)
  if hub<0 then say('Add ModHub first.') return end
  if fx_grid and not independent_fx_enabled() then say('Enable Independent FX Grid first.') return end
  reaper.Undo_BeginBlock()
  local first,last=lane or 1,lane or 8
  for n=first,last do
    for c=1,32 do
      local on=mode=='on' or (mode=='alternate' and c%2==1) or
        (mode=='pulse' and (c-1)%4==0) or (mode=='random' and math.random()>.5)
      grid_set_cell(n,c,on,fx_grid)
    end
  end
  reaper.Undo_EndBlock('ModHub: set '..(fx_grid and 'FX' or 'mod')..' pattern '..mode,-1)
end
local function gate_preset(lane,mode) grid_preset(lane,mode,false) end
-- First activation copies the current modulation pattern. Subsequent toggles
-- preserve FX patterns, using a persistent initialized flag. No audible change
-- on migration when both loop lengths are initially equal.
local function set_fx_independent(enabled)
  if not ensure_hub() then return end
  local flags=grid_flags()
  local active=(flags & FX_INDEPENDENT_FLAG)~=0
  if active==enabled then return end
  reaper.Undo_BeginBlock()
  if enabled and (flags & FX_INIT_FLAG)==0 then
    for lane=1,8 do
      for cell=1,32 do
        grid_set_cell(lane,cell,not mod_grid_enabled() or gate_bit(lane,cell),true)
      end
    end
    local old=math.floor(param_value(GRID_LENGTH)+.5)
    local length=old%8
    reaper.TrackFX_SetParam(track,hub,GRID_LENGTH,(old & (~(7<<3)))|(length<<3))
    flags=flags | FX_INIT_FLAG
  end
  flags=enabled and (flags | FX_INDEPENDENT_FLAG) or (flags & (~FX_INDEPENDENT_FLAG))
  reaper.TrackFX_SetParam(track,hub,GRID_ENABLE,flags)
  reaper.Undo_EndBlock('ModHub: '..(enabled and 'enable independent FX patterns' or 'share modulation patterns'),-1)
  say(enabled and 'Independent FX grid enabled. Copied the effective modulation pattern on first use.' or
      'FX switching now follows the modulation grid; independent patterns have been preserved.')
end
local function grid_length_menu(fx_grid)
  local opts={}
  for i,v in ipairs(GRID_BARS) do opts[i]={name=v..(v==1 and ' bar' or ' bars'),value=i-1} end
  local choice=choose_number(opts,fx_grid and 'FX pattern length' or 'Modulation pattern length')
  if choice~=nil then set_grid_length(fx_grid,choice) end
end
local function draw_grid(clicked,down,fx_grid)
  local independent=independent_fx_enabled()
  local enabled=fx_grid and fx_grid_running() or mod_grid_enabled()
  local paintable=hub>=0 and (not fx_grid or independent)
  local selected=fx_grid and fx_grid_selected_lane or grid_selected_lane
  ui_font(18)
  textat(20,133,fx_grid and 'FX SWITCH GRID   /   8 ROWS × 32 STEPS' or
    'MODULATION GATE GRID   /   8 LANES × 32 STEPS',.93,.97,1)
  ui_font(12)
  textat(20,161,fx_grid and
    (independent and 'Lit = FX enabled / wet; dark = bypassed / dry. This grid is independent of modulation.' or
      'Shared mode: FX follow the Modulation Gate Grid. Enable Independent FX Grid to edit separate patterns.') or
    'These cells gate modulation only. Open FX Grid to sequence effect activation independently.',.58,.77,.87)
  if fx_grid then
    btn(20,185,188,30,independent and 'Independent FX: ON' or 'Independent FX: OFF',clicked,function()
      set_fx_independent(not independent)
    end,independent)
  else
    btn(20,185,131,30,enabled and 'Grid: ON' or 'Grid: OFF',clicked,function()
      set_grid_flag(1,not enabled,'toggle modulation gate grid') end,enabled)
  end
  local bars=GRID_BARS[(fx_grid and fx_grid_length() or mod_grid_length())+1] or 8
  local xbtn=fx_grid and 221 or 162
  btn(xbtn,185,132,30,bars..' bar loop',clicked,function()grid_length_menu(fx_grid)end)
  if not fx_grid then
    textat(313,194,'Fade',.64,.8,.86)
    edit_bar(355,191,160,19,GRID_FADE,clicked,down)
    textat(524,194,('%.0f ms'):format(param_value(GRID_FADE)),.81,.91,.98)
    textat(651,193,'Click/drag cells. Longer loops use larger rhythmic divisions.',.51,.71,.8)
  else
    btn(365,185,144,30,'FX assignments',clicked,function()tab=9 end)
    btn(520,185,158,30,'Modulation Grid',clicked,function()tab=8 end)
    btn(687,185,139,30,fx_grid_running() and 'FX grid: ON' or 'FX grid: OFF',clicked,function()
      if not independent then say('Enable Independent FX Grid first.')
      else set_grid_flag(FX_OFF_FLAG,fx_grid_running(),'toggle independent FX grid') end
    end,fx_grid_running())
    textat(842,193,'Wet fades: FX Switch.',.51,.71,.8)
  end
  local x=172
  local width=math.max(480,UI_W-x-22)
  local cw=width/32
  local top=266
  local rowh=43
  local packed_playhead=0 -- v1.2: slider248 is the scene selector; no longer a playhead monitor
  local step=(fx_grid and (packed_playhead//32)%32 or packed_playhead%32)+1
  for k=1,32 do
    local xx=x+(k-1)*cw
    if k==step and enabled then rect(xx,235,cw-1,354,.16,.29,.32) end
    if (k-1)%4==0 then textat(xx+2,242,tostring(k),.62,.77,.83) end
  end
  for lane=1,8 do
    local yy=top+(lane-1)*rowh
    local marked=(selected==lane)
    rect(20,yy,138,rowh-3,marked and .17 or .11,marked and .32 or .17,marked and .37 or .22)
    textat(30,yy+8,(fx_grid and 'Switch ' or 'Lane ')..lane,.85,.94,1)
    textat(30,yy+23,fx_grid and ('%d assigned FX'):format(#(bypass_links[lane] or {})) or
      ('%d params'):format(#(links[lane] or {})),.49,.71,.79)
    if clicked and hit(20,yy,138,rowh-3) then
      if fx_grid then fx_grid_selected_lane=lane; bypass_selected_lane=lane
      else grid_selected_lane=lane end
      selected=lane
    end
    for c=1,32 do
      local xx=x+(c-1)*cw
      local on=fx_grid and (independent and grid_bit(lane,c,true) or gate_bit(lane,c)) or gate_bit(lane,c)
      rect(xx+1,yy+2,math.max(1,cw-2),rowh-6,on and .25 or .105,on and .71 or .15,on and .62 or .19)
      if (c-1)%4==0 then rect(xx,yy,1,rowh-2,.37,.49,.55) end
      if clicked and hit(xx,yy,cw,rowh-2) and paintable then
        if fx_grid then fx_grid_selected_lane=lane; bypass_selected_lane=lane
        else grid_selected_lane=lane end
        selected=lane
        reaper.Undo_BeginBlock()
        grid_paint={lane=lane,cell=c,on=not on,fx=fx_grid}
        grid_set_cell(lane,c,not on,fx_grid)
      end
    end
  end
  if grid_paint and down and grid_paint.fx==fx_grid and paintable then
    local lane=math.floor((UI_MY-top)/rowh)+1
    local cell=math.floor((UI_MX-x)/cw)+1
    if lane>=1 and lane<=8 and cell>=1 and cell<=32 then
      local last=grid_paint
      local n=math.max(math.abs(cell-last.cell),math.abs(lane-last.lane))
      for t=1,n do
        local r=math.floor(last.lane+(lane-last.lane)*t/n+.5)
        local c=math.floor(last.cell+(cell-last.cell)*t/n+.5)
        grid_set_cell(r,c,last.on,fx_grid)
      end
      last.lane=lane;last.cell=cell
    end
  end
  local by=top+rowh*8+16
  textat(22,by+7,'PATTERN / '..(fx_grid and 'SWITCH ' or 'LANE ')..selected,.64,.8,.88)
  btn(209,by,92,28,'All ON',clicked,function()grid_preset(selected,'on',fx_grid)end)
  btn(309,by,92,28,'All OFF',clicked,function()grid_preset(selected,'off',fx_grid)end)
  btn(409,by,111,28,'Alternating',clicked,function()grid_preset(selected,'alternate',fx_grid)end)
  btn(527,by,86,28,'Pulse',clicked,function()grid_preset(selected,'pulse',fx_grid)end)
  btn(622,by,93,28,'Random',clicked,function()grid_preset(selected,'random',fx_grid)end)
  btn(726,by,125,28,'All lanes ON',clicked,function()grid_preset(nil,'on',fx_grid)end)
  if fx_grid and not independent then
    textat(22,by+42,'Shared mode is read-only here. Enable Independent FX Grid to draw a new FX pattern.',.76,.71,.52)
  else
    textat(22,by+42,fx_grid and 'Independent FX timing and rows; hard/wet switching settings are unchanged.' or
      'Modulation and FX use independent patterns when Independent FX Grid is ON.',.51,.7,.78)
  end
  if UI_H<by+89 then textat(20,UI_H-62,'Increase window height for the grid presets.',.8,.68,.5) end
end
local function draw_gate_grid(clicked,down) draw_grid(clicked,down,false) end
local function draw_fx_grid(clicked,down) draw_grid(clicked,down,true) end

-- FX Switch: shared legacy or independent per-FX 32-cell patterns control wrapper bypass.
-- Everything is linked natively; closing this Lua window stops only the UI.
local function draw_fx_switch(clicked,down)
  ui_font(18)
  textat(20,134,'FX SWITCH  /  HARD BYPASS + SMOOTH WET/DRY',.92,.97,1)
  ui_font(12)
  textat(20,161,independent_fx_enabled() and
    'FX use independent patterns and loop timing. Hard bypass is instant; Wet mode fades.' or
    'FX currently follow Modulation Gate Grid. Switch to independent patterns using FX Grid.',.61,.79,.87)
  local independent=independent_fx_enabled()
  btn(20,185,132,31,independent and 'FX: SEPARATE' or 'FX: SHARED',clicked,function()
    set_fx_independent(not independent)
  end,independent)
  btn(164,185,142,31,'Edit FX grid',clicked,function()tab=10;fx_grid_selected_lane=bypass_selected_lane end)
  btn(320,185,155,31,'Assign FX to row',clicked,function()browse_fx_switch(bypass_selected_lane)end)
  textat(496,191,'Changes take effect during REAPER playback (including renders, host-dependent).',.55,.73,.81)
  local leftx=20; local midx=284
  local top=239; local rowh=42
  for lane=1,NUM_LANES do
    local yy=top+(lane-1)*rowh
    local selected=lane==bypass_selected_lane
    rect(leftx,yy,245,rowh-5,selected and .17 or .105,selected and .34 or .15,selected and .37 or .22)
    ui_font(13)
    textat(31,yy+6,('SWITCH %d'):format(lane),.87,.94,.99)
    ui_font(11)
    textat(32,yy+25,('%d FX  •  %s'):format(#(bypass_links[lane] or {}),
      switch_fade_ms(lane)>0 and ('WET '..switch_fade_ms(lane)..'ms') or 'HARD'),.55,.76,.83)
    if clicked and hit(leftx,yy,245,rowh-5) then
      bypass_selected_lane=lane;bypass_target_page=0
    end
    -- A compact at-a-glance view of the row's actual saved gate pattern.
    local gx=midx; local cw=math.max(8,math.min(22,(UI_W-midx-28)/32))
    for cell=1,32 do
      local on=independent and grid_bit(lane,cell,true) or gate_bit(lane,cell)
      rect(gx+(cell-1)*cw+1,yy+8,cw-2,27,
        on and .26 or .11,on and .72 or .18,on and .62 or .21)
    end
  end
  local pane=top+8*rowh+7
  rect(20,pane,UI_W-40,157,.11,.16,.21)
  ui_font(15)
  textat(31,pane+9,('SWITCH %d DESTINATIONS'):format(bypass_selected_lane),.89,.96,1)
  btn(276,pane+5,105,28,'Add FX',clicked,function()browse_fx_switch(bypass_selected_lane)end)
  btn(395,pane+5,120,28,'Edit FX grid',clicked,function()tab=10;fx_grid_selected_lane=bypass_selected_lane end)
  local ms=switch_fade_ms(bypass_selected_lane)
  btn(530,pane+5,159,28,ms>0 and 'Mode: Smooth wet' or 'Mode: Hard',clicked,function()
    switch_row_fade(bypass_selected_lane,ms>0 and 0 or 20)
  end,ms>0)
  if ms>0 then
    btn(701,pane+5,132,28,('Fade %d ms'):format(ms),clicked,function()
      local old=ms
      local ok,s=reaper.GetUserInputs('FX wet/dry crossfade',1,'Fade time (1-250 ms):',tostring(old))
      if ok then switch_row_fade(bypass_selected_lane,tonumber(s) or -1) end
    end)
  end
  local assigned=bypass_links[bypass_selected_lane] or {}
  if #assigned==0 then
    ui_font(12)
    textat(32,pane+55,'No FX assigned. Click Add FX, then edit the FX Grid pattern.',.65,.78,.85)
  else
    local pages=math.max(1,math.ceil(#assigned/2))
    bypass_target_page=math.min(bypass_target_page,pages-1)
    if pages>1 then
      btn(UI_W-237,pane+5,100,28,'Previous',clicked,function()bypass_target_page=math.max(0,bypass_target_page-1)end)
      btn(UI_W-127,pane+5,99,28,'Next',clicked,function()bypass_target_page=math.min(pages-1,bypass_target_page+1)end)
    end
    for i=1,2 do
      local t=assigned[bypass_target_page*2+i]
      if t then
        local yy=pane+41+(i-1)*40
        ui_font(12)
        textat(32,yy+5,(t.fx+1)..': '..t.name:sub(1,62),.85,.93,.97)
        local inverted=t.inverted
        btn(UI_W-282,yy,132,28,inverted and 'Inverted' or 'Normal',clicked,function()invert_fx_bypass(t.fx);need_scan=true end,inverted)
        btn(UI_W-137,yy,109,28,'Unlink',clicked,function()unlink_fx_bypass(t.fx)end)
      end
    end
  end
  ui_font(12)
  textat(22,pane+128,'Hard links :bypass; Smooth links :wet. Inverted switches ON/OFF; unlink before changing row type.',.54,.73,.82)
  textat(22,pane+144,'Wet switching keeps FX processing. Prefer fully-wet effects (e.g. delay/reverb) for predictable mixes.',.74,.68,.53)
end

-- Project-saved positions, separately for each hub. Values are relative to
-- the graph canvas, so resizing doesn't invalidate the layout.
local function node_project_key()
  local guid=track and reaper.GetTrackGUID and reaper.GetTrackGUID(track)
  if not guid or guid=='' then guid=(hub>=0 and reaper.TrackFX_GetFXGUID(track,hub)) or 'no-track' end
  return tostring(guid)
end
local function node_default(kind,id)
  if kind=='s' then
    local col=math.floor((id-1)/5)
    return .02+col*.16,.11+((id-1)%5)*.18
  elseif kind=='r' then
    return .405,.10+((id-1)%6)*.158
  else
    return .735,.10+((id-1)%6)*.158
  end
end
local function node_get(kind,id)
  local key=node_project_key()
  if node_context~=key then node_positions={};node_context=key end
  local name=kind..id
  if node_positions[name] then return node_positions[name] end
  local ok,str=reaper.GetProjExtState(0,'ModHub_v08_nodes',key..':'..name)
  local x,y=str:match('^([%d%.]+),([%d%.]+)$')
  if ok==0 or not x then x,y=node_default(kind,id) else x=tonumber(x);y=tonumber(y) end
  local pos={x=clamp(x,0,.95),y=clamp(y,0,.94)}
  node_positions[name]=pos
  return pos
end
local function node_save(kind,id)
  local n=node_get(kind,id)
  reaper.SetProjExtState(0,'ModHub_v08_nodes',node_project_key()..':'..kind..id,
    ('%.5f,%.5f'):format(n.x,n.y))
end
local function draw_node_wire(x1,y1,x2,y2,r,g,b)
  local bend=math.max(24,math.abs(x2-x1)*.32)
  local ox,oy=x1,y1
  colors(r,g,b)
  for i=1,20 do
    local t=i/20;local u=1-t
    local xx=u*u*u*x1+3*u*u*t*(x1+bend)+3*u*t*t*(x2-bend)+t*t*t*x2
    local yy=u*u*u*y1+3*u*u*t*y1+3*u*t*t*y2+t*t*t*y2
    gfx.line(ox,oy,xx,yy,1);ox,oy=xx,yy
  end
end
local function draw_nodes(clicked,down)
  ui_font(18)
  textat(20,131,'NODE EDITOR   /   GENERAL MODULATION ROUTES',.91,.97,1)
  ui_font(12)
  textat(20,160,'Drag nodes by their body. Drag the round source output to a route input. Drag a route output onto an existing target.',.53,.75,.83)
  btn(UI_W-338,172,100,27,'Previous 6',clicked,function()node_page=(node_page+1)%2 end)
  btn(UI_W-229,172,98,27,'Next 6',clicked,function()node_page=(node_page+1)%2 end)
  btn(UI_W-120,172,101,27,'Rows view',clicked,function()matrix_view='rows';matrix_page=node_page end)
  local cx,cy,cw,ch=19,206,UI_W-38,math.max(315,UI_H-391)
  rect(cx,cy,cw,ch,.087,.121,.167)
  local nodes={}
  local srch,routeh,targeth=34,45,38
  local srcw,routew,targetw=137,158,195
  local function register(kind,id,title,w,h,color)
    local pos=node_get(kind,id)
    local xx=cx+pos.x*cw;local yy=cy+pos.y*ch
    xx=clamp(xx,cx+5,cx+cw-w-8);yy=clamp(yy,cy+4,cy+ch-h-4)
    local n={kind=kind,id=id,x=xx,y=yy,w=w,h=h,title=title,col=color}
    nodes[kind..id]=n
    return n
  end
  for src=1,10 do register('s',src,SOURCE_NAMES[src+1],srcw,srch,{.32,.76,.78}) end
  for r=node_page*6+1,node_page*6+6 do
    local p=MATRIX_BASE+(r-1)*4
    local dest=math.floor(param_value(p+1)+.5)
    register('r',r,'Route '..r,routew,routeh,{.92,.70,.34})
    register('t',r,MATRIX_TARGET_NAMES[dest+1] or 'Off',targetw,targeth,{flow_target_color(dest)})
  end
  -- First draw wires, then nodes and their hit areas.
  for r=node_page*6+1,node_page*6+6 do
    local p=MATRIX_BASE+(r-1)*4
    local src=math.floor(param_value(p)+.5)
    local dest=math.floor(param_value(p+1)+.5)
    local rn=nodes['r'..r];local tn=nodes['t'..r]
    local sn=nodes['s'..src]
    if sn then draw_node_wire(sn.x+sn.w,sn.y+sn.h/2,rn.x,rn.y+rn.h/2,.28,.78,.77) end
    if dest>0 then
      local cr,cg,cb=flow_target_color(dest)
      draw_node_wire(rn.x+rn.w,rn.y+rn.h/2,tn.x,tn.y+tn.h/2,cr,cg,cb)
    end
  end
  node_port_list={}
  for _,kind in ipairs({'s','r','t'}) do
    local startid,endid=kind=='s' and 1 or node_page*6+1,kind=='s' and 10 or node_page*6+6
    for id=startid,endid do
      local n=nodes[kind..id]
      if n then
        local selected=kind=='r' and flow_selected_slot==id
        rect(n.x,n.y,n.w,n.h,selected and .19 or .13,selected and .34 or .20,selected and .41 or .27)
        rect(n.x,n.y,n.w,3,table.unpack(n.col))
        local label=n.title
        local maxchars=math.floor((n.w-19)/7)
        if #label>maxchars then label=label:sub(1,maxchars-3)..'...' end
        textat(n.x+9,n.y+8,label,.91,.96,1)
        if kind=='r' then
          textat(n.x+10,n.y+26,('%+.2f'):format(param_value(MATRIX_BASE+(id-1)*4+2)),.55,.77,.84)
        end
        local mid=n.y+n.h/2
        if kind~='s' then
          gfx.set(.56,.73,.89,1);gfx.circle(n.x,mid,6,1,1)
          node_port_list[#node_port_list+1]={kind=kind,id=id,dir='in',x=n.x,y=mid}
        end
        if kind~='t' then
          gfx.set(.38,.87,.81,1);gfx.circle(n.x+n.w,mid,6,1,1)
          node_port_list[#node_port_list+1]={kind=kind,id=id,dir='out',x=n.x+n.w,y=mid}
        end
        if clicked and hub>=0 then
          local consumed=false
          for _,port in ipairs(node_port_list) do
            if port.kind==kind and port.id==id and
              math.abs(UI_MX-port.x)<10 and math.abs(UI_MY-port.y)<10 then
              if port.dir=='out' then node_gesture={mode='connect',kind=kind,id=id} end
              consumed=true;break
            end
          end
          if not consumed and hit(n.x,n.y,n.w,n.h) then
            node_gesture={mode='move',kind=kind,id=id,
              dx=UI_MX-n.x,dy=UI_MY-n.y,startx=UI_MX,starty=UI_MY}
            if kind=='r' or kind=='t' then flow_selected_slot=id end
          end
        end
      end
    end
  end
  if node_gesture and node_gesture.mode=='move' and down then
    local n=nodes[node_gesture.kind..node_gesture.id]
    if n then
      local pos=node_get(n.kind,n.id)
      pos.x=clamp((UI_MX-node_gesture.dx-cx)/cw,0,(cw-n.w-10)/cw)
      pos.y=clamp((UI_MY-node_gesture.dy-cy)/ch,0,(ch-n.h-5)/ch)
    end
  elseif node_gesture and node_gesture.mode=='connect' then
    local n=nodes[node_gesture.kind..node_gesture.id]
    if n and down then
      draw_node_wire(n.x+n.w,n.y+n.h/2,UI_MX,UI_MY,.87,.92,.61)
    end
  end
  if mouse_released and node_gesture then
    local g=node_gesture
    if g.mode=='move' then
      node_save(g.kind,g.id)
      if g.kind=='t' and math.abs(UI_MX-g.startx)+math.abs(UI_MY-g.starty)<4 then
        matrix_target_menu(MATRIX_BASE+(g.id-1)*4+1)
      end
    elseif g.mode=='connect' then
      for _,port in ipairs(node_port_list) do
        if port.dir=='in' and math.abs(UI_MX-port.x)<13 and math.abs(UI_MY-port.y)<13 then
          if g.kind=='s' and port.kind=='r' then
            flow_selected_slot=port.id
            set_param(MATRIX_BASE+(port.id-1)*4,g.id,'node source connection')
          elseif g.kind=='r' and port.kind=='t' then
            local dest=math.floor(param_value(MATRIX_BASE+(port.id-1)*4+1)+.5)
            if dest>0 then
              set_param(MATRIX_BASE+(g.id-1)*4+1,dest,'node destination connection')
            else
              flow_selected_slot=g.id
              matrix_target_menu(MATRIX_BASE+(g.id-1)*4+1)
            end
          end
          break
        end
      end
    end
    node_gesture=nil
  end
  local iy=cy+ch+8
  rect(20,iy,UI_W-40,109,.115,.157,.203)
  local slot=flow_selected_slot
  if math.floor((slot-1)/6)~=node_page then slot=node_page*6+1;flow_selected_slot=slot end
  local p=MATRIX_BASE+(slot-1)*4
  textat(30,iy+8,('ROUTE %02d  /  DOUBLE-USE: SELECT + EDIT'):format(slot),.88,.96,1)
  btn(30,iy+37,175,30,SOURCE_NAMES[math.floor(param_value(p)+.5)+1] or 'Source',clicked,function()src_selector(p)end)
  btn(215,iy+37,250,30,MATRIX_TARGET_NAMES[math.floor(param_value(p+1)+.5)+1] or 'Target',clicked,function()matrix_target_menu(p+1)end)
  textat(482,iy+43,('Amount %+.2f'):format(param_value(p+2)),.72,.87,.93)
  edit_bar(596,iy+42,140,18,p+2,clicked,down)
  local mode=param_value(p+3)>.5
  btn(746,iy+37,112,30,mode and 'Unipolar' or 'Bipolar',clicked,function()set_param(p+3,mode and 0 or 1,'route mode')end)
  btn(867,iy+37,85,30,'Clear',clicked,function()matrix_clear_slot(slot)end)
  btn(964,iy+37,126,30,'Signal Flow',clicked,function()matrix_view='flow';matrix_page=node_page end)
  btn(1098,iy+37,113,30,'Gate Grid',clicked,function()tab=8 end)
  textat(30,iy+79,'Use target menus to define new destinations; connect routes to existing target nodes to reuse a destination.',.49,.69,.78)
end


-- SCENES: slider248 selects the 16 snapshots stored in JSFX @serialize.
-- Song arrangement intentionally uses REAPER's own square-shaped FX automation
-- envelope: no transport polling or Lua background conductor is required.
local function scene_name(n)
  if hub < 0 then return ('Scene %02d'):format(n+1) end
  local key='scene_'..(reaper.TrackFX_GetFXGUID(track,hub) or '?')..'_'..n
  local ok,val=reaper.GetProjExtState(0,'ModHub_SceneNames',key)
  return ok==1 and val~='' and val or ('Scene %02d'):format(n+1)
end
local function rename_scene(n)
  if hub<0 then say('Add ModHub first.') return end
  local ok,answer=reaper.GetUserInputs('Scene name',1,'Name:',scene_name(n))
  if ok then
    local key='scene_'..(reaper.TrackFX_GetFXGUID(track,hub) or '?')..'_'..n
    reaper.SetProjExtState(0,'ModHub_SceneNames',key,answer)
    say('Renamed scene '..(n+1))
  end
end
local function current_scene()
  return clamp(math.floor(param_value(SCENE_PARAM)+.5),0,15)
end
local function activate_scene(n)
  if not ensure_hub() then return end
  n=clamp(math.floor(n),0,15)
  reaper.TrackFX_SetParam(track,hub,SCENE_PARAM,n)
  scene_selected=n
  say('Selected '..scene_name(n)..'. Edits to this scene are saved in JSFX state.')
end
function duplicate_scene()
  if hub<0 then say('Add ModHub first.') return end
  local from=current_scene()
  local ok,value=reaper.GetUserInputs('Duplicate scene '..(from+1),1,'Destination scene (1-16):',tostring(math.min(16,from+2)))
  local dest=tonumber(value)
  if not ok then return end
  if not dest or dest%1~=0 or dest<1 or dest>16 or dest==from+1 then
    say('Choose a different destination from 1 to 16.') return
  end
  -- Copy live engine settings only, NOT the 8 output parameters. The JSFX
  -- captures the outgoing scene on selector change, then initializes the
  -- destination with these values. Native FX links remain project-global.
  local copy={}
  for p=0,246 do
    if p<76 or p>83 then copy[#copy+1]={p,reaper.TrackFX_GetParam(track,hub,p)} end
  end
  reaper.Undo_BeginBlock()
  activate_scene(dest-1)
  for _,entry in ipairs(copy) do reaper.TrackFX_SetParam(track,hub,entry[1],entry[2]) end
  reaper.Undo_EndBlock('ModHub: duplicate scene',-1)
  say(('Copied scene %d to scene %d. Switch away to snapshot it.'):format(from+1,dest))
end

local function scene_envelope(create)
  if hub<0 then return nil end
  return reaper.GetFXEnvelope(track,hub,SCENE_PARAM,create)
end
local function song_events()
  local env=scene_envelope(false)
  local ret={}
  if not env then return ret end
  for i=0,reaper.CountEnvelopePointsEx(env,-1)-1 do
    local ok,at,value,shape=reaper.GetEnvelopePointEx(env,-1,i)
    if ok then
      local _,measure=reaper.TimeMap2_timeToBeats(0,at)
      ret[#ret+1]={index=i,time=at,bar=(measure or 0)+1,scene=clamp(math.floor(value*15+.5),0,15),shape=shape}
    end
  end
  return ret
end
local function add_song_event(bar,scene)
  if not ensure_hub() then return end
  bar=clamp(math.floor(tonumber(bar) or 1),1,100000)
  scene=clamp(math.floor(tonumber(scene) or 1),1,16)
  local env=scene_envelope(true)
  if not env then say('Could not create the scene automation envelope.') return end
  local at=reaper.TimeMap_GetMeasureInfo(0,bar-1)
  if not at then say('Could not resolve bar in project tempo map.') return end
  reaper.Undo_BeginBlock()
  -- Remove a previous point on exactly the same bar boundary, not the rest of
  -- the envelope, so manual REAPER editing remains possible.
  reaper.DeleteEnvelopePointRangeEx(env,-1,at-0.0000001,at+0.0000001)
  reaper.InsertEnvelopePointEx(env,-1,at,(scene-1)/15,1,0,false,false) -- normalized FX envelope, square shape
  reaper.Envelope_SortPointsEx(env,-1)
  if reaper.SetEnvelopeInfo_Value then
    reaper.SetEnvelopeInfo_Value(env,'B_ACTIVE',1)
    reaper.SetEnvelopeInfo_Value(env,'B_VISIBLE',1)
  end
  reaper.UpdateArrange()
  reaper.Undo_EndBlock(('ModHub: scene %d at bar %d'):format(scene,bar),-1)
  say(('Bar %d selects scene %d'):format(bar,scene))
end
local function prompt_song_event()
  local _,measure=reaper.TimeMap2_timeToBeats(0,reaper.GetCursorPosition())
  local default=('%d,%d'):format((measure or 0)+1,current_scene()+1)
  local ok,v=reaper.GetUserInputs('Add song scene change',2,'Bar (1-based),Scene (1-16)',default)
  if ok then
    local bar,scene=v:match('^%s*(%d+)%s*,%s*(%d+)%s*$')
    if bar and scene then add_song_event(bar,scene)
    else say('Enter bar,scene, for example 33,4') end
  end
end
local function delete_song_event(idx)
  local env=scene_envelope(false)
  if not env then return end
  reaper.Undo_BeginBlock()
  reaper.DeleteEnvelopePointEx(env,-1,idx)
  reaper.Envelope_SortPointsEx(env,-1)
  reaper.Undo_EndBlock('ModHub: remove song scene change',-1)
end
local function draw_scenes(clicked,down)
  ui_font(20)
  textat(24,139,'SCENES & SONG ARRANGEMENT',.9,.96,1)
  ui_font(12)
  textat(24,169,'Each scene stores LFOs, curves, steps, matrices, modulation gates and FX patterns.',.62,.77,.86)
  textat(24,188,'Select a scene and edit any other ModHub page. Changes follow that scene automatically.',.56,.71,.80)
  local active=hub>=0 and current_scene() or 0
  local cw=math.min(242,math.max(160,math.floor((UI_W-70)/4)))
  for n=0,15 do
    local x=24+(n%4)*(cw+8)
    local y=220+math.floor(n/4)*44
    btn(x,y,cw,38,('%02d  %s%s'):format(n+1,scene_name(n),n==active and '  ●' or ''),clicked,function()
      activate_scene(n)
    end,n==active)
  end
  local bottom=410
  btn(24,bottom,169,30,'Rename selected...',clicked,function()rename_scene(active)end)
  btn(202,bottom,170,30,'Add change at bar...',clicked,prompt_song_event)
  btn(381,bottom,180,30,'Change at edit cursor',clicked,function()
    local _,m=reaper.TimeMap2_timeToBeats(0,reaper.GetCursorPosition())
    add_song_event((m or 0)+1,active+1)
  end)
  btn(569,bottom,165,30,'Open scene envelope',clicked,function()
    local env=scene_envelope(true)
    if env then
      reaper.SetEnvelopeInfo_Value(env,'B_VISIBLE',1)
      reaper.UpdateArrange()
      say('FX scene-select envelope is visible in the arrangement.')
    end
  end)
  btn(742,bottom,187,30,'Duplicate active...',clicked,duplicate_scene)
  ui_font(16)
  textat(24,463,'SONG EVENTS (REAPER FX ENVELOPE)',.88,.94,1)
  ui_font(12)
  textat(24,488,'Square transitions at project bars, following REAPER tempo/time-signature changes.',.6,.74,.84)
  local events=song_events()
  table.sort(events,function(a,b)return a.time<b.time end)
  local rows=math.max(1,math.floor((UI_H-565)/37))
  local maxpage=math.max(0,math.ceil(#events/rows)-1)
  scene_event_page=math.min(scene_event_page,maxpage)
  btn(24,516,90,27,'Prev',clicked,function()scene_event_page=math.max(0,scene_event_page-1)end)
  btn(120,516,90,27,'Next',clicked,function()scene_event_page=math.min(maxpage,scene_event_page+1)end)
  textat(230,523,('%d changes  |  page %d/%d'):format(#events,scene_event_page+1,maxpage+1),.63,.80,.89)
  for row=1,rows do
    local entry=events[scene_event_page*rows+row]
    if entry then
      local yy=552+(row-1)*37
      rect(24,yy,math.min(900,UI_W-45),33,.11,.16,.21)
      textat(37,yy+10,('Bar %d   •   %s'):format(entry.bar,scene_name(entry.scene)),.82,.93,.97)
      btn(math.min(730,UI_W-160),yy+2,110,28,'Remove',clicked,function()delete_song_event(entry.index)end)
    end
  end
  textat(24,UI_H-83,'MIDI: Channel 16, notes 36-51 => scenes 1-16; CC20 => scene index (0-127). MIDI passes through.',.55,.74,.84)
end

-- Precision curve editor. This is an alternate editor for the same 64-point
-- curve used by the DSP; no resampling or approximation is introduced.
local function edit_precision_value()
  if hub<0 then return end
  local p=CURVE_BASE+precision_selected
  local ok,v=reaper.GetUserInputs('Curve point '..(precision_selected+1),1,'Value [0..1]:',('%.5f'):format(param_value(p)))
  local n=tonumber(v)
  if ok and n then set_param(p,clamp(n,0,1),'edit exact curve point') end
end
local function draw_precision_curve(clicked,down)
  ui_font(20)
  textat(24,139,'PRECISION CURVE EDITOR',.9,.97,1)
  ui_font(12)
  textat(24,166,'Click a node to select; drag vertically. Zoom changes horizontal point spacing. Exact entry and fine nudges below.',.56,.75,.85)
  local zoom_options={8,16,32,64}
  for i,n in ipairs(zoom_options) do
    btn(24+(i-1)*94,184,87,29,n..' points',clicked,function()
      precision_zoom=n;precision_page=math.min(precision_page,64/n-1)
    end,precision_zoom==n)
  end
  btn(418,184,92,29,'< Prev',clicked,function()precision_page=math.max(0,precision_page-1)end)
  btn(517,184,92,29,'Next >',clicked,function()precision_page=math.min(64/precision_zoom-1,precision_page+1)end)
  local first=precision_page*precision_zoom
  textat(630,193,('Points %d–%d / 64'):format(first+1,first+precision_zoom),.76,.87,.95)
  local x,y,w=32,228,math.max(330,UI_W-66)
  local h=math.max(225,math.min(390,UI_H-375))
  rect(x,y,w,h,.075,.125,.17)
  colors(.22,.31,.39)
  for i=0,4 do
    local yy=y+i*h/4
    gfx.line(x,yy,x+w,yy)
    textat(x+5,yy+2,('%.2f'):format(1-i/4),.40,.56,.65)
  end
  local dx=w/math.max(1,precision_zoom-1)
  local px,py
  for i=0,precision_zoom-1 do
    local idx=first+i
    local xx=x+dx*i
    local value=param_value(CURVE_BASE+idx)
    local yy=y+(1-value)*h
    colors(.25,.40,.48);gfx.line(xx,y,xx,y+h)
    if px then colors(.35,.83,.81);gfx.line(px,py,xx,yy,2) end
    px,py=xx,yy
  end
  for i=0,precision_zoom-1 do
    local idx=first+i
    local xx=x+dx*i
    local yy=y+(1-param_value(CURVE_BASE+idx))*h
    if idx==precision_selected then colors(.98,.76,.34) else colors(.43,.88,.84) end
    gfx.circle(xx,yy,idx==precision_selected and 7 or 4,1)
  end
  if hub>=0 and clicked and hit(x,y,w,h) then
    precision_selected=clamp(first+math.floor((UI_MX-x)/dx+.5),first,first+precision_zoom-1)
    precision_drag=true
    reaper.Undo_BeginBlock()
  end
  if down and precision_drag and hub>=0 then
    local value=clamp(1-(UI_MY-y)/h,0,1)
    reaper.TrackFX_SetParamNormalized(track,hub,CURVE_BASE+precision_selected,value)
  end
  if right_clicked and hit(x,y,w,h) then
    precision_selected=clamp(first+math.floor((UI_MX-x)/dx+.5),first,first+precision_zoom-1)
    edit_precision_value()
  end
  local sy=y+h+23
  ui_font(16)
  textat(24,sy,('POINT %02d   VALUE %.5f'):format(precision_selected+1,param_value(CURVE_BASE+precision_selected)),.88,.94,1)
  btn(24,sy+32,135,30,'Exact value...',clicked,edit_precision_value)
  btn(168,sy+32,111,30,'- 0.010',clicked,function()
    local p=CURVE_BASE+precision_selected;set_param(p,clamp(param_value(p)-.01,0,1),'nudge curve down')
  end)
  btn(285,sy+32,111,30,'+ 0.010',clicked,function()
    local p=CURVE_BASE+precision_selected;set_param(p,clamp(param_value(p)+.01,0,1),'nudge curve up')
  end)
  btn(403,sy+32,111,30,'- 0.001',clicked,function()
    local p=CURVE_BASE+precision_selected;set_param(p,clamp(param_value(p)-.001,0,1),'fine nudge down')
  end)
  btn(521,sy+32,111,30,'+ 0.001',clicked,function()
    local p=CURVE_BASE+precision_selected;set_param(p,clamp(param_value(p)+.001,0,1),'fine nudge up')
  end)
  btn(645,sy+32,153,30,'Curve / Steps',clicked,function() tab=5 end)
  ui_font(12)
  textat(24,sy+80,'Changes are written directly to the active scene and persist with the REAPER project.',.55,.76,.85)
end

local function draw_header(clicked, overlay)
  if overlay then rect(0,0,UI_W,119,.055,.075,.101)
  else rect(0,0,UI_W,UI_H,.055,.075,.101) end
  ui_font(22)
  textat(18,12,'MODHUB    /    CONTROL CENTER',.93,.97,1)
  ui_font(12)
  -- Track name in the space left of the header buttons; hub status as a pill at top right.
  local track_line='Track: '..tr_name(track)
  while #track_line>10 and gfx.measurestr(track_line)>340 do track_line=track_line:sub(1,-5)..'...' end
  textat(20,44,track_line,.55,.74,.83)
  local status=hub<0 and 'No hub on selected track' or ('Hub in FX slot '..(hub+1)..',  '..NUM_LANES..' lanes')
  local sw=gfx.measurestr(status)+34
  gfx_set_theme(.145,.169,.212); ui_fill_round(UI_W-19-sw,10,sw,22,11)
  if hub<0 then gfx_set_theme(.91,.74,.41) else gfx_set_theme(.384,.902,.812) end
  gfx.circle(UI_W-19-sw+13,21,3.5,1,1)
  gfx_set_theme(.80,.83,.88); gfx.x,gfx.y=UI_W-19-sw+23,13; gfx.drawstr(status)
  btn(375,37,90,27,'Track...',clicked,select_track)
  btn(474,37,90,27,'Add Hub',clicked,function() ensure_hub() end)
  btn(573,37,117,27,'Open JSFX',clicked,function()
    if ensure_hub() then reaper.TrackFX_Show(track,hub,3) end
  end)
  btn(699,37,78,27,'Refresh',clicked,function() need_scan=true end)
  btn(UI_W-344,37,116,27,'Scenes',clicked,function()tab=11 end,tab==11)
  btn(UI_W-220,37,100,27,'FX Switch',clicked,function()tab=9;need_scan=true end,tab==9)
  btn(UI_W-112,37,93,27,'Gate Grid',clicked,function() tab=8 end,tab==8)
  gfx_set_theme(.110,.125,.161); ui_fill_round(13,74,math.min(UI_W-13,1247)-13,42,9)
  btn(19,78,138,34,'LFOs',clicked,function() tab=1 end,tab==1,'tab')
  btn(166,78,215,34,'XY / Random / Follower',clicked,function() tab=2 end,tab==2,'tab')
  btn(390,78,154,34,'Routing matrix',clicked,function() tab=3 end,tab==3,'tab')
  btn(553,78,185,34,'Patchbay / Targets',clicked,function() tab=4; need_scan=true end,tab==4,'tab')
  btn(747,78,157,34,'Curve / Steps',clicked,function() tab=5 end,tab==5,'tab')
  btn(913,78,172,34,'Mod -> Mod',clicked,function() tab=6 end,tab==6,'tab')
  btn(1094,78,147,34,'Mod Matrix',clicked,function() tab=7 end,tab==7,'tab')
  -- At docked widths, the regular seven-tab strip overflows. A compact
  -- fallback menu keeps EVERY editor (including Flow) reachable.
  if UI_W<1245 then
    btn(UI_W-113,78,96,34,'Tabs...',clicked,function()
      local opts={
        {name='LFOs',value=1},{name='XY / Random / Follower',value=2},
        {name='Routing matrix',value=3},{name='Patchbay / Targets',value=4},
        {name='Curve / Steps',value=5},{name='Mod -> Mod (legacy)',value=6},
        {name='Mod Matrix: rows',value=7},{name='Mod Matrix: signal flow',value=8},
        {name='Gate Grid',value=9},{name='Mod Matrix: nodes',value=10},
        {name='FX Switch',value=11},{name='FX Grid',value=12},
        {name='Scenes / Song timeline',value=13},{name='Precision curve',value=14}
      }
      local nexttab=choose_number(opts,'ModHub editor')
      if nexttab then
        tab=({[8]=7,[9]=8,[10]=7,[11]=9,[12]=10,[13]=11,[14]=12})[nexttab] or nexttab
        if nexttab==8 then matrix_view='flow';flow_selected_slot=matrix_page*6+1
        elseif nexttab==10 then matrix_view='nodes';node_page=matrix_page
        elseif nexttab==7 then matrix_view='rows' end
      end
    end)
  end
end

local function draw_lfos(clicked,down)
  ui_font(12)
  local gap=15
  local w=math.floor((UI_W-54)/2)
  local cardh=235
  local available=UI_H-180
  local step=math.max(221,math.floor(available/2))
  for i=0,3 do
    local x=18+(i%2)*(w+gap)
    local y=122+math.floor(i/2)*step
    if y+cardh < UI_H-41 then
      rect(x,y,w,cardh,.106,.144,.194)
      ui_font(17)
      textat(x+13,y+10,'LFO '..(i+1),.92,.97,1)
      ui_font(12)
      local p=i*5
      local sh=math.floor(param_value(p+3)+.5)
      local sync=param_value(p+1)>0.5
      btn(x+w-275,y+8,132,27,shapes[sh+1] or 'Shape',clicked,function() shape_selector(p+3) end)
      btn(x+w-136,y+8,122,27,sync and 'Tempo sync' or 'Free Hz',clicked,function()
        set_param(p+1,sync and 0 or 1,'toggle tempo sync')
      end,sync)
      rect(x+14,y+48,w-28,61,.075,.108,.15)
      colors(.18,.26,.36);gfx.line(x+23,y+79,x+w-24,y+79)
      colors(.35,.82,.86)
      local ox,oy=nil,nil
      for k=0,160 do
        local xx=x+24+(w-48)*k/160
        local yy=y+79-25*(waveform(k/160,sh)-.5)*2
        if ox then gfx.line(ox,oy,xx,yy,1) end
        ox,oy=xx,yy
      end
      local valueNames={'Rate','Period','Phase'}
      local indices={p,p+2,p+4}
      local fmts={'%.2f Hz','%.2f beats','%.0f deg'}
      for n=1,3 do
        local yy=y+124+(n-1)*32
        local pp=indices[n]
        textat(x+15,yy,valueNames[n],.61,.73,.82)
        edit_bar(x+91,yy,w-184,17,pp,clicked,down)
        textat(x+w-84,yy,string.format(fmts[n],param_value(pp)),.81,.9,.97)
      end
      textat(x+14,y+220,sync and 'Clocked to REAPER beat position' or 'Free-running oscillator',.48,.64,.74)
    else
      ui_font(13)
      textat(20,UI_H-85,'Increase window height to see the lower LFO panels.',.78,.64,.56)
      break
    end
  end
end

local function draw_extra(clicked,down)
  ui_font(16)
  textat(22,133,'XY CONTROLLER',.91,.96,.99)
  local pad=math.min(360,math.max(175,UI_H-250),math.max(200,UI_W*.36))
  local x,y=23,166
  rect(x,y,pad,pad,.095,.136,.18)
  colors(.20,.29,.37)
  for i=1,3 do
    local d=pad*i/4
    gfx.line(x+d,y,x+d,y+pad)
    gfx.line(x,y+d,x+pad,y+d)
  end
  local xv=param_norm(20)
  local yv=param_norm(21)
  colors(.30,.82,.83);gfx.circle(x+xv*pad,y+(1-yv)*pad,9,1,1)
  if clicked and hit(x,y,pad,pad) and hub>=0 then
    reaper.Undo_BeginBlock()
    drag_param=20
  end
  if drag_param==20 and down and hub>=0 then
    reaper.TrackFX_SetParamNormalized(track,hub,20,math.max(0,math.min(1,(UI_MX-x)/pad)))
    reaper.TrackFX_SetParamNormalized(track,hub,21,math.max(0,math.min(1,1-(UI_MY-y)/pad)))
  end
  ui_font(13)
  textat(x,y+pad+14,string.format('X: %.3f     Y: %.3f',xv,yv),.71,.85,.94)
  textat(x,y+pad+36,'Drag the pad to control the X and Y sources.',.48,.65,.75)

  local rx=x+pad+31
  local rw=math.max(360,UI_W-rx-23)
  rect(rx,166,rw,182,.105,.145,.19)
  ui_font(16)
  textat(rx+16,178,'STEPPED RANDOM',.9,.96,1)
  ui_font(12)
  local sync=param_value(23)>0.5
  btn(rx+rw-133,175,115,29,sync and 'Tempo sync' or 'Free Hz',clicked,function()
    set_param(23,sync and 0 or 1,'toggle random sync')
  end,sync)
  textat(rx+16,232,'Rate Hz',.65,.77,.85)
  edit_bar(rx+116,231,math.max(100,rw-258),18,22,clicked,down)
  textat(rx+rw-120,232,string.format('%.2f Hz',param_value(22)))
  textat(rx+16,282,'Period',.65,.77,.85)
  edit_bar(rx+116,281,math.max(100,rw-258),18,24,clicked,down)
  textat(rx+rw-120,282,string.format('%.2f beats',param_value(24)))
  textat(rx+16,317,'Enable tempo sync for repeating beat-aligned steps.',.5,.68,.78)

  rect(rx,366,rw,190,.105,.145,.19)
  ui_font(16)
  textat(rx+16,380,'ENVELOPE FOLLOWER',.9,.96,1)
  ui_font(12)
  for n,v in ipairs({{25,'Attack','%.0f ms'},{26,'Release','%.0f ms'},{27,'Gain','%.2f x'}}) do
    local yy=425+(n-1)*41
    textat(rx+16,yy,v[2],.65,.77,.85)
    edit_bar(rx+116,yy,math.max(100,rw-258),18,v[1],clicked,down)
    textat(rx+rw-120,yy,string.format(v[3],param_value(v[1])))
  end
  textat(rx+16,542,'Measures audio before the effects following ModHub.',.5,.68,.78)
end

local function draw_routing(clicked,down)
  ui_font(12)
  local xs={20,78,208,334,463,579,686,787,943}
  local heads={'LANE','SOURCE A','AMOUNT A','SOURCE B','AMOUNT B','BIAS','SPAN','OUTPUT','ASSIGN / UNLINK'}
  for i=1,#heads do textat(xs[i],131,heads[i],.53,.68,.79) end
  local visible=math.max(1,math.min(8,math.floor((UI_H-227)/60)))
  row_scroll=math.max(0,math.min(8-visible,row_scroll))
  if visible<8 then
    btn(19,UI_H-83,82,26,'Up',clicked,function() row_scroll=math.max(0,row_scroll-1) end)
    btn(108,UI_H-83,82,26,'Down',clicked,function() row_scroll=math.min(8-visible,row_scroll+1) end)
    textat(205,UI_H-77,string.format('Showing lanes %d-%d of 8  (scroll wheel also works)',row_scroll+1,row_scroll+visible),.56,.72,.82)
  end
  for i=1,visible do
    local lane=i+row_scroll
    local yy=153+(i-1)*60
    rect(18,yy,math.max(1215,UI_W-37),56,(lane%2==0) and .105 or .13,.15,.19)
    local base=LANE_BASE+(lane-1)*6
    local srcA=math.floor(param_value(base)+.5)
    local srcB=math.floor(param_value(base+2)+.5)
    btn(23,yy+4,48,27,string.format('%02d',lane),clicked,function()
      selected_lane=lane;selected_target=1;dest_scroll=0;tab=4
    end)
    btn(78,yy+4,118,27,SOURCE_NAMES[srcA+1] or '?',clicked,function() src_selector(base) end)
    -- Values centred under their sliders; the destination summary sits under the
    -- Touched / Browse / Unlink buttons it belongs to, clear of the value line.
    local function under(x,w,label)
      gfx_set_theme(.647,.686,.749)
      gfx.x,gfx.y=x+(w-gfx.measurestr(label))/2,yy+33; gfx.drawstr(label)
    end
    edit_bar(208,yy+8,102,20,base+1,clicked,down)
    under(208,102,string.format('%+.2f',param_value(base+1)))
    btn(334,yy+4,117,27,SOURCE_NAMES[srcB+1] or '?',clicked,function() src_selector(base+2) end)
    edit_bar(463,yy+8,96,20,base+3,clicked,down)
    under(463,96,string.format('%+.2f',param_value(base+3)))
    edit_bar(579,yy+8,82,20,base+4,clicked,down)
    under(579,82,string.format('%.2f',param_value(base+4)))
    edit_bar(686,yy+8,77,20,base+5,clicked,down)
    under(686,77,string.format('%.2f',param_value(base+5)))
    local out=param_norm(OUTPUT_BASE+lane-1)
    gfx_set_theme(.075,.086,.110); ui_fill_round(787,yy+15,130,6,3)
    if out>0 then gfx_set_theme(.384,.902,.812); ui_fill_round(787,yy+15,math.max(6,130*out),6,3) end
    under(787,130,string.format('%.3f',out))
    btn(942,yy+4,82,27,'Touched',clicked,function()
      local fx,p=touched()
      if fx then assign(lane,fx,p) end
    end)
    btn(1032,yy+4,81,27,'Browse',clicked,function() browse(lane) end)
    btn(1121,yy+4,81,27,'Unlink',clicked,function() unassign_lane(lane) end)
    local targets=links[lane] or {}
    local detail
    if #targets==0 then
      detail='No destinations'; gfx_set_theme(.467,.518,.588)
    else
      detail=targets[1].name..(#targets>1 and ('  +'..(#targets-1)..' more') or '')
      gfx_set_theme(.871,.890,.922)
    end
    local maxw=math.max(1215,UI_W-37)+18-942-12
    while #detail>4 and gfx.measurestr(detail)>maxw do detail=detail:sub(1,-5)..'...' end
    gfx.x,gfx.y=944,yy+36; gfx.drawstr(detail)
  end
end

-- Graphical patchbay / per-destination normalized range editor.
-- Each destination gets its own start/end mapping, without consuming a lane.
local function endpoint_bar(x,y,w,h,fx,p,which,clicked,down)
  local startv,endv=target_range(fx,p)
  local v=(which=='start') and startv or endv
  rect(x,y,w,h,.082,.13,.18)
  rect(x+2,y+2,(w-4)*v,h-4,which=='start' and .30 or .64,
       which=='start' and .77 or .55,which=='start' and .82 or .88)
  if clicked and hit(x,y,w,h) then
    reaper.Undo_BeginBlock()
    drag_endpoint={fx=fx,p=p,which=which,x=x,w=w}
  end
  if down and drag_endpoint and drag_endpoint.fx==fx and
     drag_endpoint.p==p and drag_endpoint.which==which then
    local nv=clamp((UI_MX-x)/w,0,1)
    if math.abs(nv-v)>.001 then
      local ok
      if which=='start' then ok=raw_target_range(fx,p,nv,endv)
      else ok=raw_target_range(fx,p,startv,nv) end
      if not ok then say('Could not update destination range.') end
    end
  end
end

local function source_color(idx)
  local palette={{.47,.54,.61},{.26,.78,.76},{.40,.65,.91},
    {.69,.57,.91},{.92,.66,.40},{.47,.78,.56},
    {.84,.53,.76},{.82,.67,.39},{.58,.72,.88}}
  local c=palette[idx+1] or palette[1]
  return c[1],c[2],c[3]
end

local function draw_patchbay(clicked,down)
  local left=20
  local top=137
  local sidebar=222
  local right=left+sidebar+16
  local rw=UI_W-right-22
  ui_font(12)
  if rw<720 or UI_H<740 then
    textat(22,143,'Enlarge the manager window to at least 1000 x 740 for the Patchbay.',.91,.71,.58)
    return
  end

  -- One heading style for every panel on this tab; resets the body font afterwards.
  local function heading(x,y,label) ui_font(15); textat(x,y,label,.90,.95,.99); ui_font(12) end
  rect(left,top,sidebar,UI_H-top-50,.095,.13,.175)
  heading(left+13,top+12,'OUTPUT LANES')
  ui_font(11)
  textat(left+13,top+39,'Select a lane to edit its targets',.48,.64,.74)
  local pitch=math.min(66,math.max(44,math.floor((UI_H-top-125)/8)))
  for lane=1,8 do
    local y=top+70+(lane-1)*pitch
    local base=LANE_BASE+(lane-1)*6
    local a=math.floor(param_value(base)+.5)
    local b=math.floor(param_value(base+2)+.5)
    local active=selected_lane==lane
    rect(left+7,y,sidebar-14,pitch-5,active and .16 or .12,
      active and .34 or .19,active and .40 or .245)
    if clicked and hit(left+7,y,sidebar-14,pitch-5) then
      selected_lane=lane;selected_target=1;dest_scroll=0;need_scan=true
    end
    textat(left+16,y+7,string.format('LANE %02d',lane),.88,.95,1)
    local count=#(links[lane] or {})
    textat(left+143,y+7,tostring(count)..' dest.',.59,.79,.82)
    textat(left+16,y+26,(SOURCE_NAMES[a+1] or '?')..' + '..(SOURCE_NAMES[b+1] or '?'),.53,.70,.80)
    local meter=param_norm(OUTPUT_BASE+lane-1)
    rect(left+16,y+pitch-12,sidebar-34,4,.17,.27,.34)
    rect(left+16,y+pitch-12,(sidebar-34)*meter,4,.31,.79,.73)
  end

  local headh=130
  rect(right,top,rw,headh,.105,.145,.19)
  local base=LANE_BASE+(selected_lane-1)*6
  local source_a=math.floor(param_value(base)+.5)
  local source_b=math.floor(param_value(base+2)+.5)
  heading(right+16,top+12,string.format('LANE %02d   /   SIGNAL PATH',selected_lane))
  btn(right+rw-152,top+8,138,27,'Edit mix',clicked,function()
    tab=3
    local vis=math.max(1,math.min(8,math.floor((UI_H-227)/60)))
    row_scroll=clamp(selected_lane-math.ceil(vis/2),0,8-vis)
  end)
  -- Signal path: source chips (colour dot, name, menu chevron), curved wires carrying
  -- their amount, a MIX node with ports, and the output card, all centred on one line.
  local src_w=math.max(125,math.floor(math.min(200,(rw-390)/2)))
  local sx,sy=right+17,top+50
  local mid=sy+35
  local cx=right+math.floor(rw*.55)
  local ox=right+rw-155
  local function source_card(y,letter,src,param)
    local r,g,b=source_color(src)
    local over=hit(sx,y,src_w,31)
    if over then gfx_set_theme(.188,.220,.275) else gfx_set_theme(.145,.169,.212) end
    ui_fill_round(sx,y,src_w,31,6)
    gfx_set_theme(r,g,b); gfx.circle(sx+15,y+15,4,1,1)
    gfx_set_theme(.467,.518,.588); gfx.x,gfx.y=sx+27,y+8; gfx.drawstr(letter)
    if src==0 then gfx_set_theme(.647,.686,.749) else gfx_set_theme(.871,.890,.922) end
    gfx.x,gfx.y=sx+43,y+8; gfx.drawstr(SOURCE_NAMES[src+1] or '?')
    gfx_set_theme(.647,.686,.749)
    gfx.line(sx+src_w-19,y+13,sx+src_w-15,y+17,1); gfx.line(sx+src_w-15,y+17,sx+src_w-11,y+13,1)
    if clicked and over then src_selector(param) end
    if src==0 then return .30,.34,.40 end
    return r,g,b
  end
  local function wire(x1,y1,x2,y2,amount,r,g,b)
    gfx_set_theme(r,g,b)
    local px_,py_=x1,y1
    for i=1,24 do
      local t=i/24
      local nx,ny=x1+(x2-x1)*t,y1+(y2-y1)*t*t*(3-2*t)
      gfx.line(px_,py_,nx,ny,1); px_,py_=nx,ny
    end
    -- Amount badge a third of the way along, where the two wires are furthest apart.
    local label=string.format('%+.2f',amount)
    local tw=gfx.measurestr(label)
    local bx,by=x1+(x2-x1)*.3-tw/2-7, y1+(y2-y1)*.216-9
    gfx_set_theme(.110,.125,.161); ui_fill_round(bx,by,tw+14,18,9)
    gfx_set_theme(r,g,b); gfx.roundrect(bx,by,tw+14,18,9,1)
    gfx_set_theme(.871,.890,.922); gfx.x,gfx.y=bx+7,by+2; gfx.drawstr(label)
  end
  local ar,ag,ab=source_card(sy,'A',source_a,base)
  local br,bg,bb=source_card(sy+39,'B',source_b,base+2)
  local mx,mw,mh=cx-36,72,36
  wire(sx+src_w,sy+15,mx,mid-7,param_value(base+1),ar,ag,ab)
  wire(sx+src_w,sy+54,mx,mid+7,param_value(base+3),br,bg,bb)
  gfx_set_theme(.384,.902,.812); gfx.line(mx+mw,mid,ox,mid,1)
  gfx_set_theme(.145,.169,.212); ui_fill_round(mx,mid-mh/2,mw,mh,8)
  gfx_set_theme(.282,.322,.380); gfx.roundrect(mx,mid-mh/2,mw,mh,8,1)
  gfx_set_theme(.871,.890,.922)
  local tw=gfx.measurestr('MIX'); gfx.x,gfx.y=mx+(mw-tw)/2,mid-8; gfx.drawstr('MIX')
  gfx_set_theme(ar,ag,ab); gfx.circle(mx,mid-7,3,1,1)
  gfx_set_theme(br,bg,bb); gfx.circle(mx,mid+7,3,1,1)
  gfx_set_theme(.384,.902,.812); gfx.circle(mx+mw,mid,3,1,1); gfx.circle(ox,mid,3,1,1)
  local output=param_norm(OUTPUT_BASE+selected_lane-1)
  gfx_set_theme(.145,.169,.212); ui_fill_round(ox,mid-25,140,50,8)
  gfx_set_theme(.467,.518,.588); gfx.x,gfx.y=ox+12,mid-19; gfx.drawstr('OUTPUT')
  local value=string.format('%.3f',output); tw=gfx.measurestr(value)
  gfx_set_theme(.871,.890,.922); gfx.x,gfx.y=ox+128-tw,mid-19; gfx.drawstr(value)
  gfx_set_theme(.110,.125,.161); ui_fill_round(ox+12,mid+8,116,6,3)
  if output>0 then gfx_set_theme(.384,.902,.812); ui_fill_round(ox+12,mid+8,math.max(6,116*output),6,3) end

  local list_y=top+144
  local bottom=UI_H-50
  local list_h=math.max(126,math.min(252,math.floor((bottom-list_y)*.53)))
  rect(right,list_y,rw,list_h,.102,.143,.186)
  heading(right+16,list_y+10,'DESTINATIONS  ('..#(links[selected_lane] or {})..')')
  btn(right+rw-296,list_y+6,91,26,'Touched',clicked,function()
    local fx,p=touched()
    if fx then assign(selected_lane,fx,p);rescan();selected_target=#(links[selected_lane] or {}) end
  end)
  btn(right+rw-197,list_y+6,86,26,'Browse',clicked,function()
    browse(selected_lane);rescan();selected_target=#(links[selected_lane] or {})
  end)
  btn(right+rw-102,list_y+6,90,26,'Refresh',clicked,function() rescan() end)

  local targets=links[selected_lane] or {}
  local list_row_h=40
  local visible=math.max(1,math.floor((list_h-50)/list_row_h))
  dest_scroll=clamp(dest_scroll,0,math.max(0,#targets-visible))
  if #targets>visible then
    btn(right+rw-143,list_y+list_h-32,60,24,'Prev',clicked,function()dest_scroll=math.max(0,dest_scroll-1)end)
    btn(right+rw-76,list_y+list_h-32,60,24,'Next',clicked,function()dest_scroll=math.min(#targets-visible,dest_scroll+1)end)
  end
  if #targets==0 then
    textat(right+18,list_y+61,'No destinations yet. Choose Touched or Browse to assign one.',.55,.73,.81)
  end
  for n=1,math.min(visible,#targets-dest_scroll) do
    local idx=n+dest_scroll
    local t=targets[idx]
    local y=list_y+40+(n-1)*list_row_h
    local active=(selected_target==idx)
    rect(right+11,y,rw-22,list_row_h-3,active and .16 or .12,
       active and .32 or .19,active and .37 or .25)
    if clicked and hit(right+11,y,rw-22,list_row_h-3) then selected_target=idx end
    textat(right+20,y+6,string.format('%02d',idx),.57,.74,.80)
    local title=t.name
    local maxchars=math.max(20,math.floor((rw-310)/7))
    if #title>maxchars then title=title:sub(1,maxchars-3)..'...' end
    textat(right+55,y+6,title,.82,.91,.98)
    local a,b=target_range(t.fx,t.p)
    textat(right+55,y+22,('%d%%  >  %d%%'):format(math.floor(a*100+.5),math.floor(b*100+.5)),.52,.73,.79)
    btn(right+rw-195,y+5,81,26,'Open FX',clicked,function()open_destination(t)end)
    btn(right+rw-104,y+5,88,26,'Unlink',clicked,function()
      unlink(t.fx,t.p);rescan()
    end)
  end

  local inspect_y=list_y+list_h+12
  local inspect_h=math.max(80,bottom-inspect_y)
  rect(right,inspect_y,rw,inspect_h,.105,.145,.19)
  heading(right+16,inspect_y+12,'DESTINATION RANGE')
  local t=selected_destination()
  if not t then
    textat(right+15,inspect_y+54,'Select a destination above to edit its range.',.56,.73,.82)
    return
  end
  textat(right+15,inspect_y+40,t.name:sub(1,125),.74,.88,.93)
  local a,b=target_range(t.fx,t.p)
  local bar_x=right+95
  local bar_w=math.max(160,math.min(350,rw-450))
  if inspect_h>=171 then
    textat(right+16,inspect_y+82,'START',.58,.74,.84)
    endpoint_bar(bar_x,inspect_y+79,bar_w,19,t.fx,t.p,'start',clicked,down)
    textat(bar_x+bar_w+13,inspect_y+81,('%5.1f%%'):format(a*100),.75,.87,.97)
    textat(right+16,inspect_y+114,'END',.58,.74,.84)
    endpoint_bar(bar_x,inspect_y+111,bar_w,19,t.fx,t.p,'end',clicked,down)
    textat(bar_x+bar_w+13,inspect_y+113,('%5.1f%%'):format(b*100),.75,.87,.97)
    -- Band shows the segment of the destination's normalized 0..1 range.
    rect(bar_x,inspect_y+143,bar_w,9,.16,.25,.32)
    local low=math.min(a,b);local high=math.max(a,b)
    rect(bar_x+bar_w*low,inspect_y+143,bar_w*(high-low),9,.31,.78,.77)
    textat(right+16,inspect_y+140,'RANGE',.52,.68,.78)
    textat(bar_x+bar_w+13,inspect_y+138,b<a and 'Inverted' or 'Normal',.67,.81,.86)
  end
  btn(right+rw-187,inspect_y+72,172,28,'Full 0% to 100%',clicked,function()
    set_target_range(t.fx,t.p,0,1,'set full destination range')
  end)
  btn(right+rw-187,inspect_y+107,172,28,'Reverse range',clicked,function()
    set_target_range(t.fx,t.p,b,a,'invert destination range')
  end)
  btn(right+rw-187,inspect_y+142,172,28,'Center 25% - 75%',clicked,function()
    set_target_range(t.fx,t.p,.25,.75,'set center destination range')
  end)
  if inspect_h>=203 then
    textat(right+16,inspect_y+179,'Ranges are normalized FX parameter values (not Hz, dB or ms).',.48,.66,.76)
    textat(right+16,inspect_y+195,'Drag START or END. Reversed endpoints invert the modulation.',.48,.66,.76)
  end
end

-- Show menus in chunks so even FX exposing hundreds of parameters are navigable.
choose_number=function(items,title)
  if #items==0 then say('Nothing available for '..title) return nil end
  local page,per_page=1,24
  while true do
    local first=(page-1)*per_page+1
    local last=math.min(#items,first+per_page-1)
    local parts,map={},{}
    for i=first,last do
      parts[#parts+1]=clean(items[i].name)
      map[#map+1]={kind='item',value=items[i].value}
    end
    if first>1 then parts[#parts+1]='Previous page';map[#map+1]={kind='prev'} end
    if last<#items then parts[#parts+1]='Next page';map[#map+1]={kind='next'} end
    local choice=gfx.showmenu(table.concat(parts,'|'))
    local m=map[choice]
    if not m then return nil end
    if m.kind=='item' then return m.value end
    page=math.max(1,page+(m.kind=='next' and 1 or -1))
  end
end

local function draw(clicked,down)
  draw_header(clicked)
  if tab==1 then draw_lfos(clicked,down)
  elseif tab==2 then draw_extra(clicked,down)
  elseif tab==3 then draw_routing(clicked,down)
  elseif tab==4 then draw_patchbay(clicked,down)
  elseif tab==5 then draw_curve_steps(clicked,down)
  elseif tab==6 then draw_mod_mod(clicked,down)
  elseif tab==8 then draw_gate_grid(clicked,down)
  elseif tab==9 then draw_fx_switch(clicked,down)
  elseif tab==10 then draw_fx_grid(clicked,down)
  elseif tab==11 then draw_scenes(clicked,down)
  elseif tab==12 then draw_precision_curve(clicked,down)
  elseif matrix_view=='nodes' then draw_nodes(clicked,down)
  elseif matrix_view=='flow' then draw_flow_matrix(clicked,down)
  else draw_general_matrix(clicked,down) end
  if tab==5 and source_scroll>0 then draw_header(false,true) end
  rect(0,UI_H-44,UI_W,44,.075,.115,.15)
  ui_font(12)
  local hint=tab==3 and 'Select a lane number for its Patchbay. Drag bars to edit mixing; right-click for exact values.'
             or tab==4 and 'Click the A/B source cards to change sources; Edit mix changes amounts. Destination ranges save with the project.'
             or tab==5 and 'Draw with the left mouse button. Drag sweeps skipped cells. Right-click numeric bars for exact values.'
             or tab==6 and 'Legacy v0.5 depth routes remain intact. For generalized modulation, use Mod Matrix.'
             or tab==8 and 'Modulation gates: draw 32 cells per lane, independently of FX switching when separate FX grid is on.'
             or tab==9 and 'FX Switch connects wrapper bypass/wet parameters; patterns are in FX Grid (shared until enabled).'
             or tab==10 and 'FX Grid: 32-step patterns independent of modulation. Enable Separate mode before painting.'
             or tab==11 and 'Scene changes are stored in native REAPER automation. Use square shape (not linear) for discrete changes.'
             or tab==12 and 'Precision editor: zoom to 8/16/32/64 points, select a node, adjust with numeric entry or fine nudges.'
             or tab==7 and matrix_view=='nodes' and 'Drag bodies to reposition; drag circular ports to connect. Node positions are saved per track/project.'
             or tab==7 and matrix_view=='flow' and 'Live lane scopes show actual JSFX outputs. Source-to-route wiring is editable; route wires show topology, not audio-rate telemetry.'
             or tab==7 and 'Cross-modulate rates, phases, depths or lane amounts. Choose Signal Flow for visual route editing.'
             or 'Drag bars to edit; right-click a bar for exact values. Modulation continues when this manager is closed.'
  textat(18,UI_H-41,hint,.51,.67,.77)
  textat(18,UI_H-23,message:sub(1,170),.44,.83,.77)
end

local function finish_drag()
  if grid_paint then
    reaper.Undo_EndBlock(grid_paint.fx and 'ModHub: paint FX switch pattern' or 'ModHub: paint gate pattern',-1)
    grid_paint=nil
  end
  if precision_drag then
    reaper.Undo_EndBlock('ModHub: precision curve edit',-1)
    precision_drag=false
  end
  if paint_drag~=nil then
    reaper.Undo_EndBlock('ModHub: draw '..paint_drag.kind,-1)
    paint_drag=nil
  end
  if drag_endpoint~=nil then
    reaper.Undo_EndBlock('ModHub: edit destination modulation range',-1)
    drag_endpoint=nil
  end
  if drag_param~=nil then
    reaper.Undo_EndBlock('ModHub: edit parameter',-1)
    drag_param=nil
  end
end

-- ReaScript actions remain "running" until their deferred loop stops.
-- gfx.w does NOT signal window closure reliably; gfx.getchar() == -1 does.
-- Explicitly exit on close so the same Action can be run again normally.
local done=false
local _,_,section_id,command_id=reaper.get_action_context()
if type(section_id)=='number' and type(command_id)=='number' and command_id>0 then
  reaper.SetToggleCommandState(section_id,command_id,1)
  reaper.RefreshToolbar2(section_id,command_id)
end
reaper.atexit(function()
  if done then return end
  done=true
  finish_drag()
  if type(section_id)=='number' and type(command_id)=='number' and command_id>0 then
    reaper.SetToggleCommandState(section_id,command_id,0)
    reaper.RefreshToolbar2(section_id,command_id)
  end
  gfx.quit()
end)

local old_down=false
local old_right=false
local function loop()
  if gfx.getchar()<0 then return end  -- no defer => ReaScript terminates
  ui_frame()
  if track and not reaper.ValidatePtr2(0,track,'MediaTrack*') then
    track=reaper.GetSelectedTrack(0,0) or reaper.GetMasterTrack(0)
    need_scan=true
  end
  if need_scan or (reaper.time_precise()-last_scan>2) then rescan() end
  if tab==7 and matrix_view=='flow' then flow_snapshot() end
  if tab==4 and (gfx.mouse_wheel or 0)~=0 then
    local targets=links[selected_lane] or {}
    local vis=math.max(1,math.floor((math.max(126,math.min(252,math.floor((UI_H-50-(137+144))*.53)))-50)/40))
    dest_scroll=clamp(dest_scroll-(gfx.mouse_wheel>0 and 1 or -1),0,math.max(0,#targets-vis))
    gfx.mouse_wheel=0
  end
  if tab==5 and (gfx.mouse_wheel or 0)~=0 then
    source_scroll=clamp(source_scroll-(gfx.mouse_wheel>0 and 45 or -45),0,math.max(0,746-(UI_H-44)))
    gfx.mouse_wheel=0
  end
  if tab==3 and (gfx.mouse_wheel or 0)~=0 then
    local vis=math.max(1,math.min(8,math.floor((UI_H-227)/60)))
    row_scroll=math.max(0,math.min(8-vis,row_scroll-(gfx.mouse_wheel>0 and 1 or -1)))
    gfx.mouse_wheel=0
  end
  local down=(gfx.mouse_cap & 1)~=0
  mouse_released=old_down and not down
  local clicked=down and not old_down
  local right=(gfx.mouse_cap & 2)~=0
  right_clicked=right and not old_right
  draw(clicked,down)
  if not down then finish_drag() end
  old_down=down
  old_right=right
  gfx.update()
  reaper.defer(loop)
end

gfx.init(APP,win_w,win_h,0)
ui_frame()
rescan()
loop()
