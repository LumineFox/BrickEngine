-- =============================================================================
--  PokeWall.lua  -  Poke panel station: buttons on a wall, pressed with a fingertip.
--  Each wall button (an Interactive Button) sets the colour of the room's ceiling light.
-- =============================================================================
props = {
    light = BrickRef(),               -- the ceiling light
    color = color(1, 1, 1),
}

function OnPressed()
    Sounds.Play(brick)
    if props.light.valid then Comps.SetField(props.light, "Light", "Color", props.color) end
end
