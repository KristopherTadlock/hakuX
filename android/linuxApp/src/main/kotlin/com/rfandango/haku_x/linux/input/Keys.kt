package com.rfandango.haku_x.linux.input

import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.input.key.Key

/** Where a press goes (Shell.kt); an interface for the tests. */
internal interface KeyTarget {
  /** The controller settings' capture: true: it takes everything the pad sends. */
  fun raw(pad: Int, button: Int, down: Boolean): Boolean

  fun key(key: Key, down: Boolean): Boolean

  fun moveFocus(direction: FocusDirection)

  fun back()

  /** The on-screen keyboard again, on the text field that has the focus; false: none has. */
  fun showKeyboard(): Boolean
}

/**
 * Presses of gamepads and keyboards as the screens know them from Android: a
 * pad's button is that button's key first, and, when nothing takes that, what
 * Android makes of it: south is OK, east is back, the D-pad and left stick move
 * the focus. Buttons are by position, in SDL's numbers.
 */
internal class Keys(private val to: KeyTarget) {
  private val directions = PadKeys(::direction)
  private val triggers = HashMap<Pair<Int, Int>, Boolean>()

  /** Buttons the capture took: it gets their end too, and nothing else does. */
  private val captured = HashSet<Pair<Int, Int>>()

  fun button(pad: Int, button: Int, down: Boolean, now: Long) {
    val id = pad to button
    if (to.raw(pad, button, down)) {
      if (down) captured += id else captured -= id
      return
    }
    if (!down && captured.remove(id)) return
    val dir = DPAD[button]
    if (dir != null) directions.dpad(pad, dir, down, now) else press(button, down)
  }

  /** An axis the capture has not taken. */
  fun axis(pad: Int, axis: Int, value: Int, now: Long) {
    when (axis) {
      0, 1 -> directions.stick(pad, axis, value, now)
      4, 5 -> {
        val id = pad to axis
        val was = triggers[id] == true
        val down = value > if (was) PadKeys.RELEASE else PadKeys.PRESS
        if (down == was) return
        triggers[id] = down
        to.key(if (axis == 4) Key.ButtonL2 else Key.ButtonR2, down)
      }
    }
  }

  fun gone(pad: Int, now: Long) {
    directions.gone(pad, now)
    triggers.keys.removeAll { it.first == pad }
    captured.removeAll { it.first == pad }
  }

  fun nextIn(now: Long) = directions.nextIn(now)

  fun repeat(now: Long) = directions.repeat(now)

  /** A keyboard's key; false: not one the screens know. */
  fun keyboard(sym: Int, down: Boolean): Boolean {
    val dir = ARROWS[sym]
    when {
      dir != null -> direction(dir, down)
      sym == ESCAPE || sym == AC_BACK -> if (down) back()
      else -> to.key(KEYBOARD[sym] ?: return false, down)
    }
    return true
  }

  private fun press(button: Int, down: Boolean) {
    val key = BUTTONS[button] ?: return
    if (to.key(key, down)) return
    when (button) {
      SOUTH -> if (!to.key(Key.DirectionCenter, down) && down) to.showKeyboard()
      EAST -> if (down) back()
    }
  }

  private fun back() {
    // a dialog or menu on top closes by this one
    if (!to.key(Key.Escape, true)) to.back()
    to.key(Key.Escape, false)
  }

  private fun direction(dir: Move, down: Boolean) {
    val (key, focus) = when (dir) {
      Move.UP -> Key.DirectionUp to FocusDirection.Up
      Move.DOWN -> Key.DirectionDown to FocusDirection.Down
      Move.LEFT -> Key.DirectionLeft to FocusDirection.Left
      Move.RIGHT -> Key.DirectionRight to FocusDirection.Right
    }
    if (!to.key(key, down) && down) to.moveFocus(focus)
  }

  companion object {
    const val SOUTH = 0
    const val EAST = 1

    private const val ESCAPE = 27
    private const val AC_BACK = 0x4000010E
    const val RETURN = 13
    const val KEYPAD_ENTER = 0x40000058

    val DPAD = mapOf(11 to Move.UP, 12 to Move.DOWN, 13 to Move.LEFT, 14 to Move.RIGHT)

    private val BUTTONS = mapOf(
      SOUTH to Key.ButtonA,
      EAST to Key.ButtonB,
      2 to Key.ButtonX,
      3 to Key.ButtonY,
      4 to Key.ButtonSelect,
      5 to Key.ButtonMode,
      6 to Key.ButtonStart,
      7 to Key.ButtonThumbLeft,
      8 to Key.ButtonThumbRight,
      9 to Key.ButtonL1,
      10 to Key.ButtonR1,
    )

    private val ARROWS = mapOf(
      0x40000052 to Move.UP, 0x40000051 to Move.DOWN, 0x40000050 to Move.LEFT, 0x4000004F to Move.RIGHT,
    )

    private val KEYBOARD = mapOf(
      RETURN to Key.Enter,
      KEYPAD_ENTER to Key.NumPadEnter,
      8 to Key.Backspace,
      9 to Key.Tab,
      127 to Key.Delete,
      0x4000004A to Key.MoveHome,
      0x4000004D to Key.MoveEnd,
      0x4000004B to Key.PageUp,
      0x4000004E to Key.PageDown,
    )
  }
}
