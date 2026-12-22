package com.rfandango.haku_x.linux

import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.SaveStateStore
import com.rfandango.haku_x.data.hdd.Dashboard
import com.rfandango.haku_x.platform.LinuxPlatform
import com.rfandango.haku_x.platform.writeWhole
import com.rfandango.haku_x.run.GameRun
import com.rfandango.haku_x.run.MenuChanges
import com.rfandango.haku_x.run.UiFile
import java.io.File
import java.io.IOException

/**
 * Makes the game program's arguments (docs/linux/design/01-run-contract.md): the app's whole job in
 * --mode=prepare, and its last one when a game is chosen in the library. Loads nothing of Compose or
 * Skia, so that a frontend's game starts soon.
 */
object PrepareRun {
  /**
   * The files for the disc image at the path given, or "dash", as a frontend starts it. null: cache/run/next.args
   * is there (exit with 10); else why it isn't, for the user (exit with 1). Blocking.
   */
  fun run(platform: LinuxPlatform, disc: String): String? {
    takeInChanges(platform)
    if (disc == "dash") return dashboard(platform, toLibrary = false)
    // the last game, as Android has it: with no path of its own in a games folder
    val file = File(disc).absoluteFile
    problem(file)?.let { return it }
    AppPrefs(platform).rememberLaunch(file.path, null, null)
    return write(platform, GameRun(platform, file.path), file.path, toLibrary = false)
  }

  /** The changes the last game's menu made; before anything reads the controllers or the cheats. */
  internal fun takeInChanges(platform: LinuxPlatform) =
    MenuChanges.takeIn(platform, File(platform.runDir, CHANGES), File(platform.runDir, CHANGES_GAME))

  internal fun dashboard(platform: LinuxPlatform, toLibrary: Boolean): String? =
    if (!Dashboard.installed(GameRun.hddDir(platform))) "The dashboard isn't installed."
    else write(platform, GameRun(platform, null, dashboard = true), "none", toLibrary)

  /** A disc from the library, or into the savestate at the path given. */
  internal fun disc(platform: LinuxPlatform, disc: String, loadState: String? = null): String? =
    problem(File(disc)) ?: write(platform, GameRun(platform, disc), disc, toLibrary = true, loadState)

  private fun problem(disc: File) = when {
    !disc.isFile -> "$disc isn't there."
    !disc.canRead() -> "$disc can't be read."
    else -> null
  }

  private fun write(platform: LinuxPlatform, run: GameRun, disc: String, toLibrary: Boolean, loadState: String? = null): String? {
    val dir = platform.runDir
    val ui = File(dir, UI)
    return try {
      val controllers = Controllers.load(platform)
      val args = run.arguments(disc, loadState, pads = controllers.padMask(platform.pads.connected())) + "ui=${ui.path}"
      val states = SaveStateStore(platform, run.key, run.disc).folder
      writeWhole(ui, UiFile.text(AppPrefs(platform), controllers, states, File(dir, CHANGES), toLibrary).toByteArray())
      writeWhole(File(dir, CHANGES_GAME), run.key.toByteArray())
      // last: with it there, the game can start
      writeWhole(File(dir, NEXT), args.joinToString("") { "$it\u0000" }.toByteArray())
      null
    } catch (e: IOException) {
      "The game's settings can't be written: ${e.message}"
    }
  }

  private const val NEXT = "next.args"
  private const val UI = "ui"
  private const val CHANGES = "changes"
  private const val CHANGES_GAME = "changes.game"
}
