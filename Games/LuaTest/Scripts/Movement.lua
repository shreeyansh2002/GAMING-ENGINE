function on_start()
    print("AUTOMATIC MOVEMENT TEST")
end

function on_update(dt)
    entity:move(50 * dt, 0)
end