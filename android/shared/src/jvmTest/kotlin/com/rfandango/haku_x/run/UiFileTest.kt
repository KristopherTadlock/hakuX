package com.rfandango.haku_x.run

import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.PadProfile
import com.rfandango.haku_x.data.PlayerSlot
import com.rfandango.haku_x.data.XInput
import java.io.File
import java.util.Locale
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test

class UiFileTest {
  @get:Rule val home = TestHome()
  private val states = File("/h/states/A.1").absoluteFile
  private val changes = File("/h/run/changes").absoluteFile

  @Test fun everyLine() {
    val locale = Locale.getDefault()
    Locale.setDefault(Locale.GERMANY)   // a comma would end the native reader's number
    try {
      val config = Controllers.Config(
        slots = listOf(
          PlayerSlot(), PlayerSlot(PlayerSlot.DEVICE, "u:045e:028e:A\tB", "A\tB"), PlayerSlot(PlayerSlot.OFF), PlayerSlot(),
        ),
        profiles = mapOf(
          "m:045e:028e:A\tB" to PadProfile(
            mapOf(
              XInput.LT to listOf(Binding.Axis(4, 1), Binding.Key(9)), XInput.A to listOf(Binding.Key(0)), XInput.B to emptyList(),
              XInput.LS_Y to listOf(Binding.Axis(1, -1)),
            ),
            deadzoneL = 0.1f, threshold = 0.25f,
          ),
        ),
      )
      assertEquals(
        """
          exit	library
          theme	dark
          fps	1
          states	$states
          changes	$changes
          player	1	auto
          player	2	device	u:045e:028e:A B	A B
          player	3	off
          player	4	auto
          profile	m:045e:028e:A B	0.1000	0.0000	0.2500
          bind	A	k0
          bind	LT	a4+	k9
          bind	LS_Y	a1-

        """.trimIndent(),
        UiFile.text(AppPrefs(home.platform()), config, states, changes, toLibrary = true),
      )
    } finally {
      Locale.setDefault(locale)
    }
  }

  @Test fun settingsAndFrontend() {
    val prefs = AppPrefs(home.platform()).apply { theme = AppPrefs.THEME_LIGHT; showFps = false }
    val text = UiFile.text(prefs, Controllers.Config(), states, changes, toLibrary = false)
    assertTrue(text, text.startsWith("exit\tfrontend\ntheme\tlight\nfps\t0\n"))
  }

  /** The native reader takes eight fields a line. */
  @Test fun bindingsPastTheLimitAreLeftOut() {
    val config = Controllers.Config(profiles = mapOf("m:x" to PadProfile(mapOf(XInput.A to List(9) { Binding.Key(it) }))))
    val line = UiFile.text(AppPrefs(home.platform()), config, states, changes, true).lines().first { it.startsWith("bind") }
    assertEquals("bind\tA\tk0\tk1\tk2\tk3\tk4\tk5", line)
  }
}
