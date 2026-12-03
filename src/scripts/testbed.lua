-- scripts/testbed.lua
dofile("scripts/audio.lua")

local test_calor = 0.0
local loop_activo = false

function on_init()
    print("[Testbed] Sandbox iniciado correctamente")
end

function on_update(dt)
    if input and input.key_pressed then
        if input.key_pressed("1") then
            audio.play("disparo", 1.0, 1.0)
        end
        if input.key_pressed("2") then
            audio.play("crunch", 0.9, 0.95)
        end
        if input.key_pressed("3") then
            loop_activo = not loop_activo
            if loop_activo then
                test_calor = 0.6
            else
                test_calor = 0.0
            end
            audio_update_heat(test_calor)
        end
    end
end

function on_draw_hud()
    draw.text(
        "SANDBOX TESTBED | WASD: Mover | Q/E: Subir/Bajar | TAB: Cursor | F5: Recargar .lvl | F9: Recargar .lua",
        20, 20, 18, 236, 239, 244
    )
    draw.text(
        string.format("Audio [1: disparo | 2: crunch | 3: loop calor %s]", loop_activo and "ON" or "OFF"),
        20, 46, 18, 255, 200, 0
    )
end
