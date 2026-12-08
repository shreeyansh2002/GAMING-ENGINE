
-- Panel Review Adventure: game logic, not engine code.

local speed = 235
local jump = 900
local coins = {}
local score = 0
local totalCoins = 4
local mode = "play"
local spawnX, spawnY = 65, 402

local function refresh()
    hud.set(1, "NOVA2D | COINS " .. score .. " / " .. totalCoins)
    hud.set(2, "A/D or arrows: move | SPACE: jump | R: restart")

    if mode == "win" then
        hud.set(4, "LEVEL COMPLETE! Press R to play again.")
    elseif mode == "lose" then
        hud.set(4, "YOU FELL! Press R to retry.")
    else
        hud.set(4, "Collect the four coins, then reach the flag.")
    end
end

local function reset()
    score = 0
    mode = "play"

    entity:set_position(spawnX, spawnY)
    entity:set_velocity(0, 0)

    for _, c in pairs(coins) do
        scene.set_position(c.id, c.x, c.y)
        c.got = false
    end

    refresh()
end

function on_start()
    input.bind_action("left", "A")
    input.bind_action("right", "D")
    input.bind_action("jump", "SPACE")
    input.bind_action("restart", "R")

    coins = {}

    -- Find all four coins
    for i = 1, totalCoins do
        local name = "Coin " .. i
        local id = scene.find(name)

        if id then
            local x, y = scene.get_position(id)

            coins[name] = {
                id = id,
                x = x,
                y = y,
                got = false
            }

            print("FOUND: " .. name)
        else
            print("ERROR: Missing " .. name)
        end
    end

    reset()

    if not audio.music("music.wav", 0.18, true) then
        print("Background audio unavailable; gameplay continues")
    end
end

function on_update(dt)
    if input.is_action_pressed("restart") then
        reset()
        return
    end

    local x, y = entity:get_position()
    local _, vy = entity:get_velocity()

    if mode ~= "play" then
        entity:set_velocity(0, vy)
        return
    end

    -- Check whether player has fallen
    if y > 650 or x < -160 or x > 1100 then
        mode = "lose"
        entity:set_velocity(0, 0)
        audio.play("lose.wav", 0.5)
        refresh()
        return
    end

    local vx = 0

    if input.is_action_down("left") or input.is_down("LEFT") then
        vx = vx - speed
    end

    if input.is_action_down("right") or input.is_down("RIGHT") then
        vx = vx + speed
    end

    entity:set_velocity(vx, vy)

    if input.is_action_pressed("jump") and entity:is_grounded() then
        entity:jump(jump)
        audio.play("jump.wav", 0.5)
    end
end

function on_collision_enter(id, name)
    print("Collision detected: " .. tostring(name))

    if mode ~= "play" then
        return
    end

    local c = coins[name]

    if c and not c.got then
        c.got = true
        score = score + 1

        scene.set_position(id, -1000, -1000)
        audio.play("coin.wav", 0.65)

        print("Collected: " .. name)
        print("Total coins: " .. score)

        refresh()
    end
end

function on_collision_stay(id, name)
    if name == "Finish" and score == totalCoins and mode == "play" then
        mode = "win"
        audio.play("win.wav", 0.6)
        refresh()
    end
end
