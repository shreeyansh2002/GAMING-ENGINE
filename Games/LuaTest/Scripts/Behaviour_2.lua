speed = 200
jump_force = 540

function on_start()
    print("PHYSICS PLAYER STARTED")
end

function on_update(dt)

    local vx = 0
    local old_vx, vy = entity:get_velocity()

    if input.is_down("A") then
        vx = -speed
    end

    if input.is_down("D") then
        vx = speed
    end

    entity:set_velocity(vx, vy)

    if input.is_pressed("SPACE") then
        if entity:is_grounded() then
            entity:jump(jump_force)
        end
    end

end
