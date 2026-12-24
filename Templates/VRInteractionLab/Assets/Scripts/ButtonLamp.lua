-- =============================================================================
--  ButtonLamp.lua  -  Button panel station: a button lights its lamp.
--  Goes on a brick with an Interactive Button (Add Component > VR). Press it with a
--  fingertip in VR, or click it in desktop mode.
--    Momentary button: the lamp is on while you hold the button down.
--    Toggle button:    each press turns the lamp on or off.
-- =============================================================================
props = {
    lamp  = BrickRef(),               -- the lamp (a sphere with a Light child)
    color = color(1.0, 0.3, 0.2),
}

local function SetLamp(on)
    if not props.lamp.valid then return end
    local glow = on and props.color or color(0.05, 0.05, 0.05)
    Materials.SetColor(props.lamp, glow, "u_EmissionColor")
    for _, child in ipairs(Transforms.GetChildren(props.lamp)) do   -- its light
        Comps.SetField(child, "Light", "Intensity", on and 2.5 or 0)
    end
end

function Start()   SetLamp(false) end
function OnPressed()  Sounds.Play(brick) end                -- the click (the Sound on this brick)
function OnReleased() end

-- a Momentary button follows "On"; a Toggle button flips it on every press
function Update(dt)
    SetLamp(Comps.GetField(brick, "InteractiveButton", "On"))
end
