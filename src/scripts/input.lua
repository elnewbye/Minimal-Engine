-- input.lua
function input_init(force_reset)
  if not force_reset and input.load() then
    return
  end

  input.clear()
  input.set_param("stick_deadzone", 0.1)
  input.set_param("trigger_deadzone", -0.9)

  -- Acciones
  input.define("thrust",         "axis")
  input.define("roll",           "axis")
  input.define("rcs_yaw",        "axis")
  input.define("rcs_pitch",      "axis")
  input.define("aim_x",          "axis")
  input.define("aim_y",          "axis")
  input.define("yaw_lt",         "axis")
  input.define("yaw_rt",         "axis")

  input.define("boost",          "hold")
  input.define("brake",          "hold")
  input.define("fire_primary",   "hold")
  input.define("fire_secondary", "hold")
  input.define("repair",         "press")
  input.define("interact",       "press")
  input.define("maneuver",       "press")

  -- Teclado y mouse
  input.bind_key("thrust",    "W", "S")
  input.bind_key("roll",      "Q", "E")
  input.bind_key("rcs_yaw",   "A", "D")
  input.bind_key("rcs_pitch", "LEFT_SHIFT", "LEFT_CONTROL")
  input.bind_key("boost",     "LEFT_ALT")
  input.bind_key("brake",     "SPACE")
  input.bind_key("repair",    "F")
  input.bind_key("interact",  "C")
  input.bind_key("maneuver",  "TAB")

  input.bind_mouse("fire_primary",   0)
  input.bind_mouse("fire_secondary", 1)

  -- Gamepad
  input.bind_pad_axis("thrust", "LEFT_Y", -1.0, false)
  input.bind_pad_axis("roll",   "LEFT_X", -1.0, false)
  input.bind_pad_axis("aim_x",  "RIGHT_X", 1.0, false)
  input.bind_pad_axis("aim_y",  "RIGHT_Y", 1.0, false)
  input.bind_pad_axis("yaw_lt", "LEFT_TRIGGER",  1.0, true)
  input.bind_pad_axis("yaw_rt", "RIGHT_TRIGGER", 1.0, true)

  input.bind_pad_btn("boost",          "LEFT_TRIGGER_1")
  input.bind_pad_btn("brake",          "RIGHT_FACE_LEFT")
  input.bind_pad_btn("fire_primary",   "RIGHT_TRIGGER_1")
  input.bind_pad_btn("fire_secondary", "RIGHT_FACE_UP")
  input.bind_pad_btn("repair",         "RIGHT_FACE_RIGHT")
  input.bind_pad_btn("interact",       "RIGHT_FACE_DOWN")
  input.bind_pad_btn("maneuver",       "LEFT_FACE_UP")

  input.save()
end

function rebind_key(accion, tecla_pos, tecla_neg)
  input.bind_key(accion, tecla_pos, tecla_neg)
  input.save()
end
