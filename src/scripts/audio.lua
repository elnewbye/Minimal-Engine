function audio_on_fire()
    local pitchVar = 0.95 + math.random() * 0.1
    audio.play("disparo", 1.0, pitchVar)
    audio.play("crunch",  0.8, pitchVar * 0.9)
end

function audio_update_heat(calor)
    if calor > 0.05 then
        local vol   = math.min(calor, 1.0)
        local pitch = 0.7 + (vol * 0.6)
        audio.loop("calor", vol, pitch)
    else
        audio.loop("calor", 0.0)
    end
end
