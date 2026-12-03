-- Sistema solar. Guarda este archivo y el juego lo recarga solo (o F9).
-- Cargado desde main.lua con:   dofile("Scripts/solar.lua")

physics.set_g(1.0)

-- Estrella y planeta (órbita circular exacta, no se desvía nunca)
sun    = physics.add_planet(0, 0, 0, 20, 150000)       -- x,y,z, radio, masa
planet = physics.add_planet(0, 0, 0, 5, 3000)
physics.set_on_rails(planet, sun, 400)                 -- radio de órbita (periodo = el físico real)

moon   = physics.add_planet(0, 0, 0, 1, 1)
physics.set_on_rails(moon, planet, 30, 10)             -- radio 30, periodo 10 s

-- Mundo de ejemplo con física completa: una roca simulada en órbita alrededor del planeta
rock = physics.add_body(0, 0, 0, 1.5, 20)
physics.place_in_orbit(rock, planet, 12, 1.0)   -- órbita interior: estable (a 26+ la barre la luna, a 40+ escapa por el sol)

function on_load()
    -- Nave en órbita circular a 15 u sobre la superficie del planeta.
    -- Fase PI = lado del planeta que mira al sol (menor velocidad absoluta).
    physics.orbit_ship(planet, 15, math.pi)

    -- La órbita necesita velocidad absoluta (~20-32 u/s) y SIN rozamiento:
    -- si la nave se frena sola o se queda sin velocidad máxima, la órbita se rompe.
     tune.AIR_DRAG = 1.0     -- descomenta: sin inercia espacial
     tune.MAX_SPEED = 80     -- descomenta si tu MAX_SPEED actual es menor que ~35
end

-- Ejemplo de HUD orbital: cuerpo más cercano y velocidad circular necesaria
function on_draw_hud()
    local x, y, z = ship.position()
    local id, dist = physics.nearest(x, y, z)
    if id then
        local r = dist + physics.radius(id)
        draw.text(string.format("Cuerpo %d   altitud %.0f   v circular %.1f   v escape %.1f",
            id, dist, physics.circular_speed(id, r), physics.escape_speed(id, r)), 20, 460, 20, 120, 220, 255)
    end
end
