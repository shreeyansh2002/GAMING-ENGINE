-- Respawn only below this level, leaving horizontal movement unrestricted.
function on_update(dt)
    if jump and grounded then play_sound("lift.wav", 0.35) end
    if y > 740 then
        x, y, vx, vy = 100, 400, 0, 0
    end
end
