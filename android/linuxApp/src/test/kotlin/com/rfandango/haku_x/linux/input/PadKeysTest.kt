package com.rfandango.haku_x.linux.input

import kotlin.test.Test
import kotlin.test.assertEquals

class PadKeysTest {
  private val seen = ArrayList<String>()
  private val keys = PadKeys { move, down -> seen += (if (down) "+" else "-") + move }

  private fun seen(vararg expected: String) {
    assertEquals(expected.toList(), seen)
    seen.clear()
  }

  @Test
  fun aHeldDirectionRepeatsAfterADelayAndStopsWhenLetGo() {
    keys.dpad(1, Move.DOWN, true, 0)
    seen("+DOWN")
    keys.repeat(PadKeys.REPEAT_DELAY_MS - 1)
    seen()
    keys.repeat(PadKeys.REPEAT_DELAY_MS)
    seen("+DOWN")
    assertEquals(PadKeys.REPEAT_MS, keys.nextIn(PadKeys.REPEAT_DELAY_MS))
    keys.dpad(1, Move.DOWN, false, 500)
    seen("-DOWN")
    assertEquals(null, keys.nextIn(500))
  }

  @Test
  fun aSlowFrameBringsOneRepeatNotABurst() {
    keys.dpad(1, Move.DOWN, true, 0)
    seen.clear()
    keys.repeat(5000)
    keys.repeat(5001)
    seen("+DOWN")
  }

  @Test
  fun aStickNearItsThresholdDoesNotFlutter() {
    keys.stick(1, 1, PadKeys.PRESS + 1, 0)
    keys.stick(1, 1, PadKeys.PRESS - 1000, 1)
    keys.stick(1, 1, PadKeys.PRESS + 1, 2)
    seen("+DOWN")
    keys.stick(1, 1, PadKeys.RELEASE - 1, 3)
    seen("-DOWN")
  }

  @Test
  fun aCrookedPushStaysInItsDirection() {
    keys.stick(1, 0, 30000, 0)
    keys.stick(1, 1, 31000, 1)
    seen("+RIGHT")
  }

  @Test
  fun rollingTheThumbOverTheDpadChangesDirection() {
    keys.dpad(1, Move.DOWN, true, 0)
    keys.dpad(1, Move.RIGHT, true, 10)
    keys.dpad(1, Move.DOWN, false, 20)
    seen("+DOWN", "-DOWN", "+RIGHT")
  }

  @Test
  fun aPadUnpluggedWhileHeldLetsGo() {
    keys.dpad(1, Move.UP, true, 0)
    keys.gone(1, 10)
    seen("+UP", "-UP")
  }
}
