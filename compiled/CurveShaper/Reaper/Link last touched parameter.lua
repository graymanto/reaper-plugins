-- CurveShaper v0.1: optional REAPER-native link setup, ordinary track FX only.
local r = reaper
local function msg(s) r.MB(s, "CurveShaper", 0) end
if not r.GetTouchedOrFocusedFX then return msg("REAPER 7 or later is required.") end
local ok, trackIndex, itemIndex, _, dest, destParam = r.GetTouchedOrFocusedFX(0)
if not ok or itemIndex ~= -1 then return msg("Touch a parameter on an ordinary track FX first.") end
local track = trackIndex == -1 and r.GetMasterTrack(0) or r.GetTrack(0, trackIndex)
if not track or dest < 0 or dest >= r.TrackFX_GetCount(track) or destParam < 0 or destParam >= r.TrackFX_GetNumParams(track,dest) then
  return msg("Only top-level track FX (not input FX, containers or take FX) are supported in this prototype.")
end
local _, destName = r.TrackFX_GetFXName(track,dest,"")
local _, paramName = r.TrackFX_GetParamName(track,dest,destParam,"")
local choices = {}
for fx=0,dest-1 do
  local _, name = r.TrackFX_GetFXName(track,fx,"")
  for p=0,r.TrackFX_GetNumParams(track,fx)-1 do
    local _, pname = r.TrackFX_GetParamName(track,fx,p,"")
    if pname == "Modulation Output" and name:lower():find("curveshaper",1,true) then
      choices[#choices+1] = {fx=fx,param=p,name=name}
    end
  end
end
if #choices == 0 then return msg("Insert CurveShaper (or the Link Probe) before the target FX on the same track, then touch the target parameter and run this action.") end
local selected = 1
if #choices > 1 then
  local listing = {}
  for i,c in ipairs(choices) do listing[i]=i..". FX "..(c.fx+1)..": "..c.name end
  msg(table.concat(listing,"\n"))
  local entered, s = r.GetUserInputs("Choose CurveShaper source",1,"Source number:,extrawidth=120","1")
  if not entered then return end
  selected=tonumber(s)
  if not selected or selected%1~=0 or not choices[selected] then return msg("Invalid source number.") end
end
local source=choices[selected]
local prefix="param."..destParam.."."
local function read(k)
  local success,v=r.TrackFX_GetNamedConfigParm(track,dest,prefix..k)
  if success then return v end
end
local keys={"mod.active","mod.baseline","plink.effect","plink.param","plink.scale","plink.offset","plink.active"}
-- Refuse to overwrite an existing active modulation setup.
for _,k in ipairs({"mod.active","plink.active","lfo.active","acs.active"}) do
  if tonumber(read(k))==1 then return msg("Target already has active modulation. Disable it manually or use the native Parameter Modulation window.") end
end
local old={}
for _,k in ipairs(keys) do
  old[k]=read(k)
  if old[k]==nil then return msg("Unable to read native modulation settings. Use REAPER's manual parameter link instead.") end
end
if r.MB(source.name.." (FX "..(source.fx+1)..")\n\n→ "..destName.." / "..paramName.."\n\nCreate a full-range native link? This may immediately change the destination value.", "CurveShaper", 4)~=6 then return end
local values={["mod.active"]="1",["mod.baseline"]="0",["plink.effect"]=tostring(source.fx),
  ["plink.param"]=tostring(source.param),["plink.scale"]="1",["plink.offset"]="0",["plink.active"]="1"}
r.Undo_BeginBlock2(0)
local success=true
for _,k in ipairs(keys) do
  if not r.TrackFX_SetNamedConfigParm(track,dest,prefix..k,values[k]) then success=false;break end
end
-- Check identity and activation; scale/baseline units can vary by host version.
if success then
  for _,k in ipairs({"plink.effect","plink.param","plink.active","mod.active"}) do
    if tonumber(read(k))~=tonumber(values[k]) then success=false;break end
  end
end
if not success then
  for i=#keys,1,-1 do local k=keys[i];r.TrackFX_SetNamedConfigParm(track,dest,prefix..k,old[k]) end
end
r.Undo_EndBlock2(0,success and "CurveShaper: link FX parameter" or "CurveShaper: restore failed link",-1)
if success then msg("Native link configured. Verify the destination follows the source during playback. Undo or disable the link using REAPER's Parameter Modulation window.")
else msg("REAPER did not accept the link. Previous settings were restored where supported. Use Undo if necessary.") end
