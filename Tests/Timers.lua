-- Run in a test session with game time paused and Tick events still arriving.
-- Leave it paused for one second. No permanent timers or subscriptions are created.
local timer = Ext.Timer
Ext.Events.Tick:Subscribe(function()
    local start = timer.MonotonicTime()
    local gameStart = timer.GameTime()
    local realFired, gameFired = false, false
    local real = timer.WaitForRealtime(500, function() realFired = true end)
    local game = timer.WaitFor(500, function() gameFired = true end)

    local check
    check = Ext.Events.Tick:Subscribe(function()
        if timer.MonotonicTime() - start < 1000 then return end
        Ext.Events.Tick:Unsubscribe(check)
        timer.Cancel(real)
        timer.Cancel(game)

        assert(timer.GameTime() - gameStart < 0.5, "Repeat the test with game time paused")
        assert(realFired, "WaitForRealtime stalled with the game clock")
        assert(not gameFired, "WaitFor ignored the game clock")
        print("Timer regression checks passed")
    end)
end, {Once = true})
