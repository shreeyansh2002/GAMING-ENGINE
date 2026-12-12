-- A non-blocking gate rises after the runner reaches it.
local reached = false
function on_trigger(other)
    if other == 1 then reached = true end
end

function on_update(dt)
    if reached then y = math.max(30, y - 160 * dt) end
end
