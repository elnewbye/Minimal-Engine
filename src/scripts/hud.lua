-- hud.lua
local reticle = -1

function hud_init()
    reticle = hud.find("reticle")
    hud.set_float("uCurvature", 0.11)
end

function hud_draw()
    local t = ship.telemetry()

    -- Paralaje de la mira holográfica según velocidad angular RCS
    hud.set_offset(reticle, -t.ang_vel_y * 18.0, t.ang_vel_x * 18.0)

    -- Uniforms hacia los shaders configurados en Configs/hud.cfg
    hud.set_float("uHeat",      t.heat)
    hud.set_float("uRwrLock",   t.rwr_lock)
    hud.set_float("uRcsHealth", t.rcs)
    hud.set_float("uHijack",    t.hijack)
    hud.set_float("uManeuver",  t.maneuver_active and 1.0 or 0.0)
    hud.draw()

    -- Indicadores de cabina y combate
    local r, g, b = 0, 117, 44
    if t.rcs <= 0.25 then
        r, g, b = 230, 41, 55
    elseif t.rcs <= 0.5 then
        r, g, b = 255, 161, 0
    end

    draw.text(string.format("RCS %d%%   Kits: %d", math.floor(t.rcs * 100), t.kits), 0, 220, 24, r, g, b)
    draw.text(string.format("Asteroides: %d   Destruidos: %d", world.asteroid_count(), world.kills()), 20, 920, 24, 80, 80, 80)

    if t.maneuver_req then
        if t.maneuver_active then
            draw.text("MODO MANIOBRA", 0, 250, 24, 102, 191, 255)
        else
            draw.text(string.format("MANIOBRA EN ESPERA   vel %.0f / %.0f", t.speed, t.maneuver_cap), 0, 250, 24, 255, 161, 0)
        end
    end
end
