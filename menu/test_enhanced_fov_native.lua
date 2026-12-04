local M=dofile("menu/EnhancedFovNative.lua")
local calls={}
local player,epoch,allowed="1234567890123456","world-a",true
local failure,change_world=false,false
local function ctx(kind) return {player=player,epoch=epoch,allowed=allowed} end
local engine={GetLocalPlayerId=function() return player end,CAPI_Player={}}
local function call(kind,p,degrees,blend,on)
    calls[#calls+1]={kind,p,degrees,blend,on}
    if change_world and not on then epoch="world-b" end
    if failure then error("simulated native error") end
end
engine.CAPI_Player.SetPlayerFOV=function(...) return call("world",...) end
engine.CAPI_Player.SetPlayerNearFOV=function(...) return call("weapon",...) end
local c=assert(M.new(engine,ctx))
assert(c.request("world",121)=="invalid-value")
assert(c.request("world",49)=="invalid-value")
assert(c.request("world",119)=="invalid-value")
assert(c.request("weapon",121)=="invalid-value")
assert(c.request("weapon",96)=="invalid-value")
assert(c.request("world","110")=="invalid-value")
assert(c.request("world",0/0)=="invalid-value")
assert(c.request("weapon",74)=="invalid-value")
assert(c.request("other",100)=="invalid-channel")
assert(c.release("world")=="not-owned" and #calls==0)
allowed=false
assert(c.request("world",110)=="context-unavailable" and #calls==0)
allowed=true
assert(c.request("world",110)=="requested")
assert(#calls==1 and calls[1][1]=="world" and calls[1][2]==player and calls[1][3]==110 and calls[1][4]==0.25 and calls[1][5]==true)
assert(c.state("world").effective_verified==false)
assert(c.request("world",110)=="already-requested" and #calls==1)
assert(c.request("world",120)=="requested")
assert(#calls==3 and calls[2][3]==0 and calls[2][5]==false and calls[3][3]==120)
assert(c.request("weapon",95)=="requested" and calls[4][1]=="weapon")
assert(c.release("world")=="release-requested" and c.state("world")==nil)
assert(c.state("weapon").requested_degrees==95)
failure=true
assert(c.request("world",115)=="call-uncertain")
assert(c.state("world").uncertain)
assert(c.request("world",120)=="release-required")
assert(c.release("world")=="call-uncertain")
failure=false
assert(c.release("world")=="release-requested")
assert(c.request("world",100)=="requested")
change_world=true
local n=#calls
assert(c.request("world",105)=="world-changed" and #calls==n+1)
assert(c.state("world")==nil)
assert(c.release("weapon")=="world-changed" and #calls==n+1)
change_world=false
local d=assert(M.new(engine,ctx))
player="18446744073709551615"
assert(d.request("world",100)=="context-unavailable")
player="23456"
engine.CAPI_Player.SetPlayerFOV=nil
assert(d.request("world",100)=="native-unavailable")
engine.CAPI_Player.SetPlayerFOV=function() return false end
assert(d.request("world",100)=="call-uncertain")
assert(d.state("world").uncertain)
local e=assert(M.new(engine,function() return {allowed=true,epoch=epoch,player="999"} end))
assert(e.request("world",100)=="player-mismatch")
-- Exact minimum/maximum choices accepted independently in a fresh context.
engine.CAPI_Player.SetPlayerFOV=function(...) return call("world",...) end
local f=assert(M.new(engine,ctx))
for deg=50,120,5 do assert(f.request("world",deg)=="requested") end
for deg=75,120,5 do assert(f.request("weapon",deg)=="requested") end
assert(f.release("world")=="release-requested" and f.release("weapon")=="release-requested")
print("FOV native adapter fixture passed")
