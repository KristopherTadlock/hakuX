package com.rfandango.haku_x.linux

import com.rfandango.haku_x.TestHome
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.PlayerSlot
import java.io.File
import java.net.URLClassLoader
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test

class PrepareRunTest {
  @get:Rule val home = TestHome()
  private fun run(name: String) = File(home.home, "cache/run/$name")
  private fun args() = run("next.args").readText().also { assertTrue(it.endsWith("\u0000")) }.dropLast(1).split('\u0000')

  @Test fun frontendsGame() {
    home.pad(3, "045e", "028e", "One")
    home.pad(4, "045e", "028e", "Two")
    val disc = home.disc("ROMs/Ünï & (USA).iso", 0x12345678, 3)
    assertNull(PrepareRun.run(home.platform(), disc.path))
    val args = args()
    assertEquals(listOf(disc.path, File(home.home, "files/native/hdd").path), args.take(2))
    assertEquals(listOf("pads=3", "ui=${run("ui").path}"), args.takeLast(2))
    assertFalse(args.any { it.startsWith("vkdriver=") })
    assertEquals("12345678.3", run("changes.game").readText())
    val ui = run("ui").readLines()
    assertEquals("exit\tfrontend", ui[0])
    assertTrue("states\t${File(home.home, "files/native/states/12345678.3").path}" in ui)
    assertEquals(disc.path, AppPrefs(home.platform()).lastGameUri)
  }

  @Test fun libraryGameIntoASavestate() {
    val disc = home.disc("a.iso", 0x12345678, 3)
    assertNull(PrepareRun.disc(home.platform(), disc.path, "/s/slot2.hxs"))
    assertEquals("loadstate=/s/slot2.hxs", args()[2])
    assertEquals("exit\tlibrary", run("ui").readLines()[0])
  }

  @Test fun theMenusChangesAreTakenInFirst() {
    val disc = home.disc("a.iso", 0x12345678, 3)
    run("changes").apply { parentFile.mkdirs() }.writeText("player\t1\toff\t\t\n")
    assertNull(PrepareRun.run(home.platform(), disc.path))
    assertEquals(PlayerSlot.OFF, Controllers.load(home.platform()).slots[0].mode)
    assertTrue("player\t1\toff" in run("ui").readLines())
    assertFalse(run("changes").exists())
  }

  @Test fun noDiscNoArguments() {
    assertNotNull(PrepareRun.run(home.platform(), "${home.root}/none.iso"))
    assertNotNull(PrepareRun.run(home.platform(), "dash"))   // not installed
    assertFalse(run("next.args").exists())
  }

  @Test fun dashboard() {
    File(home.home, "files/native/hdd/Partition2/xboxdash.xbe").apply { parentFile.mkdirs() }.writeText("x")
    assertNull(PrepareRun.run(home.platform(), "dash"))
    assertEquals(listOf("none", "dash"), args().let { listOf(it[0], it[2]) })
    assertEquals("FFFE0000.0", run("changes.game").readText())
  }

  /** A frontend's game starts without the screens' classes, which take their time to load. */
  @Test fun nothingOfComposeIsLoaded() {
    val disc = home.disc("a.iso", 0x54430006, 6)   // with mods: they are unpacked too
    home.pad(3, "045e", "028e", "One")
    val urls = System.getProperty("java.class.path").split(File.pathSeparator).map { File(it).toURI().toURL() }.toTypedArray()
    val loader = object : URLClassLoader(urls, ClassLoader.getPlatformClassLoader()) {
      override fun loadClass(name: String, resolve: Boolean): Class<*> {
        check(BARRED.none { name.startsWith(it) }) { "$name is loaded" }
        return super.loadClass(name, resolve)
      }
    }
    loader.use {
      val probe = it.loadClass(Probe::class.java.name).getDeclaredConstructor().newInstance()
      @Suppress("UNCHECKED_CAST")
      assertEquals("null", (probe as java.util.function.Function<Array<File>, String>).apply(arrayOf(home.home, File("../..").canonicalFile, File(home.root, "input"), disc)))
    }
    assertTrue(run("next.args").isFile)
  }

  /** nothingOfComposeIsLoaded's, in its own class loader. */
  class Probe : java.util.function.Function<Array<File>, String> {
    override fun apply(f: Array<File>): String =
      PrepareRun.run(
        com.rfandango.haku_x.platform.LinuxPlatform(f[0], f[1], "1.3.0", inputDir = f[2], deviceDir = File(f[2], "none")), f[3].path,
      ).toString()
  }

  private companion object {
    val BARRED = listOf("androidx.compose.", "org.jetbrains.skia.", "org.jetbrains.skiko.", "java.awt.", "androidx.lifecycle.")
  }
}
