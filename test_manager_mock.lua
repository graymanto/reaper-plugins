-- Mock REAPER integration tests: Lua 5.3+ or luatex --luaonly.
-- This verifies API calls and click workflows, NOT REAPER audio / plugin behavior.
local fx={
  {name='JS: ModHub Hub v1.2 (scenes + modulation + FX sequencer)',guid='{HUB}',params={},values={}},
  {name='VST3: ReaEQ',guid='{EQ}',params={},values={}}
}
local track={}
local saved={}
local deferred=nil
local clock=0
local touched_p=1
local openedFX=nil
local user_input=nil
local exitfn
local undo_begin=0
local undo_end=0
local track_master={}
reaper={}
function reaper.GetSelectedTrack() return track end
function reaper.GetTrack() return track end
function reaper.GetMasterTrack() return track_master end
function reaper.GetTrackName() return true,'Test track' end
function reaper.TrackFX_GetCount() return #fx end
function reaper.TrackFX_GetFXName(_,idx) return true,fx[idx+1].name end
function reaper.TrackFX_GetFXGUID(_,idx) return fx[idx+1].guid end
function reaper.TrackFX_GetNamedConfigParm(_,idx,key)
  if key=='original_name' then return true,fx[idx+1].name end
  local v=fx[idx+1].params[key]
  return v~=nil, v or ''
end
function reaper.TrackFX_SetNamedConfigParm(_,idx,key,v) fx[idx+1].params[key]=v return true end
function reaper.TrackFX_GetNumParams(_,idx) return idx==0 and 256 or 6 end
function reaper.TrackFX_GetParamFromIdent(_,idx,ident)
  if idx==0 then return -1 end
  return ident==':bypass' and 4 or ident==':wet' and 5 or -1
end
function reaper.TrackFX_GetEnabled(_,idx) return fx[idx+1].enabled~=false end
function reaper.TrackFX_SetEnabled(_,idx,v) fx[idx+1].enabled=v return true end
function reaper.TrackFX_GetParamName(_,idx,p)
  return true,((idx==0) and 'Hub' or 'EQ Param')..tostring(p)
end
function reaper.TrackFX_GetParamNormalized(_,idx,p)
  local v=fx[idx+1].values[p]
  if v~=nil then return v end
  return .5
end
function reaper.TrackFX_GetParam(_,idx,p)
  local v=fx[idx+1].values[p]
  if v~=nil then return v,0,1 end
  if idx==0 and p>=180 and p<=227 then return 0,0,1 end
  if idx==0 and p>=228 and p<=243 then return 65535,0,65535 end
  if idx==0 and p==244 then return 0,0,1 end
  if idx==0 and p==245 then return 3,0,5 end
  if idx==0 and p==246 then return 12,0,250 end
  if idx==0 and p==247 then return 0,0,31 end
  if idx==0 and (p==28 or p==40 or p==52 or p==64) then return 1,0,1 end
  if idx==0 and (p==30 or p==36 or p==42 or p==48) then return 0,0,1 end
  return .5,0,1
end
function reaper.TrackFX_SetParam(_,idx,p,v) fx[idx+1].values[p]=v return true end
function reaper.TrackFX_SetParamNormalized(_,idx,p,v) fx[idx+1].values[p]=v return true end
function reaper.GetTouchedOrFocusedFX() return true,0,-1,-1,1,touched_p end
function reaper.GetProjExtState(_,section,key) return saved[key] and 1 or 0,saved[key] or '' end
function reaper.SetProjExtState(_,section,key,value) saved[key]=value return 1 end
function reaper.time_precise() return clock end
function reaper.ValidatePtr2() return true end
function reaper.Undo_BeginBlock() undo_begin=undo_begin+1 end
function reaper.Undo_EndBlock() undo_end=undo_end+1 end
function reaper.defer(fn) deferred=fn end
function reaper.TrackFX_AddByName() error('Hub already exists') end
function reaper.TrackFX_Show(_,f) openedFX=f end
function reaper.CountTracks() return 1 end
function reaper.GetUserInputs() return user_input~=nil, user_input or '' end
function reaper.get_action_context() return true,'ModHub_Manager.lua',0,987,0,0,0 end
function reaper.SetToggleCommandState(_,_,state) reaper._toggle=state end
function reaper.RefreshToolbar2() end
function reaper.atexit(fn) exitfn=fn end

gfx={w=1260,h=790,mouse_x=0,mouse_y=0,mouse_cap=0}
function gfx.init() end
function gfx.set() end
function gfx.setfont() end
function gfx.rect() end
function gfx.drawstr() end
function gfx.update() end
function gfx.getchar() return gfx._closed and -1 or 0 end
function gfx.quit() gfx._closed=true end
function gfx.line() end
function gfx.circle() end
local menu_pick=0
function gfx.showmenu() local n=menu_pick;menu_pick=0;return n end

local script_dir=(debug.getinfo(1,'S').source:sub(2):match('^(.*[/\\])') or './')
local start,err=loadfile(script_dir..'ModHub_Manager.lua')
assert(start,err)
start()
assert(deferred,'deferred manager must start')
local function frame(x,y,cap)
  clock=clock+.04
  gfx.mouse_x=x or 0;gfx.mouse_y=y or 0;gfx.mouse_cap=cap or 0
  local d=deferred;assert(d,'manager stopped unexpectedly');d()
end
local function click(x,y)
  frame(x,y,0)
  frame(x,y,1)
  frame(x,y,0)
end
local function near(a,b) assert(math.abs(tonumber(a)-b)<0.02,tostring(a)..' expected '..b) end
-- Patchbay starts selected. Assign first destination via last touched.
click(982,298)
local d=fx[2].params
assert(d['param.1.plink.active']=='1')
assert(d['param.1.plink.effect']=='0')
assert(d['param.1.plink.param']=='76')
assert(saved['{EQ}:1']~=nil)
-- Source cards are interactive in Patchbay (selection 4 is LFO 3).
menu_pick=4
click(300,204)
near(fx[1].values[28],3)
-- Edit with preset and reverse: baseline .25, scale .5 -> baseline .75, scale -.5.
click(1130,692) -- centered 25..75
near(d['param.1.mod.baseline'],.25)
near(d['param.1.plink.scale'],.5)
click(1130,655) -- reverse
near(d['param.1.mod.baseline'],.75)
near(d['param.1.plink.scale'],-.5)
-- Drag START to 50%. END was 25%, so range goes 50% -> 25%.
frame(528,624,1)
frame(528,624,0)
near(d['param.1.mod.baseline'],.5)
near(d['param.1.plink.scale'],-.25)
-- Assign second target to same lane; its range is independent.
touched_p=2
click(982,298)
assert(d['param.2.plink.active']=='1')
assert(d['param.2.plink.param']=='76')
click(470,368) -- select second destination row
click(1130,692)
near(d['param.1.mod.baseline'],.5)
near(d['param.2.mod.baseline'],.25)
-- Open FX, then unlink second target while keeping the first.
click(1090,367)
assert(openedFX==1)
click(1180,367)
assert(d['param.2.plink.active']=='0')
assert(d['param.1.plink.active']=='1')
-- Switch to matrix, then to LFOs and edit a value with right click.
click(420,93)
click(62,169) -- lane 1 -> Patchbay
click(65,92) -- LFOs
user_input='0.8'
frame(300,252,2)
frame(300,252,0)
near(fx[1].values[0],.8)
-- Foreign preexisting link must be protected.
d['param.3.plink.active']='1'
d['param.3.plink.effect']='99'
d['param.3.plink.param']='3'
touched_p=3
click(420,93)
click(980,167) -- matrix lane 1 touched
assert(d['param.3.plink.effect']=='99')
-- Confirm full close, exit and restart cycles.
assert(undo_begin==undo_end,'every edit must close its Undo block')
local dfn=deferred
gfx._closed=true;deferred=nil;dfn()
assert(deferred==nil)
exitfn()
assert(reaper._toggle==0)
gfx._closed=false;gfx.mouse_cap=0;deferred=nil
start();assert(deferred~=nil and reaper._toggle==1)
frame(0,0,0)
gfx.w=960;gfx.h=570
frame(0,0,0) -- narrow width fallback must not error
local dfn2=deferred
gfx._closed=true;deferred=nil;dfn2();assert(not deferred)
exitfn();assert(reaper._toggle==0)
assert(undo_begin==undo_end)
print('PASS existing v0.4 mock GUI: ranges, links, reopening')

-- New curve/step editor and depth-modulation routing; manager can reopen.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil
gfx.w=1260;gfx.h=790
start();assert(deferred)
click(778,94) -- Curve / Steps tab
-- Paint across many curve points in one gesture; missing points must interpolate.
frame(30,172,0)
frame(30,172,1)
frame(620,361,1)
frame(620,361,0)
assert(fx[1].values[89] and fx[1].values[89]>.90, 'curve point 1 painted high')
assert(fx[1].values[119] and fx[1].values[119]<.10, 'curve point 31 painted low')
assert(fx[1].values[106] and fx[1].values[106]>.1 and fx[1].values[106]<.9, 'skipped points filled')
-- The hold/linear/smooth popup is connected to the correct JSFX param.
menu_pick=2;click(65,431)
near(fx[1].values[88],1)
-- Preset modifies every point, rather than just the active cell.
click(934,430) -- Flat (button index 7 at x 895)
for i=89,152 do near(fx[1].values[i],.5) end
-- Step sequencer paint near first and last bar.
click(27,514)
assert(fx[1].values[158]>.9)
click(1215,619)
assert(fx[1].values[173]<.1)
-- Exercise step preset (Pulse): 4 on, 12 off.
click(512,690)
for i=158,173 do
  if i<162 then near(fx[1].values[i],1) else near(fx[1].values[i],0) end
end
-- Curve tab scroll for shorter docked windows.
gfx.h=570;gfx.mouse_wheel=-120;frame(20,200,0)
assert(gfx.mouse_wheel==0,'mouse wheel consumed in curve editor')
gfx.h=790;gfx.mouse_wheel=0
-- Source and target selectors on both modulation-of-modulation slots.
click(958,93)
menu_pick=3;click(196,290) -- Source LFO2 (menu item 3)
menu_pick=2;click(695,290) -- Target LFO1 depth (menu item 2)
near(fx[1].values[174],2)
near(fx[1].values[175],1)
user_input='0.75'
frame(270,344,2);frame(270,344,0)
near(fx[1].values[176],.75)
menu_pick=10;click(195,481) -- Source Curve = index9
menu_pick=6;click(695,481) -- Target Curve depth = index5
near(fx[1].values[177],9)
near(fx[1].values[178],5)
assert(undo_begin==undo_end,'all curve/step/depth edits close Undo blocks')
local dfn3=deferred;gfx._closed=true;deferred=nil;dfn3();exitfn()
assert(reaper._toggle==0)
print('PASS v0.5 mock GUI: free draw, interpolation, presets, step paint, depth routes, undo, close')


-- v0.6 generalized modulation matrix UI tests.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
start();assert(deferred,'v0.6 manager must reopen')
click(1160,93) -- general Mod Matrix tab
menu_pick=3;click(135,298) -- route 1 source LFO2 (source enum index 2)
near(fx[1].values[180],2)
menu_pick=2;click(320,297) -- route 1 target LFO1 rate (target enum index 1)
near(fx[1].values[181],1)
user_input='0.60'
frame(630,298,2);frame(630,298,0)
near(fx[1].values[182],.6)
click(850,297) -- toggle input mode
near(fx[1].values[183],1)
-- A new preset uses the first free slot, keeps the first route intact.
click(198,229) -- LFO2->LFO1 rate quick preset
near(fx[1].values[184],2)
near(fx[1].values[185],1)
near(fx[1].values[186],.5)
near(fx[1].values[182],.6)
-- Clearing only the first slot preserves the second.
click(974,295)
for p=180,183 do near(fx[1].values[p],0) end
near(fx[1].values[184],2)
-- Additional presets target lane A amount, then lane Bias; fully project-saved.
click(650,229) -- XY Y -> Lane 1 amount A
near(fx[1].values[180],6)
near(fx[1].values[181],19)
click(840,229) -- Steps -> Lane 1 bias
near(fx[1].values[188],10)
near(fx[1].values[189],35)
-- Visit page 2: first displayed slot is number 7 => zero-based slider index 204.
click(1180,229)
menu_pick=10;click(135,298) -- Curve source 9
near(fx[1].values[204],9)
-- On the target selector, navigate past the first 24 entries to access Lane 8 Span.
local menu_values={25,26,3} -- next page, next page, option 3 (target index 50)
local old_showmenu=gfx.showmenu
function gfx.showmenu()
  if #menu_values>0 then return table.remove(menu_values,1) end
  return old_showmenu()
end
click(320,297)
near(fx[1].values[205],50)
-- Route 7 can modulate ROUTE 12 AMOUNT (target index 62).
local route_target_values={25,26,15} -- 3rd page, target 62
menu_values=route_target_values
click(320,297)
near(fx[1].values[205],62)
-- Adaptive pagination should expose fewer rows when the manager is docked short.
gfx.h=570;frame(0,0,0)
click(1180,229)
frame(0,0,0)
gfx.h=790
assert(undo_begin==undo_end,'matrix edit undo blocks must balance')
local dfn4=deferred;gfx._closed=true;deferred=nil;dfn4();exitfn()
assert(reaper._toggle==0)
print('PASS v0.6 mock GUI: matrix source/target, exact amount, modes, quick routes, clear, pages, undo, reopen')


-- v0.7 visual flow editor, real-time output scope and narrow-window tab menu.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
start();assert(deferred,'v0.7 manager must reopen')
click(1160,93)       -- General matrix tab
click(1130,143)      -- Signal Flow view
click(70,305)        -- Assign LFO 3 source to selected route 1 via graph node
near(fx[1].values[180],3)
click(470,313)       -- Select route 2
click(70,498)        -- Assign Curve source to selected route 2
near(fx[1].values[184],9)
menu_pick=2;click(905,314) -- Click route 2 target to select LFO 1 rate
near(fx[1].values[185],1)
user_input='0.72';frame(520,630,2);frame(520,630,0) -- inspector exact amount
near(fx[1].values[186],.72)
click(955,629)       -- change mode, selected route 2
near(fx[1].values[187],1)
click(1060,629)      -- clear only selected route
for p=184,187 do near(fx[1].values[p],0) end
near(fx[1].values[180],3)
click(1170,184)      -- graph route page 2; selects route 7
click(70,431)        -- Random (source index 7) to route 7
near(fx[1].values[204],7)
-- Real output meters render and open the appropriate lane patchbay.
touched_p=0
click(340,683)       -- click lane 2's live scope
click(980,298)       -- touch-to-assign on lane 2
assert(d['param.0.plink.active']=='1' and d['param.0.plink.param']=='77')
assert(undo_begin==undo_end,'v0.7 graph edits must balance undo blocks')
local dfn5=deferred;gfx._closed=true;deferred=nil;dfn5();exitfn()
assert(reaper._toggle==0)
print('PASS v0.7 flow view: clickable nodes, inspector, pages, lane scope routing')

-- Reduced-width managers expose a tab menu, so the last editors are reachable.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=960;gfx.h=570
start();assert(deferred)
menu_pick=8;click(894,95) -- 'Tabs...' -> Signal Flow
click(70,255)          -- source row 2 in compressed layout: selects LFO 2
near(fx[1].values[180],2)
click(892,436)         -- Flow inspector 'Rows view', narrow layout
-- Re-enter Flow via the overflow menu; do not depend on offscreen tab buttons.
menu_pick=8;click(894,95)
click(117,255) -- source node again; must remain functional after toggling
near(fx[1].values[180],2)
local dfn6=deferred;gfx._closed=true;deferred=nil;dfn6();exitfn()
assert(reaper._toggle==0)
assert(undo_begin==undo_end)
print('PASS v0.7 docked width: overflow editor menu and compact signal flow')

-- v0.8: Grid events, 16-bit project-persisted masks and general nodes.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
start();assert(deferred)
click(1190,51) -- Gate Grid top-right shortcut
click(76,199) -- enable gating
near(fx[1].values[244],1)
menu_pick=6;click(197,199) -- choose 32-bar cycle
near(fx[1].values[245],5)
click(188,281) -- lane 1 / cell 1, turn OFF
near(fx[1].values[228],65534)
-- Drag lane 2 over consecutive cells; skipped steps must also be painted.
frame(219,310,0);frame(219,310,1);frame(340,310,1);frame(340,310,0)
local mask=fx[1].values[230]
assert(mask and mask<65535,'lane 2 mask changed')
for bit=1,5 do assert((mask & (1<<bit))==0,('step '..bit..' skipped during drag')) end
-- Selected lane=2; its all-ON preset should not touch lane 1.
click(255,641)
near(fx[1].values[230],65535)
near(fx[1].values[228],65534)
click(1160,93) -- general matrix tab
click(985,143) -- Node graph
-- Source 1 output is x=19+.02*1222+137=180, y=206+.11*399+17=267.
frame(180,267,0);frame(180,267,1);frame(514,270,1);frame(514,270,0)
near(fx[1].values[180],1)
-- Drag route 1 body; persistence is stored by track or FX GUID.
frame(557,258,0);frame(557,258,1);frame(621,303,1);frame(621,303,0)
assert(saved['{HUB}:r1']~=nil,'node position saved in project')
-- Set route 1 destination by clicking its target node.
menu_pick=2;click(961,266)
near(fx[1].values[181],1)
assert(undo_begin==undo_end,'v0.8 editor must balance undo blocks')
local dfn7=deferred;gfx._closed=true;deferred=nil;dfn7();exitfn()
assert(reaper._toggle==0)
print('PASS v0.8 node graph + 32-step grid: drag source, move node, destination, bitmasks, presets, undo and close')

-- v0.9: FX Switch assigns REAPER wrapper bypass to a JSFX hard gate output.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
start();assert(deferred,'v0.9 manager must reopen')
click(1080,51) -- FX Switch header
menu_pick=1;click(385,198) -- first target FX -> selected switch 1
local bd=fx[2].params
assert(bd['param.4.plink.active']=='1')
assert(bd['param.4.plink.effect']=='0')
assert(bd['param.4.plink.param']=='248')
near(bd['param.4.mod.baseline'],0)
near(bd['param.4.plink.scale'],1)
assert(saved['bypass:{EQ}:4']~=nil,'bypass state backed up')
click(1040,638)  -- invert (pane=582, first target at 623)
near(bd['param.4.mod.baseline'],1)
near(bd['param.4.plink.scale'],-1)
click(1038,638) -- restore normal
near(bd['param.4.mod.baseline'],0)
near(bd['param.4.plink.scale'],1)
-- Move the same FX to switch row 2 without losing its pre-link state.
click(61,295) -- row 2
menu_pick=1;click(385,198)
assert(bd['param.4.plink.param']=='249')
assert(saved['bypass:{EQ}:4']~=nil)
-- Unlink, restoring original FX enable and modulation state.
click(1177,638)
assert(bd['param.4.plink.active']=='0')
assert(bd['param.4.mod.active']=='0')
assert(fx[2].enabled~=false)
assert(saved['bypass:{EQ}:4']=='')
-- Protect a third-party FX bypass link.
bd['param.4.plink.active']='1';bd['param.4.plink.effect']='7';bd['param.4.plink.param']='20'
menu_pick=1;click(385,198)
assert(bd['param.4.plink.effect']=='7')
assert(bd['param.4.plink.param']=='20')
assert(undo_begin==undo_end,'v0.9 FX bypass edits balance undo blocks')
local dfn8=deferred;gfx._closed=true;deferred=nil;dfn8();exitfn()
assert(reaper._toggle==0)
print('PASS v0.9 FX bypass native linking: assign, invert, move, restore, protect external link, reopen')

-- v1.0: each row's fade metadata occupies only high bits of high-half mask.
-- Rows with fade>0 link the native :wet wrapper rather than :bypass.
-- Existing v0.9 hard switch links and their metadata remain valid.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
bd['param.4.plink.active']='0' -- remove the third-party test link before testing wet assignment
fx[2].enabled=false        -- verify we reactivate for wet and restore previous state
fx[2].values[5]=.37       -- verify previous wet value is restored on unlink
start();assert(deferred,'v1.0 manager must reopen')
click(1080,51) -- FX Switch, row 1 selected
click(603,599) -- switch Hard -> Smooth wet, 20ms
assert(fx[1].values[229]==65535+20*65536,'20ms encoded without disturbing 16 mask bits')
menu_pick=1;click(385,198) -- assign ReaEQ via native :wet = param 5
assert(bd['param.5.plink.active']=='1')
assert(bd['param.5.plink.effect']=='0' and bd['param.5.plink.param']=='248')
near(bd['param.5.mod.baseline'],1)
near(bd['param.5.plink.scale'],-1)
assert(saved['wet:{EQ}:5'] and saved['wet:{EQ}:5']~='','original wet setup saved')
assert(fx[2].enabled==true,'wet-linked FX must be enabled to be audible')
-- Invert wet link, then return to normal.
click(1040,638)
near(bd['param.5.mod.baseline'],0)
near(bd['param.5.plink.scale'],1)
click(1040,638)
near(bd['param.5.mod.baseline'],1)
near(bd['param.5.plink.scale'],-1)
-- Block changing row mode while a wet FX is assigned.
click(600,599)
assert(fx[1].values[229]==65535+20*65536,'must refuse mode switch with assigned FX')
assert(bd['param.5.plink.active']=='1','existing wet route unaffected')
-- Adjust fade to 80 ms on the live row; no unlink necessary.
user_input='80';click(753,599)
assert(fx[1].values[229]==65535+80*65536,'fade adjusted without touching mask bits')
-- Editing the grid's second half must preserve packed crossfade metadata.
click(1190,51) -- Gate Grid
click(760,282) -- row1 in cell 18 (second mask)
assert((fx[1].values[229]//65536)==80,'painting must preserve per-row fade')
assert((fx[1].values[229]%65536)<65535,'painting must change low mask bits')
click(1080,51) -- return FX Switch
click(1177,638) -- unlink wet effect; restore original wet and bypass state
assert(bd['param.5.plink.active']=='0')
assert(bd['param.5.mod.active']=='0')
near(fx[2].values[5],.37)
assert(fx[2].enabled==false,'prior FX enabled state restored')
assert(saved['wet:{EQ}:5']=='','stored state cleared')
click(600,599) -- now allowed to switch to Hard
assert((fx[1].values[229]//65536)==0,'0 ms is hard bypass')
assert((fx[1].values[229]%65536)<65535,'underlying steps preserved after changing mode')
-- Assign hard mode again. Output index is still the v0.9 native link param.
menu_pick=1;click(385,198)
assert(bd['param.4.plink.active']=='1' and bd['param.4.plink.param']=='248')
assert(bd['param.5.plink.active']=='0','hard mode must never also link wet')
-- Do not allow a wet assignment on another row while existing hard link active.
click(61,296) -- row2 (hard initially)
click(602,599) -- make row2 smooth
menu_pick=1;click(385,198) -- should refuse cross-mode assignment
assert(bd['param.4.plink.active']=='1' and bd['param.4.plink.param']=='248')
assert(bd['param.5.plink.active']=='0')
assert(undo_begin==undo_end,'v1.0 FX switch edits must balance undo blocks')
local dfn9=deferred;gfx._closed=true;deferred=nil;dfn9();exitfn()
assert(reaper._toggle==0)
print('PASS v1.0 wet switching: packed fade, mixed mask painting, native wet routing, inversion, protection, restoration')

-- v1.1: independent FX grid, compatibility with legacy masks and wet fade.
-- Reopen after previous suite terminates the deferred manager.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
-- One deliberately nontrivial modulation pattern and a wet-fade row.
fx[1].values[244]=1               -- modulation ON, shared FX by default
fx[1].values[245]=3               -- modulation length = 8 bars
fx[1].values[228]=0xA55A          -- lane 1 first 16 steps
fx[1].values[229]=65535           -- lane 1 second 16 steps (hard)
fx[1].values[232]=0xAA55          -- lane 3 first 16 steps
fx[1].values[233]=65535+80*65536 -- lane 3 second 16 steps + wet fade
start();assert(deferred,'v1.1 manager must reopen')
click(1080,51) -- FX Switch tab
click(216,199) -- Edit FX grid
local legacy_first=fx[1].values[228]
local legacy_second=fx[1].values[229]
click(188,281) -- shared mode is read-only
assert(fx[1].values[228]==legacy_first,'shared mode must not modify mod pattern')
click(99,199) -- explicitly enable separate FX grid
assert((fx[1].values[244] & 7)==7,'FX separate and initialized flags set, mod gate still enabled')
assert(fx[1].values[228] % 65536==0xA55A,'modulation mask unchanged on independent enable')
assert((fx[1].values[228] >> 16)%65536==0xA55A,'FX mask initially copied from mod mask')
assert((fx[1].values[229] >> 24)%65536==65535,'FX second-half copied')
assert((fx[1].values[233] >> 16)%256==80,'wet fade preserved on first FX copy')
assert(fx[1].values[245]==27,'FX initial 8-bar length copied from mod grid')
-- Change independent FX timing only.
menu_pick=5;click(270,199) -- 16 bars for FX; modulation remains 8 bars
assert(fx[1].values[245]==35,'FX loop length packed into separate bits')
-- FX painting changes only FX bits; modulation mask remains identical.
click(188,281)
assert((fx[1].values[228] % 65536)==0xA55A,'FX painting must preserve modulation low 16 bits')
assert(((fx[1].values[228] >> 16)%65536)~=(0xA55A),'FX painting changed independent low-half')
local stored_fx_first=(fx[1].values[228] >> 16)%65536
click(760,281) -- second-half FX painting must preserve unrelated fade metadata
assert(fx[1].values[229] % 65536==65535,'FX second-half painting preserves modulation bits')
local stored_fx_second=(fx[1].values[229] >> 24)%65536
assert(stored_fx_second ~= 65535,'FX second-half bit altered')
assert((fx[1].values[233] >> 16)%256==80,'other rows fade preserved')
-- Modulation painter must preserve FX bits of same packed slider.
click(1190,51) -- modulation Gate Grid
click(188,281)
assert((fx[1].values[228] >> 16)%65536==stored_fx_first,'mod painting preserves independent FX bits')
-- Turning modulation gating OFF must not disable independent FX sequencing.
click(75,199)
assert((fx[1].values[244] & 1)==0 and (fx[1].values[244] & 2)==2,
 'modulation enable and FX independent flags must be independent')
click(1080,51);click(216,199) -- FX Switch -> FX grid
click(745,199) -- independent FX master OFF; grid still editable
assert((fx[1].values[244] & 8)==8,'independent FX grid can be disabled separately')
click(745,199)
assert((fx[1].values[244] & 8)==0,'independent FX grid can be reenabled')
-- Re-sharing must not delete independent FX patterns; returning restores them.
click(98,199)
assert((fx[1].values[244] & 2)==0,'shared mode restored')
assert((fx[1].values[244] & 4)==4,'initialization marker survives shared mode')
click(98,199)
assert((fx[1].values[228] >> 16)%65536==stored_fx_first,'re-enabling preserves independent pattern')
assert((fx[1].values[229] >> 24)%65536==stored_fx_second,'re-enabling preserves high-half FX pattern')
assert(fx[1].values[245]==35,'re-enabling preserves independent FX loop length')
-- Editing the wet fade on an FX row must not erase FX bits packed above it.
click(1080,51)
click(64,339) -- select row 3
user_input='125';click(748,599)
assert((fx[1].values[233] >> 16)%256==125,'new wet fade set')
assert((fx[1].values[233] >> 24)%65536==65535,'new wet fade did not erase FX pattern high bits')
assert((fx[1].values[233] % 65536)==65535,'new wet fade did not erase modulation bits')
-- Check menu access from docked widths (FX Grid is the twelfth entry).
gfx.w=1100;menu_pick=12;click(1039,95)
assert(undo_begin==undo_end,'v1.1 FX pattern edits must balance undo blocks')
local done11=deferred;gfx._closed=true;deferred=nil;done11();exitfn()
assert(reaper._toggle==0,'closing after FX grid must stop manager')
print('PASS v1.1 independent FX patterns: migration, split bitfields, separate timing/enables, wet fade, reopen')


-- v1.2 Scenes: native FX automation points (no polling), renaming, MIDI scene
-- selector parameter and the new high-precision editor.
local sceneenv={points={}}
function reaper.GetFXEnvelope(_,fxidx,param,create)
  if fxidx==0 and param==247 then return sceneenv end
end
function reaper.TimeMap_GetMeasureInfo(_,measure) return measure*2,measure*4,(measure+1)*4,4,4,120 end
function reaper.TimeMap2_timeToBeats(_,time) return 0,math.floor(time/2),0,0,0 end
function reaper.GetCursorPosition() return 12 end
function reaper.CountEnvelopePointsEx(env) return #env.points end
function reaper.GetEnvelopePointEx(env,_,idx)
  local p=env.points[idx+1]; if not p then return false end
  return true,p.time,p.value,p.shape,0,false
end
function reaper.DeleteEnvelopePointRangeEx(env,_,a,b)
  for i=#env.points,1,-1 do
    if env.points[i].time>=a and env.points[i].time<=b then table.remove(env.points,i) end
  end
end
function reaper.InsertEnvelopePointEx(env,_,t,v,shape)
  env.points[#env.points+1]={time=t,value=v,shape=shape};return true
end
function reaper.DeleteEnvelopePointEx(env,_,idx) table.remove(env.points,idx+1) end
function reaper.Envelope_SortPointsEx(env)
  table.sort(env.points,function(a,b)return a.time<b.time end)
end
function reaper.SetEnvelopeInfo_Value(env,key,val) env[key]=val return true end
function reaper.UpdateArrange() end

-- open manager again, switch to scene 4, rename it, insert song marker
-- and test that a second marker at same bar replaces the prior point.
gfx._closed=false;gfx.mouse_cap=0;deferred=nil;gfx.w=1260;gfx.h=790
start();assert(deferred)
click(965,51) -- dedicated Scenes header button
click(835,243) -- fourth scene on first row
assert(fx[1].values[247]==3,'scene 4 must set JSFX scene parameter to 3')
user_input='Chorus';click(102,424)
assert(saved['scene_{HUB}_3']=='Chorus','scene name must be saved in project state')
fx[1].values[89]=.444
user_input='7';click(821,424) -- duplicate scene 4 to slot 7
assert(fx[1].values[247]==6,'duplicate selects destination scene 7')
near(fx[1].values[89],.444)
user_input='33,4';click(260,424)
assert(#sceneenv.points==1 and sceneenv.points[1].time==64,'bar 33 is 64 seconds in mock 120bpm')
assert(sceneenv.points[1].value==3/15 and sceneenv.points[1].shape==1,'square envelope must select scene 4')
user_input='33,6';click(260,424)
assert(#sceneenv.points==1 and sceneenv.points[1].value==5/15,'same-bar insert replaces event')
-- Precision editor is opened from the existing Curve / Steps tab.
click(797,93)
click(1114,138)
-- Edit exact point 1, after selecting first graph node.
click(36,340)
user_input='0.12345';click(79,674)
near(fx[1].values[89],.12345)
assert(undo_begin==undo_end,'precision curve Undo blocks must balance')
local df=deferred;gfx._closed=true;deferred=nil;df();exitfn()
assert(reaper._toggle==0)
print('PASS v1.2 scene selector, project scene names, square song automation, bar replacement, precision curve')
