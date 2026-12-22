package com.rfandango.haku_x.platform

import android.content.Context
import android.hardware.input.InputManager
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.PadProfile
import com.rfandango.haku_x.data.PadState
import com.rfandango.haku_x.data.XInput

/**
 * An InputDevice as the shared code's controller.
 *
 * Android's descriptor tells units apart only when they report a unique id
 * (Bluetooth); identical wired controllers get it by the order they were
 * connected in, so a mapping of one unit can move to the other.
 */
class AndroidPad(val device: InputDevice) : PadDevice {
  override val id get() = device.id
  override val name get() = device.name.orEmpty()
  override val modelKey get() = "m:%04x:%04x:%s".format(device.vendorId, device.productId, name)
  override val unitKey get() = "u:${device.descriptor}"
  override fun defaults() = AndroidPads.defaults(device)
}

/** Android's controllers. */
class AndroidPads(private val context: Context) : PadDevices {
  override fun connected(): List<AndroidPad> =
    InputDevice.getDeviceIds().toList().mapNotNull { InputDevice.getDevice(it) }.filter { isGameController(it) }.map(::AndroidPad)

  override fun listen(onChange: () -> Unit): () -> Unit {
    val im = context.getSystemService(Context.INPUT_SERVICE) as InputManager
    val l = object : InputManager.InputDeviceListener {
      override fun onInputDeviceAdded(id: Int) = onChange()
      override fun onInputDeviceRemoved(id: Int) = onChange()
      override fun onInputDeviceChanged(id: Int) = onChange()
    }
    im.registerInputDeviceListener(l, null)
    return { im.unregisterInputDeviceListener(l) }
  }

  override fun defaults() = defaults(null)

  /** A binding as the settings show it. */
  override fun label(b: Binding): String = when (b) {
    is Binding.Key -> KeyEvent.keyCodeToString(b.code).removePrefix("KEYCODE_").replace("BUTTON_", "")
    is Binding.Axis -> MotionEvent.axisToString(b.axis).removePrefix("AXIS_") + if (b.dir < 0) " −" else " +"
  }

  companion object {
    /**
     * A real controller: gamepad or joystick sources with stick axes. Phones
     * have built-in devices that claim gamepad keys without being one (the
     * Xiaomi 17's uinput-xiaomi reports KEYBOARD | GAMEPAD).
     */
    fun isGameController(d: InputDevice?): Boolean {
      if (d == null || d.isVirtual) return false
      val name = d.name?.lowercase() ?: ""
      if (listOf("accelerometer", "gyroscope", "sensor", "gpio", "uinput").any { it in name }) return false
      val gamepad = (d.sources and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
      val joystick = (d.sources and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
      if (!gamepad && !joystick) return false
      return d.getMotionRange(MotionEvent.AXIS_X) != null && d.getMotionRange(MotionEvent.AXIS_Y) != null
    }

    /**
     * A controller's mapping when none is saved: Android's standard gamepad
     * keys, and the axes the device has. The right stick is Z / RZ on most
     * Android controllers (the RP5's own), RX / RY on others; the triggers
     * LTRIGGER / RTRIGGER, else BRAKE / GAS; the d-pad a hat or keys. As the
     * SDL gamepad the core read before: the shoulders are white and black.
     * Back is the select button, and the back key only on a controller without
     * one (whose select sends it): a controller with both (the RP5's own Back,
     * beside its select) keeps its back key for the menu (NativeCoreActivity).
     */
    fun defaults(d: InputDevice?): PadProfile {
      fun has(axis: Int) = d?.getMotionRange(axis) != null
      fun signed(axis: Int) = (d?.getMotionRange(axis)?.min ?: 0f) < 0f
      val (rsx, rsy) = when {
        has(MotionEvent.AXIS_Z) && has(MotionEvent.AXIS_RZ) && signed(MotionEvent.AXIS_Z) ->
          MotionEvent.AXIS_Z to MotionEvent.AXIS_RZ
        else -> MotionEvent.AXIS_RX to MotionEvent.AXIS_RY
      }
      fun trigger(main: Int, alt: Int, key: Int): List<Binding> = buildList {
        when {
          has(main) -> add(Binding.Axis(main, 1))
          has(alt) -> add(Binding.Axis(alt, 1))
        }
        add(Binding.Key(key))
      }
      fun key(vararg codes: Int) = codes.map { Binding.Key(it) }
      val hat = has(MotionEvent.AXIS_HAT_X)
      val select = d?.hasKeys(KeyEvent.KEYCODE_BUTTON_SELECT)?.firstOrNull() == true
      fun dpad(axis: Int, dir: Int, code: Int) =
        if (hat) listOf(Binding.Axis(axis, dir), Binding.Key(code)) else key(code)
      return PadProfile(
        mapOf(
          XInput.A to key(KeyEvent.KEYCODE_BUTTON_A),
          XInput.B to key(KeyEvent.KEYCODE_BUTTON_B),
          XInput.X to key(KeyEvent.KEYCODE_BUTTON_X),
          XInput.Y to key(KeyEvent.KEYCODE_BUTTON_Y),
          XInput.BLACK to key(KeyEvent.KEYCODE_BUTTON_R1),
          XInput.WHITE to key(KeyEvent.KEYCODE_BUTTON_L1),
          XInput.START to key(KeyEvent.KEYCODE_BUTTON_START),
          XInput.BACK to if (select) key(KeyEvent.KEYCODE_BUTTON_SELECT)
                         else key(KeyEvent.KEYCODE_BUTTON_SELECT, KeyEvent.KEYCODE_BACK),
          XInput.LTHUMB to key(KeyEvent.KEYCODE_BUTTON_THUMBL),
          XInput.RTHUMB to key(KeyEvent.KEYCODE_BUTTON_THUMBR),
          XInput.DPAD_UP to dpad(MotionEvent.AXIS_HAT_Y, -1, KeyEvent.KEYCODE_DPAD_UP),
          XInput.DPAD_DOWN to dpad(MotionEvent.AXIS_HAT_Y, 1, KeyEvent.KEYCODE_DPAD_DOWN),
          XInput.DPAD_LEFT to dpad(MotionEvent.AXIS_HAT_X, -1, KeyEvent.KEYCODE_DPAD_LEFT),
          XInput.DPAD_RIGHT to dpad(MotionEvent.AXIS_HAT_X, 1, KeyEvent.KEYCODE_DPAD_RIGHT),
          XInput.LT to trigger(MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_BRAKE, KeyEvent.KEYCODE_BUTTON_L2),
          XInput.RT to trigger(MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_GAS, KeyEvent.KEYCODE_BUTTON_R2),
          /* Android's Y axes point down, the Duke's up */
          XInput.LS_X to listOf(Binding.Axis(MotionEvent.AXIS_X, 1)),
          XInput.LS_Y to listOf(Binding.Axis(MotionEvent.AXIS_Y, -1)),
          XInput.RS_X to listOf(Binding.Axis(rsx, 1)),
          XInput.RS_Y to listOf(Binding.Axis(rsy, -1)),
        ),
      )
    }
  }
}

/** A key down or up: the state changed (a repeat does not). */
fun PadState.onKey(e: KeyEvent): Boolean = when (e.action) {
  KeyEvent.ACTION_DOWN -> onKey(e.keyCode, true)
  KeyEvent.ACTION_UP -> onKey(e.keyCode, false)
  else -> false
}

fun PadState.onMotion(e: MotionEvent) = onMotion { e.getAxisValue(it) }
