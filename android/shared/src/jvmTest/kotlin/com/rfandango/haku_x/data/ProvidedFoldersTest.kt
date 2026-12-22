package com.rfandango.haku_x.data

import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.platform.LinuxPlatform
import com.rfandango.haku_x.ui.AppStart
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test

/** HAKUX_GAMES (AppPlatform.providedGamesFolders) beside the user's own folders. */
class ProvidedFoldersTest {
  @get:Rule val home = TestHome()
  private fun folder(name: String) = File(home.root, name).apply { mkdirs() }.path
  private fun stored(p: LinuxPlatform) = p.prefs(AppPrefs.NAME).getString("gamesFolders", null)

  @Test fun absoluteFoldersThatAreThere() {
    val a = folder("a")
    val b = folder("b")
    assertEquals(listOf(b, a), home.platform("HAKUX_GAMES" to "$b:relative::${home.root}/none:$a:$b").providedGamesFolders)
    assertEquals(emptyList<String>(), home.platform().providedGamesFolders)
  }

  @Test fun afterTheStoredOnesAndOnce() {
    val (mine, both, given) = listOf("mine", "both", "given").map(::folder)
    val prefs = AppPrefs(home.platform("HAKUX_GAMES" to "$given:$both"))
    prefs.gamesFolders = listOf(mine, both)
    assertEquals(listOf(mine, both, given), prefs.allGamesFolders)
  }

  @Test fun neverStored() {
    val (mine, given) = listOf("mine", "given").map(::folder)
    val p = home.platform("HAKUX_GAMES" to given)
    val prefs = AppPrefs(p)
    prefs.gamesFolders = listOf(mine)
    prefs.gamesFolders = prefs.gamesFolders - mine   // the settings' remove
    assertEquals("", stored(p))
    prefs.gamesFolders = listOf(mine)
    prefs.dropStale(lastGameUsable = true, usableFolders = emptyList())
    assertEquals(null, stored(p))
    assertEquals(listOf(given), prefs.allGamesFolders)
  }

  /** They are games folders: no first-start setup. */
  @Test fun noSetup() {
    assertTrue(AppStart(home.platform("HAKUX_GAMES" to folder("given"))).folderReady)
    assertFalse(AppStart(home.platform()).folderReady)
  }

  @Test fun scanned() {
    val given = folder("given")
    home.disc("given/deep/Game.iso", 0x12345678, 1)
    val p = home.platform("HAKUX_GAMES" to given)
    assertEquals(listOf("deep/Game.iso"), GameScanner.scan(p, AppPrefs(p).allGamesFolders).map { it.relativePath })
  }
}
