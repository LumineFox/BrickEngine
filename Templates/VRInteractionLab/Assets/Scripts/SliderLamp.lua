-- =============================================================================
--  SliderLamp.lua  -  Slider desk station: sliders change a lamp.
--  Goes on a Slider knob (Add Component > VR > Slider). Grab the knob and slide it
--  (desktop mode: click and drag it).
--    what = "brightness": the slider sets how bright the lamp is
--    what = "color":      the slider picks the lamp's colour (it has notches: feel the clicks)
-- =============================================================================
props = {
    lamp = BrickRef(),
    what = "brightness",
}

-- hue 0..1 -> a bright colour
local function Hue(h)
    local function f(n) local k = (n + h * 6) % 6; return 1 - math.max(0, math.min(k, 4 - k, 1)) * 0.8 end
    return color(f(5), f(3), f(1))
end

-- Both sliders of one lamp share its brightness + colour. Every script has its own globals, but _G is shared.
local function Shared()
    _G.lampStates = _G.lampStates or {}
    local key = tostring(props.lamp)
    _G.lampStates[key] = _G.lampStates[key] or { brightness = 0.6, hue = 0.0 }
    return _G.lampStates[key]
end

local function Apply(s)
    if not props.lamp.valid then return end
    local c = Hue(s.hue)
    Materials.SetColor(props.lamp, color(c.r * s.brightness, c.g * s.brightness, c.b * s.brightness), "u_EmissionColor")
    for _, light in ipairs(Transforms.GetChildren(props.lamp)) do
        Comps.SetField(light, "Light", "Color", c)
        Comps.SetField(light, "Light", "Intensity", s.brightness * 3)
    end
end

local function Set(value)
    local s = Shared()
    if props.what == "color" then s.hue = value else s.brightness = value end
    Apply(s)
end

function Start()               Set(Comps.GetField(brick, "Slider", "Value")) end
function OnValueChanged(value) Set(value) end
function OnNotch(index)        print("Colour notch " .. index) end
