-- scripts/testbed_gen.lua
function on_generate_level(seed)
    noise.seed(seed)

    -- Zona de terreno procedural (16x16 bloques estáticos a la derecha del mapa)
    for x = 10, 26 do
        for z = -8, 8 do
            local n = noise.fbm2d(x * 0.12, z * 0.12, 3, 2.0, 0.5)
            local height = math.max(0.5, (n + 1.0) * 3.0)

            -- Añade bloque estático al LevelLoader antes de construir los chunks GPU
            level.add_static_box(
                x * 1.5,
                (height * 0.5) - 0.5,
                z * 1.5,
                1.5, height, 1.5,
                "#4C566A",
                "roca"
            )
        end
    end
end
