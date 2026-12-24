-- =============================================================================
--  GPUInfo.lua  -  shows which graphics API and graphics card the game runs on.
--
--  Put it on any brick and set "Text Element" to a UI Text (Layer/Element, the
--  same path UI.SetText uses). It writes something like:
--
--      Running on  OpenGL 4.6
--      NVIDIA GeForce RTX 4050 Laptop GPU
--
--  and prints the full details (API, card, type, driver) to the Logs once.
--  The answer comes from the graphics device the engine is really drawing with,
--  so when the game runs on Vulkan this says Vulkan by itself.
--
--  Works on its own: it only needs the GPU and UI tables (Brickgamelibs).
-- =============================================================================

-- Inspector fields (saved with the scene)
props = {
    textElement = "Settings/GPU Info",   -- UI Text to write into (empty = only print to the Logs)
    showDriver  = false,                 -- add a line with the driver version
}

function Start()
    local text = "Running on  " .. GPU.Version() .. "\n" .. GPU.Name()
    if GPU.Type() ~= "" then text = text .. "  (" .. GPU.Type() .. ")" end
    if props.showDriver and GPU.Driver() ~= "" then text = text .. "\n" .. GPU.Driver() end

    if props.textElement ~= "" then UI.SetText(props.textElement, text) end

    local details = "Graphics: " .. GPU.Summary()
    if GPU.Type() ~= "" then details = details .. " (" .. GPU.Type() .. ")" end
    if GPU.Driver() ~= "" then details = details .. ", driver " .. GPU.Driver() end
    print(details)
end
