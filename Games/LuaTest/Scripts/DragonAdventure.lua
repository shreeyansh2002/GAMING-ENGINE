
-- NOVA2D DRAGON ADVENTURE

local speed = 235
local jump = 650

-- Player dimensions
local playerW = 85
local playerH = 65

-- Fire configuration
local fireW = 48
local fireH = 24
local fireSpeed = 500
local fireCooldown = 0.35
local fireTimer = 0

-- Mouth alignment
local mouthX = 0.90
local mouthY = 0.40

-- Enemy configuration
local enemyW = 40
local enemyH = 40
local enemySpeed = 45
local patrolDistance = 65
local respawnDelay = 3

local worldWidth = 960
local worldHeight = 540

local score = 0
local alive = true
local direction = 1

local enemies = {}
local fires = {}

local spawnX, spawnY

-- Collision detection
local function overlaps(ax, ay, aw, ah,
                        bx, by, bw, bh)

    return ax < bx + bw
       and ax + aw > bx
       and ay < by + bh
       and ay + ah > by
end

-- Update score and instructions
local function refreshHUD()

    hud.set(1, "DRAGON ADVENTURE | SCORE: " .. score)
    hud.set(2, "A/D: Move | SPACE: Jump | SHIFT: Fire")

    if alive then
        hud.set(3, "Kill enemies and survive!")
    else
        hud.set(3, "GAME OVER! Press R to restart")
    end
end

-- Hide the fire
local function hideFire(f)

    f.active = false
    scene.set_position(f.id, -1000, -1000)

end

-- Respawn enemy on its platform
local function respawnEnemy(e)

    e.active = true
    e.timer = 0
    e.x = e.startX
    e.y = e.startY
    e.direction = 1

    scene.set_position(e.id, e.x, e.y)

end

-- Kill enemy and award points
local function killEnemy(e)

    if not e.active then return end

    e.active = false
    e.timer = respawnDelay

    scene.set_position(e.id, -1000, -1000)

    score = score + 10

    refreshHUD()

    print("Enemy killed! Score: " .. score)

end

-- Game over
local function gameOver()

    alive = false

    entity:set_velocity(0, 0)

    for _, f in ipairs(fires) do
        hideFire(f)
    end

    refreshHUD()

end

-- Restart game
local function reset()

    score = 0
    alive = true
    direction = 1
    fireTimer = 0

    entity:set_position(spawnX, spawnY)
    entity:set_velocity(0, 0)

    for _, e in ipairs(enemies) do
        respawnEnemy(e)
    end

    for _, f in ipairs(fires) do
        hideFire(f)
    end

    refreshHUD()

end

-- Start game
function on_start()

    spawnX, spawnY = entity:get_position()

    enemies = {}
    fires = {}

    -- Register enemies
    for i = 1, 3 do

        local name = "Enemy " .. i
        local id = scene.find(name)

        if id then

            local x, y = scene.get_position(id)

            table.insert(enemies, {
                id = id,
                x = x,
                y = y,
                startX = x,
                startY = y,
                direction = 1,
                active = true,
                timer = 0
            })

            print("FOUND: " .. name)

        else
            print("MISSING: " .. name)
        end
    end

    -- Register fireballs
    for i = 1, 3 do

        local name = "Fire " .. i
        local id = scene.find(name)

        if id then

            table.insert(fires, {
                id = id,
                x = 0,
                y = 0,
                active = false,
                direction = 1
            })

            print("FOUND: " .. name)

        else
            print("MISSING: " .. name)
        end
    end

    reset()

end

-- Shoot fire from mouth
local function shoot()

    if fireTimer > 0 then return end

    local px, py = entity:get_position()

    for _, f in ipairs(fires) do

        if not f.active then

            f.active = true
            f.direction = direction

            -- Align with dragon's mouth
            if direction == 1 then

                f.x = px + playerW * mouthX

            else

                f.x = px + playerW *
                      (1 - mouthX) - fireW

            end

            f.y = py + playerH * mouthY
                  - fireH / 2

            scene.set_position(f.id, f.x, f.y)

            fireTimer = fireCooldown

            print("FIRE!")

            return

        end
    end

end

-- Main game loop
function on_update(dt)

    -- Restart with R
    if input.is_pressed("R") then
        reset()
        return
    end

    if not alive then

        entity:set_position(deathX, deathY)
        entity:set_velocity(0, 0)

        return
    end

    fireTimer = math.max(0, fireTimer - dt)

    local px, py = entity:get_position()
    local _, vy = entity:get_velocity()

    local vx = 0

    -- Player movement
    if input.is_down("A")
       or input.is_down("LEFT") then

        vx = -speed
        direction = -1

    elseif input.is_down("D")
       or input.is_down("RIGHT") then

        vx = speed
        direction = 1

    end

    entity:set_velocity(vx, vy)

    -- Jump
    if input.is_pressed("SPACE")
       and entity:is_grounded() then

        entity:jump(jump)

    end

    -- Fire only when Shift is pressed
    if input.is_pressed("LEFT_SHIFT")
       or input.is_pressed("RIGHT_SHIFT") then

        shoot()

    end

    -- Repeat screen horizontally
    if px > worldWidth then

        px = -playerW
        entity:set_position(px, py)

    elseif px < -playerW then

        px = worldWidth
        entity:set_position(px, py)

    end

    -- Update enemies
    for _, e in ipairs(enemies) do

        if e.active then

            local difficulty = math.min(score * 0.2, 60)

            e.x = e.x + e.direction *
                  (enemySpeed + difficulty) * dt

            -- Patrol left and right
            if e.x >= e.startX + patrolDistance then

                e.x = e.startX + patrolDistance
                e.direction = -1

            elseif e.x <= e.startX - patrolDistance then

                e.x = e.startX - patrolDistance
                e.direction = 1

            end

            scene.set_position(e.id, e.x, e.y)

        else

            -- Respawn countdown
            e.timer = e.timer - dt

            if e.timer <= 0 then
                respawnEnemy(e)
            end

        end
    end

    -- Move fireballs
    for _, f in ipairs(fires) do

        if f.active then

            local oldX = f.x

            f.x = f.x + fireSpeed *
                  f.direction * dt

            scene.set_position(f.id, f.x, f.y)

            -- Swept projectile collision
            local hitX = math.min(oldX, f.x)
            local hitW = fireW + math.abs(f.x - oldX)

            for _, e in ipairs(enemies) do

                if e.active and overlaps(
                    hitX, f.y, hitW, fireH,
                    e.x, e.y, enemyW, enemyH
                ) then

                    killEnemy(e)
                    hideFire(f)

                    break

                end
            end

            -- Hide when outside screen
            if f.active and
               (f.x > worldWidth + 50
                or f.x < -100) then

                hideFire(f)

            end
        end
    end

    -- Enemy touches player
    for _, e in ipairs(enemies) do

        if e.active and overlaps(
            px, py, playerW, playerH,
            e.x, e.y, enemyW, enemyH
        ) then

            deathX, deathY = px, py
            gameOver()

            return

        end
    end

    -- Player falls outside world
    if py > worldHeight + 100 then

        deathX, deathY = px, py
        gameOver()

    end

end
