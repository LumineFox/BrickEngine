-- =============================================================================
--  BatteryMachine.lua  -  Battery machine station: put the battery in its slot.
--  Goes on the slot (a Snap Receiver with Tag "Battery"). Carry the battery (Grabbable +
--  Snapper) to the slot: a see-through copy shows where it goes; let go and it clicks in.
--  The machine runs while the battery is in. Pull the battery out to stop it.
-- =============================================================================
props = {
    fan    = BrickRef(),              -- spins while powered
    status = BrickRef(),              -- the status light: red = off, green = on
}

local powered = false
local speed = 0

local function Show()
    if props.status.valid then
        Materials.SetColor(props.status, powered and color(0.2, 1.0, 0.3) or color(1.0, 0.15, 0.1), "u_EmissionColor")
    end
end

function Start() Show() end

function OnSnapped(battery)
    powered = true
    print("Machine on - " .. battery.name .. " is in")
    Show()
end

function OnUnsnapped(battery)
    powered = false
    print("Machine off")
    Show()
end

function Update(dt)
    -- the fan speeds up and slows down smoothly
    speed = Mathf.Lerp(speed, powered and 540 or 0, dt * 2)
    if props.fan.valid then
        local r = props.fan:GetLocalRotation()
        props.fan:SetLocalRotation(vec3(r.x, r.y + speed * dt, r.z))
    end
end
