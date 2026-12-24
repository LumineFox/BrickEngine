-- ClickOnHit.lua - plays this brick's Sound (Sound Type: Normal, Click.wav) whenever it hits something.
function OnCollisionEnter(other)
    Sounds.Play(brick)
end
