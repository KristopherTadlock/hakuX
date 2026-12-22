package com.rfandango.haku_x.linux.input

import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.input.key.Key
import kotlin.test.Test
import kotlin.test.assertEquals

class KeysTest {
  private val seen = ArrayList<String>()
  private var taken = emptySet<Key>()
  private var capture = false
  private var field = false

  private val keys = Keys(object : KeyTarget {
    override fun raw(pad: Int, button: Int, down: Boolean): Boolean {
      if (capture) seen += "raw $button $down"
      return capture
    }

    override fun key(key: Key, down: Boolean): Boolean {
      if (key in taken) seen += "$key $down"
      return key in taken
    }

    override fun moveFocus(direction: FocusDirection) {
      seen += "focus $direction"
    }

    override fun back() {
      seen += "back"
    }

    override fun showKeyboard(): Boolean {
      seen += "keyboard"
      return field
    }
  })

  private fun seen(vararg expected: String) {
    assertEquals(expected.toList(), seen)
    seen.clear()
  }

  private fun press(button: Int) {
    keys.button(1, button, true, 0)
    keys.button(1, button, false, 50)
  }

  @Test
  fun southIsOkUnlessTheScreenTakesTheButtonItself() {
    taken = setOf(Key.DirectionCenter)
    press(Keys.SOUTH)
    seen("${Key.DirectionCenter} true", "${Key.DirectionCenter} false")
    taken = setOf(Key.ButtonA, Key.DirectionCenter)
    press(Keys.SOUTH)
    seen("${Key.ButtonA} true", "${Key.ButtonA} false")
  }

  @Test
  fun southOnATextFieldBringsTheKeyboardBack() {
    press(Keys.SOUTH)
    seen("keyboard")
  }

  @Test
  fun eastIsBackOnceAPress() {
    press(Keys.EAST)
    seen("back")
  }

  @Test
  fun aDialogTakesTheBackBeforeTheScreen() {
    taken = setOf(Key.Escape)
    press(Keys.EAST)
    seen("${Key.Escape} true", "${Key.Escape} false")
  }

  @Test
  fun theDpadMovesTheFocusUnlessTheKeyIsTaken() {
    press(12)
    seen("focus ${FocusDirection.Down}")
    taken = setOf(Key.DirectionDown)
    press(12)
    seen("${Key.DirectionDown} true", "${Key.DirectionDown} false")
  }

  @Test
  fun aCapturedPressDoesNothingElseEvenWhenTheCaptureEndsBeforeItsRelease() {
    capture = true
    keys.button(1, Keys.EAST, true, 0)
    capture = false
    taken = setOf(Key.ButtonB)
    keys.button(1, Keys.EAST, false, 50)
    seen("raw 1 true")
    press(Keys.EAST)
    seen("${Key.ButtonB} true", "${Key.ButtonB} false")
  }

  @Test
  fun aTriggerIsOnePress() {
    taken = setOf(Key.ButtonL2)
    for (v in listOf(0, 9000, 20000, 32767, 15000, 0)) keys.axis(1, 4, v, 0)
    seen("${Key.ButtonL2} true", "${Key.ButtonL2} false")
  }
}
