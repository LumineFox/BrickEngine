-- JumpOnKey.lua - press J (in the Game view) to make the brick jump.
-- The jump itself is an animation: the Animator's controller goes Idle -> Jump when the
-- "Jump" trigger fires, and back to Idle when the jump animation ends (exit time).
props = { autoJumpEvery = 3.0 }   -- seconds (0 = only when you press J)

function Start()
    if props.autoJumpEvery > 0 then
        Timers.Every(props.autoJumpEvery, function() Animators.SetTrigger(brick, "Jump") end)
    end
end

function Update(dt)
    if Input.GetKeyDown(Key.J) then
        Animators.SetTrigger(brick, "Jump")
    end
end
