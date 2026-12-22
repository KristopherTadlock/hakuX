package com.rfandango.haku_x.run

import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.ModChoices
import com.rfandango.haku_x.data.PadProfile
import com.rfandango.haku_x.data.PlayerSlot
import com.rfandango.haku_x.data.XInput
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test

class MenuChangesTest {
  @get:Rule val home = TestHome()
  private val file by lazy { File(home.root, "changes") }
  private val game by lazy { File(home.root, "changes.game") }

  /** As native/app/ui/runfile.c writes them: "auto" and "off" with empty fields. */
  @Test fun cheatsAndPlayers() {
    val p = home.platform()
    val mapping = mapOf("m:a" to PadProfile(mapOf(XInput.A to listOf(Binding.Key(1)))))
    Controllers.save(p, Controllers.Config(slots = listOf(PlayerSlot(), PlayerSlot(), PlayerSlot(PlayerSlot.OFF), PlayerSlot()), profiles = mapping))
    ModChoices(p, "A.1").setCheat("Old", true)
    game.writeText("A.1")
    file.writeText("cheat\t1\tInfinite ammo\ncheat\t0\tOld\nplayer\t1\toff\t\t\nplayer\t2\tdevice\tu:1:2:Pad\tPad\nplayer\t3\tauto\t\t\n")
    MenuChanges.takeIn(p, file, game)

    assertTrue(ModChoices(p, "A.1").cheat("Infinite ammo"))
    assertFalse(ModChoices(p, "A.1").cheat("Old"))
    assertFalse(ModChoices(p, "A.2").cheat("Infinite ammo"))
    val c = Controllers.load(p)
    assertEquals(
      listOf(PlayerSlot(PlayerSlot.OFF), PlayerSlot(PlayerSlot.DEVICE, "u:1:2:Pad", "Pad"), PlayerSlot(), PlayerSlot()), c.slots,
    )
    assertEquals(mapping, c.profiles)
    assertFalse(file.exists())
  }

  @Test fun brokenLinesAndNoGame() {
    val p = home.platform()
    file.writeText("cheat\t1\tX\nplayer\t9\toff\nplayer\t2\tdevice\t\t\nplayer\n\nnonsense\t1\n")
    MenuChanges.takeIn(p, file, game)
    assertEquals(Controllers.Config(), Controllers.load(p))
    assertFalse(File(p.filesDir, "mod_choices.json").exists())
    assertFalse(file.exists())
  }
}
