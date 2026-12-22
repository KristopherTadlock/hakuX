package com.rfandango.haku_x.data

import com.rfandango.haku_x.platform.PadDevice
import org.junit.Assert.assertEquals
import org.junit.Test

/** Who plays as whom (Controllers.Config.assign), as native/app/pad_slots.h does it. */
class AssignTest {
  private class Pad(override val id: Int, override val builtin: Boolean = false, override val player: Int? = null) : PadDevice {
    override val name = "Pad $id"
    override val modelKey = "m:$id"
    override val unitKey = "u:$id"
    override fun defaults() = PadProfile(emptyMap())
  }

  private fun assign(slots: List<PlayerSlot>, vararg pads: Pad) = Controllers.Config(slots).assign(pads.toList())
  private val auto = List(4) { PlayerSlot() }
  private fun chosen(id: Int) = PlayerSlot(PlayerSlot.DEVICE, "u:$id", "Pad $id")

  @Test fun inOrder() = assertEquals(mapOf(5 to 0, 7 to 1), assign(auto, Pad(5), Pad(7)))

  @Test fun chosenFirst() =
    assertEquals(mapOf(7 to 0, 5 to 1), assign(listOf(chosen(7)) + auto.drop(1), Pad(5), Pad(7)))

  /** A player whose controller is away waits for it; one that is off has none. */
  @Test fun awayAndOffStayEmpty() =
    assertEquals(mapOf(5 to 2, 7 to 3), assign(listOf(chosen(9), PlayerSlot(PlayerSlot.OFF), PlayerSlot(), PlayerSlot()), Pad(5), Pad(7), Pad(8)))

  @Test fun builtInFirst() = assertEquals(mapOf(7 to 0, 5 to 1), assign(auto, Pad(5), Pad(7, builtin = true)))

  @Test fun systemsNumbers() =
    assertEquals(mapOf(1 to 2, 2 to 1, 3 to 0), assign(auto, Pad(1, player = 2), Pad(2, player = 1), Pad(3)))

  /** Two of one number: the second takes what's left. */
  @Test fun numberTaken() = assertEquals(mapOf(1 to 1, 2 to 0), assign(auto, Pad(1, player = 1), Pad(2, player = 1)))

  @Test fun pluggedIn() {
    val c = Controllers.Config(listOf(PlayerSlot(), PlayerSlot(), chosen(9), PlayerSlot()))
    assertEquals(0b0001, c.padMask(emptyList()))   // player 1 always
    assertEquals(0b0111, c.padMask(listOf(Pad(1), Pad(9), Pad(2))))
  }
}
