package com.rfandango.haku_x.linux

import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.isFocused
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onLast
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.runComposeUiTest
import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.XInput
import java.io.File
import java.util.concurrent.atomic.AtomicInteger
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.test.UnconfinedTestDispatcher
import kotlinx.coroutines.test.resetMain
import kotlinx.coroutines.test.setMain
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test

/** The whole app as the shell hosts it, the library's scan and all. */
@OptIn(ExperimentalTestApi::class, ExperimentalCoroutinesApi::class)
class LinuxAppTest {
  @get:Rule val home = TestHome()

  /** The scene runs on the test's thread, which must then be the main one to lifecycles. */
  @Before fun main() = Dispatchers.setMain(UnconfinedTestDispatcher())
  @After fun noMain() = Dispatchers.resetMain()

  private val code = AtomicInteger(-1)

  private fun ComposeUiTest.app(vararg env: Pair<String, String>): LinuxApp {
    val app = LinuxApp(home.platform(*env), font = null, exit = code::set)
    setContent { app.Content() }
    return app
  }

  private fun ComposeUiTest.await(text: String) =
    waitUntil("\"$text\" is shown", WAIT) { onAllNodesWithText(text, substring = true).fetchSemanticsNodes().isNotEmpty() }

  @Test fun aGameFromTheLibrary() = runComposeUiTest {
    val disc = home.disc("given/Halo.iso", 0x12345678, 3, title = "Combat Test")
    app("HAKUX_GAMES" to disc.parent)
    await("Combat Test")
    onNodeWithText("Combat Test").performClick()
    waitUntil("the app ends", WAIT) { code.get() >= 0 }
    assertEquals(10, code.get())
    assertTrue(File(home.home, "cache/run/next.args").readText().startsWith(disc.path + "\u0000"))
    assertEquals("Combat Test", AppPrefs(home.platform()).currentGameTitle)
  }

  /** Settings and back; what Linux hasn't isn't there, and a folder the system gives can't be removed. */
  @Test fun settingsAndBack() = runComposeUiTest {
    val given = File(home.root, "given").apply { mkdirs() }
    val app = app("HAKUX_GAMES" to given.path)
    await("No supported games")
    assertFalse(runOnIdle { app.back() })
    onNodeWithContentDescription("Settings").performClick()
    await("Add a games folder")
    assertEquals(1, onAllNodesWithText("${given.path}. Given by the system.").fetchSemanticsNodes().size)
    for (absent in listOf("On-screen controls", "Export logs", "Check for updates", "GPU driver")) {
      assertEquals(absent, 0, onAllNodesWithText(absent).fetchSemanticsNodes().size)
    }
    assertTrue(runOnIdle { app.back() })
    await("No supported games")
  }

  /** The first start's folder, chosen with keys alone in the app's own file browser. */
  @Test fun firstStartWithKeys() = runComposeUiTest {
    val app = app()
    await("Pick your games folder")
    onNodeWithText("Choose Games Folder").performClick()
    await("Places")
    // the dialog's own focus moves, not the screen's behind it
    waitUntil("the first place has the focus", WAIT) { onAllNodes(isFocused()).fetchSemanticsNodes().isNotEmpty() }
    assertTrue(runOnIdle { app.moveFocus(FocusDirection.Down) })
    onAllNodes(isFocused()).onLast().performKeyInput { pressKey(Key.Escape) }
    waitUntil("the browser closes", WAIT) { onAllNodesWithText("Places").fetchSemanticsNodes().isEmpty() }
    await("Pick your games folder")
  }

  /** A binding taken from the raw input of the pad, which then does nothing else. */
  @Test fun aBindingCaptured() = runComposeUiTest {
    home.pad(7, "045e", "028e", "Some Pad")
    val given = File(home.root, "given").apply { mkdirs() }
    val app = app("HAKUX_GAMES" to given.path)
    await("No supported games")
    assertFalse(runOnIdle { app.padButton("/dev/input/event7", 0, true) })
    onNodeWithContentDescription("Settings").performClick()
    await("Add a games folder")
    onNodeWithText("Physical controllers").performScrollTo().performClick()
    await("Some Pad")
    onNodeWithText("Some Pad").performScrollTo().performClick()
    await("Black")
    onAllNodesWithText("A", useUnmergedTree = true).onFirst().performScrollTo().performClick()   // its binding's name is A too
    await("Press a button")
    assertTrue(runOnIdle { app.padButton("/dev/input/event7", 5, true) })
    waitUntil("the binding is saved", WAIT) {
      Controllers.load(home.platform()).profiles.values.any { it.bind[XInput.A] == listOf(Binding.Key(5)) }
    }
  }

  private companion object {
    const val WAIT = 20_000L
  }
}
