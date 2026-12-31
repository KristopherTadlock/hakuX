package com.rfandango.haku_x.run

import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.GameOverrides
import com.rfandango.haku_x.data.GameSetting
import com.rfandango.haku_x.platform.LinuxPlatform
import java.io.File
import java.util.Locale
import java.util.TimeZone
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Rule
import org.junit.Test

class GameRunTest {
  @get:Rule val home = TestHome()
  private val locale = Locale.getDefault()
  private val zone = TimeZone.getDefault()

  @Before fun fixed() {
    Locale.setDefault(Locale.GERMANY)
    TimeZone.setDefault(TimeZone.getTimeZone("GMT-08:00"))
  }

  @After fun back() {
    Locale.setDefault(locale)
    TimeZone.setDefault(zone)
  }

  private fun GameRun.options(disc: String) = arguments(disc, pads = 1).drop(2)
  private fun hdd(p: LinuxPlatform) = File(p.filesDir, "native/hdd").absolutePath

  /** What NativeCoreActivity gave the core before the shared builder, in its order. */
  @Test fun everyDefault() {
    val p = home.platform()
    val disc = home.disc("a.iso", 0x12345678, 3)
    assertEquals(
      listOf(
        "fd:9", hdd(p), "version=1.3.0", "scale=1", "aspect=auto", "fxaa=0", "upscale=bilinear", "video=80000", "avpack=hdtv",
        "lang=3", "tz=-480", "asyncpipe=1", "prebuild=1", "devtime=1", "pads=5",
      ),
      GameRun(p, disc.path).arguments("fd:9", pads = 5),
    )
  }

  @Test fun everySettingChanged() {
    val p = home.platform(debug = true)
    AppPrefs(p).apply {
      uncapped = true; renderScale = 3; aspectRatio = "16:9"; fxaa = true; upscaleFilter = "sgsr"
      screenFormat = AppPrefs.FORMAT_WIDESCREEN; video480p = false; video720p = true; video1080i = true; pal60 = true
      avPack = AppPrefs.AV_SVIDEO; language = "ja"; clockOffset = -5000L
      asyncShaders = false; prebuildShaders = false; consoleTiming = false
      linesDrawn = 240; cutShadows = true; cutReflections = true
    }
    val disc = home.disc("a.iso", 0x12345678, 3)
    assertEquals(
      listOf(
        "version=1.3.0", "uncap", "scale=3", "aspect=16:9", "lines=240", "cut=reflections,shadows", "fxaa=1", "upscale=sgsr", "video=470000", "avpack=svideo", "lang=2",
        "clock=-5000", "tz=-480", "asyncpipe=0", "prebuild=0", "devtime=0", "pads=1",
      ),
      GameRun(p, disc.path).options("x"),
    )
  }

  @Test fun theGamesOwnSettingsWin() {
    val p = home.platform()
    AppPrefs(p).renderScale = 2
    GameOverrides(p, "12345678.3")[GameSetting.RENDER_SCALE] = "4"
    val of = { version: Int -> GameRun(p, home.disc("$version.iso", 0x12345678, version).path).options("x").first { it.startsWith("scale=") } }
    assertEquals("scale=4", of(3))
    assertEquals("scale=2", of(4))   // another disc of the title
  }

  @Test fun dashboardHasNoDiscNoOverridesNoMods() {
    val p = home.platform()
    val run = GameRun(p, null, dashboard = true)
    GameOverrides(p, run.key)[GameSetting.RENDER_SCALE] = "4"
    val args = run.arguments("none", pads = 1)
    assertEquals(listOf("none", hdd(p), "dash", "version=1.3.0", "scale=1"), args.take(5))
    assertEquals("FFFE0000.0", run.key)
  }

  @Test fun savestateBeforeRelaunch() {
    val p = home.platform()
    val run = GameRun(p, home.disc("a.iso", 1, 1).path)
    assertEquals("loadstate=/s/slot1.hxs", run.arguments("x", loadState = "/s/slot1.hxs", relaunch = true, pads = 1)[2])
    assertEquals("relaunch", run.arguments("x", relaunch = true, pads = 1)[2])
  }

  @Test fun networks() {
    val p = home.platform()
    val prefs = AppPrefs(p)
    val run = GameRun(p, home.disc("a.iso", 1, 1).path)
    // the broadcast address is the machine's: left out here
    fun net() = run.options("x").filter { a -> listOf("net=", "lanpeers=", "kai=", "dns=").any { a.startsWith(it) } }
    prefs.networkMode = AppPrefs.NET_LAN
    prefs.lanPeers = "10.0.0.2, 10.0.0.3:3074"
    assertEquals(listOf("net=lan", "lanpeers=10.0.0.2,10.0.0.3:3074"), net())
    prefs.networkMode = AppPrefs.NET_KAI
    assertEquals(emptyList<String>(), net())   // no engine: no cable
    prefs.kaiEngine = " 10.0.0.4 "
    assertEquals(listOf("net=kai", "kai=10.0.0.4"), net())
    prefs.networkMode = AppPrefs.NET_INSIGNIA
    assertEquals(listOf("net=nat", "dns=46.101.64.175"), net())
    prefs.insigniaDns = "10.0.0.5"
    assertEquals(listOf("net=nat", "dns=10.0.0.5"), net())
  }

  /** mods/54430006.6 is in the repository. */
  @Test fun modsOfTheDiscAlone() {
    val p = home.platform()
    fun mods(version: Int) = GameRun(p, home.disc("$version.iso", 0x54430006, version).path).options("x").filter { it.startsWith("mods=") }
    assertEquals(listOf("mods=${File(p.filesDir, "native/mods.txt").absolutePath}"), mods(6))
    assertEquals(emptyList<String>(), mods(5))
  }
}
