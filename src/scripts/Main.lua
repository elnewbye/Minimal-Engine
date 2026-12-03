-- Main.lua
dofile("scripts/audio.lua")
dofile("scripts/hud.lua")
dofile("scripts/input.lua")

local combo = 0
local last_kill = -100
local calor_actual = 0.0

function on_load()
  hud_init()
  input_init()
  print("Audio, HUD e Input cargados")
end

function on_update(dt)
  if input.key_pressed("T") then
    ship.set_velocity(0, 0, 0)
  end

  if input.key_pressed("Y") then
    local x, y, z    = ship.position()
    local fx, fy, fz = ship.forward()
    world.spawn_asteroid(x + fx * 60, y + fy * 60, z + fz * 60, 5, -fx * 6, -fy * 6, -fz * 6)
  end

  if input.key_pressed("H") then
    ship.set_kits(ship.kits() + 1)
  end

  if ship.rcs() < 1.0 then
    ship.repair(0.01 * dt)
  end

  local acelerando = input.key_down("W") or input.key_down("LEFT_SHIFT")
  if acelerando then
    local tasa = input.key_down("LEFT_SHIFT") and 0.45 or 0.20
    calor_actual = math.min(1.0, calor_actual + tasa * dt)
  else
    calor_actual = math.max(0.0, calor_actual - 0.30 * dt)
  end
  audio_update_heat(calor_actual)

  audio.muffle(1.0 - ship.rcs())
end

function on_fire()
  audio_on_fire()
  calor_actual = math.min(1.0, calor_actual + 0.08)

  if combo >= 5 then
    ship.set_ammo(99)
  end
end

function on_asteroid_destroyed(radius, x, y, z)
  if world.time() - last_kill < 3 then
    combo = combo + 1
  else
    combo = 1
  end
  last_kill = world.time()

  if radius > 5 then
    ship.repair(0.1)
  end
end

function on_hit(amount)
  combo = 0
end

function on_draw_hud()
  hud_draw(calor_actual)

  if combo > 1 and world.time() - last_kill < 3 then
    draw.text("COMBO x" .. combo, 20, 120, 32, 255, 200, 0)
  end
end
