-- Original Enhanced adapter. Lua 5.1 subset, no auto-execution or UI.
-- The caller supplies game globals and a trusted, synchronous context()
-- on the game's script thread. It must attest offline single-player,
-- a live local player, exclusive ownership of the requested override,
-- and a safe camera state (no scripted camera/cutscene/transition).
-- No FC4Hook dependency; no F8, no raw memory or guessed native addresses.
-- Names and argument shape corroborated by public FC4Hook source, NOT
-- validated against this user's binary. Successful pcall is only a request.
local M = {}
-- Owner policy: independent degree choices, maximum 120, step five.
-- Original is an explicit release of an owned override, not 0-degree FOV.
local limits = {world={50,120,"SetPlayerFOV"}, weapon={75,120,"SetPlayerNearFOV"}}
local function player_ok(p)
    if type(p)=="number" then
        return p>0 and p<=16777215 and p==math.floor(p)
    end
    -- Preserve exact string identity: game Lua can represent IDs as strings.
    if type(p)~="string" or #p<1 or #p>20 or not p:match("^[1-9]%d*$") then return false end
    if #p==20 and p>="18446744073709551615" then return false end
    return true
end
function M.new(engine, context)
    if type(engine)~="table" or type(context)~="function" then return nil end
    local channels = {}
    local busy = false
    local function current(kind)
        local ok,c=pcall(context,kind)
        if not ok or type(c)~="table" or c.allowed~=true or
            type(c.epoch)~="string" or #c.epoch==0 or #c.epoch>128 or
            not player_ok(c.player) then return nil,"context-unavailable" end
        if type(engine.GetLocalPlayerId)~="function" then return nil,"native-unavailable" end
        local got,p=pcall(engine.GetLocalPlayerId)
        if not got or p~=c.player then return nil,"player-mismatch" end
        local state=channels[kind]
        if state and (state.player~=p or state.epoch~=c.epoch) then
            return nil,"world-changed"
        end
        return {player=p,epoch=c.epoch}
    end
    local function native(kind,c,degrees,enabled)
        local api=engine.CAPI_Player
        local fn=type(api)=="table" and api[limits[kind][3]]
        if type(fn)~="function" then return "native-unavailable" end
        local ok,result=pcall(fn,c.player,degrees,0.25,enabled)
        if not ok or result==false then return "call-uncertain" end
        return enabled and "requested" or "release-requested"
    end
    local function release_impl(kind)
        if not limits[kind] then return "invalid-channel" end
        if not channels[kind] then return "not-owned" end
        local c,why=current(kind)
        if not c then return why end
        local result=native(kind,c,0,false)
        if result=="release-requested" then channels[kind]=nil
        elseif result=="call-uncertain" then channels[kind].uncertain=true end
        return result
    end
    local function request_impl(kind,degrees)
        local range=limits[kind]
        if not range then return "invalid-channel" end
        if type(degrees)~="number" or degrees~=math.floor(degrees) or
           degrees<range[1] or degrees>range[2] or degrees%5~=0 then return "invalid-value" end
        local c,why=current(kind)
        if not c then return why end
        local state=channels[kind]
        if state then
            if state.uncertain then return "release-required" end
            if state.degrees==degrees then return "already-requested" end
            -- Release only an override owned by this controller. Never reset
            -- the game's default camera or an unrelated owner's override.
            local released=release_impl(kind)
            if released~="release-requested" then return released end
            local nextc,err=current(kind)
            if not nextc then return err end
            if nextc.player~=c.player or nextc.epoch~=c.epoch then return "world-changed" end
            c=nextc
        end
        local result=native(kind,c,degrees,true)
        if result=="requested" or result=="call-uncertain" then
            channels[kind]={player=c.player,epoch=c.epoch,degrees=degrees,
                            uncertain=result=="call-uncertain"}
        end
        return result
    end
    local function guarded(fn,...)
        if busy then return "busy" end
        busy=true
        local ok,value=pcall(fn,...)
        busy=false
        if not ok then return "adapter-error" end
        return value
    end
    return {
        request=function(kind,degrees) return guarded(request_impl,kind,degrees) end,
        release=function(kind) return guarded(release_impl,kind) end,
        state=function(kind)
            local s=channels[kind]
            if not s then return nil end
            return {requested_degrees=s.degrees,uncertain=s.uncertain,
                    epoch=s.epoch,player=s.player,effective_verified=false}
        end
    }
end
return M
