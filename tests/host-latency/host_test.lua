local sr     = tonumber(os.getenv("MIBOX_SRATE") or "48000")
local factor = tonumber(os.getenv("MIBOX_FACTOR") or "3")
local outDir = os.getenv("MIBOX_OUTDIR") or "C:/Temp/mibox-host/out"
local log = io.open(outDir .. "/host_log.txt", "a")
local function say(s) log:write(s, "\n"); log:flush() end
local function mark(s) say("· " .. s) end

say("START sr=" .. tostring(sr) .. " factor=" .. tostring(factor))
reaper.GetSetProjectInfo(0, "PROJECT_SRATE", sr, true)
reaper.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true)
mark("rate")

reaper.InsertTrackAtIndex(0, true)
local track = reaper.GetTrack(0, 0)
reaper.SetOnlyTrackSelected(track)
mark("track")

local fx = reaper.TrackFX_AddByName(track, "VST3: MiBoX (MCsmes)", false, 1)
say("fx=" .. tostring(fx))
if fx < 0 then log:close() return end
mark("fx added")

local osIdx, mixIdx = -1, -1
local n = reaper.TrackFX_GetNumParams(track, fx)
for i = 0, n - 1 do
    local _, pname = reaper.TrackFX_GetParamName(track, fx, i, "")
    if pname == "Oversampling" then osIdx = i end
    if pname == "Mix" then mixIdx = i end
end
say("params=" .. tostring(n) .. " oversampling=" .. tostring(osIdx) .. " mix=" .. tostring(mixIdx))
if mixIdx >= 0 then reaper.TrackFX_SetParamNormalized(track, fx, mixIdx, 1.0) end
if osIdx >= 0 then reaper.TrackFX_SetParamNormalized(track, fx, osIdx, factor / 3) end
mark("params set")

local item = reaper.AddMediaItemToTrack(track)
local take = reaper.AddTakeToMediaItem(item)
local src = reaper.PCM_Source_CreateFromFile(outDir .. "/noise" .. sr .. ".wav")
say("source=" .. tostring(src ~= nil))
reaper.SetMediaItemTake_Source(take, src)
reaper.SetMediaItemInfo_Value(item, "D_POSITION", 0.0)
reaper.SetMediaItemInfo_Value(item, "D_LENGTH", 0.6)
mark("item")

local file = outDir .. "/render_" .. sr .. "_" .. factor .. ".wav"
reaper.GetSetProjectInfo(0, "RENDER_SRATE", sr, true)
reaper.GetSetProjectInfo(0, "RENDER_CHANNELS", 2, true)
reaper.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 1, true)
reaper.GetSetProjectInfo(0, "RENDER_TAILFLAG", 0, true)
reaper.GetSetProjectInfo(0, "RENDER_ADDTOPROJ", 0, true)
reaper.GetSetProjectInfo_String(0, "RENDER_FILE", outDir, true)
reaper.GetSetProjectInfo_String(0, "RENDER_PATTERN", "render_" .. sr .. "_" .. factor, true)
mark("render settings, expecting " .. file)

reaper.Main_OnCommand(42230, 0)
mark("render command returned")
log:close()
