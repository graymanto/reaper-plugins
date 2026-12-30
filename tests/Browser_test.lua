-- Tests for Browser_lib.lua: lua tests/Browser_test.lua
local here = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or "./"
local B = dofile(BROWSER_LIB or here .. "../Scripts/Grayman/Browser_lib.lua")
local out, passed, failed = {}, 0, 0
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 out[#out + 1] = ("FAILED: %s (line %d)"):format(what, debug.getinfo(2, "l").currentline) end end
local function parsed(full) local n, m, f, i = B.parse(full) return table.concat({ n, m, f, tostring(i) }, "|") end

check(parsed("VST3i: Vital (Vital Audio)") == "Vital|Vital Audio|VST3|true", "instrument")
check(parsed("VST3: Unfiltered Audio Triad (Plugin Alliance) (4->8ch)") == "Unfiltered Audio Triad|Plugin Alliance|VST3|false", "channels")
check(parsed("LV2: Audio Gain (Mono)") == "Audio Gain||LV2|false" and parsed("LV2i: Cardinal Synth (DISTRHO) (2 out)") == "Cardinal Synth|DISTRHO|LV2|true", "LV2")
check(parsed("JS: Delay (Lo-Fi)") == "Delay (Lo-Fi)|JSFX|JS|false" and parsed("JS: General Dynamics (Cockos)") == "General Dynamics|Cockos|JS|false", "JSFX")
check(parsed("Container") == "Container|||false" and parsed("VST: Thing") == "Thing||VST|false", "plain")

local raw = { { "VST: Vital (Vital Audio)", "/a/Vital.vst" }, { "VST3i: Vital (Vital Audio)", "/a/Vital.vst3" }, { "AU: Vital (Vital Audio)", "Vital Audio: Vital" }, { "JS: Delay (Lo-Fi)", "delay/delay_lowres" },
  { "VST3: ValhallaRoom (Valhalla DSP, LLC)", "/a/ValhallaRoom.vst3" }, { "VST3: Pro-Q 3 (FabFilter)", "/a/Pro-Q 3.vst3" }, { "VST3: MCompressor (MeldaProduction)", "/a/MCompressor.vst3" }, { "VST: ReaComp (Cockos)", "reacomp" }, { "VST3: Bus Compressor (Solid)", "/a/x" }, { "VST3: Orbitron (UnitedPlugins)", "/a/o" } }
local info = { ["/a/ValhallaRoom.vst3"] = { "Reverb", 500 }, ["/a/Pro-Q 3.vst3"] = { "EQ|Pitch Shift", 900 }, ["/a/Vital.vst"] = { "Synth", 5 } }
local items = B.group(raw, function(ident) local i = info[ident] if i then return i[1], i[2] end end)
local by = {} for _, i in ipairs(items) do by[i.name] = i end
check(#items == 8 and #by.Vital.formats == 3 and by.Vital.formats[1].format == "VST3" and by.Vital.kind == "instrument" and by.Vital.types[1] == "Synth" and by.Vital.date == 5, "one item for all formats")
check(by["Delay (Lo-Fi)"].types[1] == "Delay" and by["Delay (Lo-Fi)"].formats[1].add == "JS:delay/delay_lowres", "a JSFX's type comes from its folder")
check(by["Pro-Q 3"].types[2] == "Pitch" and by["Bus Compressor"].types[1] == "Dynamics", "types") 

local function first(search, o, mine) o = o or {} o.search = search local l = B.find(items, o, mine) return l[1] and l[1].name or "none", #l end
check(first("vital") == "Vital" and first("room") == "ValhallaRoom" and first("proq") == "Pro-Q 3" and first("pro q") == "Pro-Q 3" and first("valhala") == "ValhallaRoom", "names")
check(first("fabfilter") == "Pro-Q 3" and first("fab eq") == "Pro-Q 3" and first("reverb") == "ValhallaRoom" and first("melda comp") == "MCompressor", "maker and type")
check(first("vitla") == "Vital" and first("orbtron") == "Orbitron" and first("orbittron") == "Orbitron", "small mistakes") check(first("vlroom") == "ValhallaRoom" and first("bc") == "Bus Compressor", "letters in order, and first letters")
check(first("zzz") == "none" and first("vital reverb") == "none" and select(2, first("")) == 8, "nothing, and everything")
local mine = { [by["Bus Compressor"].key] = { favourite = true, count = 9, tags = { "Drum bus" } } }
check(first("compressor", nil, mine) == "Bus Compressor" and first("drum", nil, mine) == "Bus Compressor" and first("", { kind = "favourites" }, mine) == "Bus Compressor" and select(2, first("", { tag = "Drum bus" }, mine)) == 1, "favourites and tags")
check(select(2, first("", { type = "Dynamics" })) == 3 and select(2, first("", { maker = "Cockos" })) == 1 and select(2, first("", { kind = "instrument" })) == 1, "filters")
check(#B.makers(items) == 8 and B.top(items, 2, function(i) return i.date end)[1].name == "Pro-Q 3", "makers and newest")

mine = { ["a|b"] = { favourite = true, count = 3, last = 100, seen = 0, tags = { "x", "with, comma" } }, ["c|"] = { favourite = false, count = 0, tags = {} }, ["d|"] = { seen = 7 } }
local back = B.read_mine(B.write_mine(mine))
check(back["a|b"].favourite == true and back["a|b"].count == 3 and back["a|b"].tags[2] == "with  comma" and back["c|"].favourite == false and back["d|"].favourite == nil and back["d|"].seen == 7, "kept as text")
check(next(B.read_mine("something else\na\t1\t1\t1\t1\t")) == nil, "other files are left alone")
check(B.file_time("005DB0194675DA01") == 1710334690, "dates: " .. B.file_time("005DB0194675DA01")) check(B.file_time("x") == 0, "no date")
local inside = B.inside('BYPASS 0 0\n<VST "VSTi: ReaSamplOmatic5000 (Cockos)" x\n  abc\n>\n<JS utility/volume ""\n>\n<CONTAINER Container ""\n  <VST "VST3: Flux Mini 2 (Caelum Audio)" "x"\n  >\n>')
check(table.concat(inside, ",") == "ReaSamplOmatic5000,volume,Flux Mini 2", "inside a chain: " .. table.concat(inside, ","))

if reaper then
  local r, step, all, frames, slow = reaper, B.loader(), nil, 0, 0
  repeat local t = r.time_precise() all = step() frames, slow = frames + 1, math.max(slow, r.time_precise() - t) until all
  local new = {}
  B.catch_up(all, new)
  local fav, recent, typed, dated = 0, 0, 0, 0
  for _, i in ipairs(all) do if new[i.key] and new[i.key].favourite then fav = fav + 1 end if i.recent then recent = recent + 1 end if #i.types > 0 then typed = typed + 1 end if i.date > 0 then dated = dated + 1 end end
  out[#out + 1] = ("%d plugins, %d favourites, %d recent, %d with a type, %d with a date. Loading: %d steps, %.0f ms at most"):format(#all, fav, recent, typed, dated, frames, slow * 1000)
  check(#all > 100 and recent > 0, "real list")
  local t = r.time_precise() local list = B.find(all, { search = "comp" }, new) local a = r.time_precise() - t t = r.time_precise() B.find(all, { search = "melda rev" }, new) out[#out + 1] = ("Searching took %.1f and %.1f ms"):format(a * 1000, (r.time_precise() - t) * 1000)
  if BROWSER_SHOW then for _, s in ipairs { "comp", "reverb", "eq", "valhalla", "vital", "unfiltered", "sat" } do local n = {} for i, x in ipairs(B.find(all, { search = s }, new)) do if i > 7 then break end n[i] = x.name end out[#out + 1] = s .. ": " .. table.concat(n, ", ") end
    local n = {} for i, x in ipairs(B.top(all, 10, function(i) return i.date end)) do n[i] = x.name .. os.date(" %d %b %y", x.date) end out[#out + 1] = "newest: " .. table.concat(n, ", ") end
  check(#B.read_chains() >= 0, "chains")
end
out[#out + 1] = ("%d checks passed, %d failed"):format(passed, failed)
if RESULT then local f = io.open(RESULT, "w") f:write(table.concat(out, "\n"), "\nDONE\n") f:close() elseif reaper then reaper.ShowConsoleMsg(table.concat(out, "\n") .. "\n") else print(table.concat(out, "\n")) os.exit(failed == 0) end
