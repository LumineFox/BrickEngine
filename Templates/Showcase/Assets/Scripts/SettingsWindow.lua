-- =============================================================================
--  SettingsWindow.lua  -  Window Popup demo, WINDOW scene side.
--
--  Lives in Assets/Scenes/SettingsWindow.scene: the scene the "Settings Window"
--  brick's Window Popup plays in its own desktop window. This scene has its own
--  camera, light, a preview cube and a UI layer with sliders.
--
--  Values go to the main scene through GameData (the main scene's SettingsLink.lua
--  applies them). Save writes them to Saves/settings.json for next time.
-- =============================================================================

local P = "Settings/Panel/"    -- UI paths: layer "Settings", panel "Panel"

function Start()
    -- start at the current values
    UI.SetValue(P .. "Volume", GameData.Get("volume", 1.0))
    UI.SetValue(P .. "Spin", GameData.Get("spinSpeed", 90))
    UI.SetOn(P .. "Fog", GameData.Get("fog", false))

    -- every change goes straight to the main scene (through GameData)
    UI.OnValueChanged(P .. "Volume", function(v) GameData.Set("volume", v) end)
    UI.OnValueChanged(P .. "Spin",   function(v) GameData.Set("spinSpeed", v) end)
    UI.OnValueChanged(P .. "Fog",    function(v) GameData.Set("fog", v > 0.5) end)

    UI.OnClick(P .. "Save", function()
        GameData.SaveToFile("Saves/settings.json")
        UI.SetText(P .. "Save", "Saved!")
        Timers.After(1.0, function() UI.SetText(P .. "Save", "Save") end)
    end)
    UI.OnClick(P .. "Close", function() Popups.CloseThisWindow() end)
end

function Update(dt)
    UI.SetText(P .. "VolumeLabel", string.format("Volume   %d%%", math.floor(UI.GetValue(P .. "Volume") * 100 + 0.5)))
    UI.SetText(P .. "SpinLabel",   string.format("Spin speed   %d deg/s", math.floor(UI.GetValue(P .. "Spin") + 0.5)))

    -- this window's own preview cube spins at the chosen speed too
    local preview = Bricks.Find("Preview")
    if preview then Comps.SetField(preview, "Spinner", "Degrees Per Second", vec3(0, GameData.Get("spinSpeed", 90), 0)) end
end
