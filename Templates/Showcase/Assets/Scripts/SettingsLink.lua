-- =============================================================================
--  SettingsLink.lua  -  Window Popup demo, MAIN scene side.
--
--  This brick has a Window Popup component that plays Assets/Scenes/SettingsWindow.scene
--  in its own desktop window (a second play space). The HUD's "Open Settings" button
--  calls ToggleSettings (its Inspector Event Function).
--
--  The two scenes never touch each other's code: the settings window writes GameData,
--  this script reads it and applies it here. That's all the "wiring" there is.
-- =============================================================================

local lastFog = nil

-- the HUD button's Event Function
function ToggleSettings(buttonName)
    Popups.Toggle(brick)
end

function Start()
    GameData.LoadFromFile("Saves/settings.json")   -- what was saved last time (nothing the first time)
end

function Update(dt)
    local volume = GameData.Get("volume", 1.0)
    local spin   = GameData.Get("spinSpeed", 90)
    local fog    = GameData.Get("fog", false)

    -- apply the settings to bricks in THIS scene
    local spinner = Bricks.Find("Spinning Brick")
    if spinner then Comps.SetField(spinner, "Spinner", "Degrees Per Second", vec3(0, spin, 0)) end
    local tv = Bricks.Find("TV")
    if tv then Sounds.SetVolume(tv, volume) end
    if fog ~= lastFog then                          -- only when it changes (it replaces the scene's fog)
        lastFog = fog
        Scenes.SetFog(fog, vec3(0.62, 0.66, 0.72), 0.045)
    end

    UI.SetText("HUD/Info", string.format("Volume %d%%    Spin %d deg/s    Fog %s",
        math.floor(volume * 100 + 0.5), math.floor(spin + 0.5), fog and "on" or "off"))
    UI.SetText("HUD/Settings", Popups.IsOpen(brick) and "Close Settings" or "Open Settings")
end
