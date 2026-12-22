package com.rfandango.haku_x.platform

import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.PadProfile
import com.rfandango.haku_x.data.PlayerSlot
import com.rfandango.haku_x.data.XInput
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test

class LinuxPadsTest {
  @get:Rule val home = TestHome()
  private val pads by lazy { home.platform().pads }

  @Test fun keysAsTheGameProgramMakesThem() {
    home.pad(3, "045e", "028e", "Xbox 360\tpad")
    home.pad(12, "054c", "0ce6", "DualSense", uniq = "a0:b1")
    val (a, b) = pads.connected()
    assertEquals(3, a.id)
    assertEquals("Xbox 360 pad", a.name)
    assertEquals("m:045e:028e:Xbox 360 pad", a.modelKey)
    assertEquals("u:045e:028e:Xbox 360 pad", a.unitKey)
    assertEquals("m:054c:0ce6:DualSense", b.modelKey)
    assertEquals("u:054c:0ce6:a0:b1", b.unitKey)
  }

  @Test fun gamepadsAlone() {
    home.pad(0, "0001", "0001", "Keyboard", key = "fffffffffffffffe", abs = "0")
    home.pad(1, "0002", "0002", "Touchscreen", key = "400 0 0 0 0 0", abs = "260800000000003")
    home.pad(2, "0003", "0003", "Joystick", key = "ff00000000 0 0 0 0", abs = "3")
    assertEquals(listOf(2), pads.connected().map { it.id })
  }

  @Test fun thimsysPlayers() {
    home.pad(1, "054c", "0ce6", "Second", phys = "thimsy-padd/p2/x")
    home.pad(2, "5448", "0001", "Built-in", phys = "thimsy-padd/p1")
    home.pad(3, "054c", "0ce6", "Other", phys = "usb-1/input0")
    val (second, builtin, other) = pads.connected()
    assertEquals(1, second.player)
    assertTrue(builtin.builtin)
    assertNull(other.player)
  }

  /** native/app/pad_sdl.c's own, as native/app/pad_map.h reads it. */
  @Test fun defaultMapping() {
    val shown = pads.defaults().bind.entries.joinToString(" ") { (i, b) -> "$i=" + b.joinToString(",") { it.encode() } }
    assertEquals(
      "A=k0 B=k1 X=k2 Y=k3 BLACK=k10 WHITE=k9 START=k6 BACK=k4 LTHUMB=k7 RTHUMB=k8 " +
        "DPAD_UP=k11 DPAD_DOWN=k12 DPAD_LEFT=k13 DPAD_RIGHT=k14 LT=a4+ RT=a5+ LS_X=a0+ LS_Y=a1- RS_X=a2+ RS_Y=a3-",
      shown,
    )
    assertEquals(XInput.entries.toSet(), pads.defaults().bind.keys)
  }

  @Test fun savedConfigurationRoundTrip() {
    val p = home.platform()
    val c = Controllers.Config(
      slots = listOf(PlayerSlot(PlayerSlot.DEVICE, "u:1", "One"), PlayerSlot(), PlayerSlot(PlayerSlot.OFF), PlayerSlot()),
      profiles = mapOf("m:1" to PadProfile(mapOf(XInput.LS_Y to listOf(Binding.Axis(1, -1)), XInput.A to listOf(Binding.Key(0), Binding.Axis(5, 1))), 0.125f, 0.25f, 0.75f)),
      names = mapOf("m:1" to "One"),
    )
    Controllers.save(p, c)
    assertEquals(c, Controllers.load(p))
  }
}
