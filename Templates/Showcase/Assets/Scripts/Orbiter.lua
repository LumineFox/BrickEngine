-- =============================================================================
--  Orbiter.lua  -  Example Lua Script: circles around a target brick, glows,
--  and leaves a trail of little cubes.  Press O in the Game view to reverse.
--
--  Every Brickgamelibs table works in Lua (Transforms, Bricks, Materials,
--  Timers, Input ...). 'brick' is the brick this script is on.
--  Save this file while playing and the change shows up right away.
-- =============================================================================

-- Inspector fields (saved with the scene)
props = {
    target    = BrickRef(),          -- what to circle around (drag a brick here)
    radius    = 1.6,
    height    = 2.2,
    speed     = 60.0,                -- degrees per second
    glow      = color(0.2, 0.9, 1.0),
    trail     = true,
}

local angle = 0
local direction = 1

function Start()
    print("Orbiter started on " .. brick.name .. ", circling " .. tostring(props.target))

    -- A trail cube every 0.25 s. Timers belong to this brick: destroy it and they stop.
    Timers.Every(0.25, function()
        if not props.trail then return end
        local cube = Bricks.SpawnShape(Bricks.Cube, brick:GetPosition(), props.glow, false)
        cube:SetUniformScale(0.12)
        cube.name = "Trail"
        Bricks.Destroy(cube, 1.0)
    end)
end

function Update(dt)
    if Input.GetKeyDown(Key.O) then
        direction = -direction
        print("Orbiter: reversed")
    end

    angle = angle + props.speed * direction * dt
    local center = props.target and props.target:GetPosition() or vec3.zero
    local a = angle * Mathf.Deg2Rad
    local pos = center + vec3(math.cos(a) * props.radius, props.height, math.sin(a) * props.radius)
    brick:SetPosition(pos)
    brick:LookAt(center + vec3(0, props.height, 0))

    -- pulse the glow color
    local pulse = 0.65 + 0.35 * math.sin(angle * 0.1)
    MeshRenderers.SetColor(brick, props.glow * pulse)
end
