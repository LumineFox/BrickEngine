-- =============================================================================
--  GrabToy.lua  -  Grab table station: things to pick up, throw and stack.
--  Goes on a brick with a Grabbable + Dynamic Bone. Grip (or pinch with hand tracking) to
--  pick it up, let go while moving to throw it. Desktop mode: hold the left mouse button.
--  Anything that falls off the world comes back to where it started.
-- =============================================================================
local home

function Start() home = brick:GetPosition() end

function OnGrabbed(hand)  Sounds.Play(brick) end
function OnDropped(hand) end

function Update(dt)
    if brick:GetPosition().y < -5 then
        brick:SetPosition(home)
        Bodies.Stop(brick)
    end
end
