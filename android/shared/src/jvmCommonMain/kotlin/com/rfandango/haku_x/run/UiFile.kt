package com.rfandango.haku_x.run

import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.PlayerSlot
import com.rfandango.haku_x.data.XInput
import java.io.File
import java.util.Locale

/**
 * The `ui=` file (docs/linux/design/01-run-contract.md): what the game program's own menu shows, and
 * the controllers' players and mappings. Read by native/app/ui/runfile.c.
 */
object UiFile {
  fun text(prefs: AppPrefs, controllers: Controllers.Config, states: File, changes: File, toLibrary: Boolean): String = buildString {
    fun line(vararg fields: String) = fields.joinTo(this, "\t", postfix = "\n") { field(it) }
    line("exit", if (toLibrary) "library" else "frontend")
    // "system" is dark here: Linux has no night mode of its own
    line("theme", if (prefs.theme == AppPrefs.THEME_LIGHT) "light" else "dark")
    line("fps", if (prefs.showFps) "1" else "0")
    line("states", states.absolutePath)
    line("changes", changes.absolutePath)
    controllers.slots.forEachIndexed { p, s ->
      if (s.mode == PlayerSlot.DEVICE) line("player", "${p + 1}", s.mode, s.key, s.name) else line("player", "${p + 1}", s.mode)
    }
    for ((key, profile) in controllers.profiles) {
      line("profile", key, number(profile.deadzoneL), number(profile.deadzoneR), number(profile.threshold))
      for (input in XInput.entries) {
        val binds = profile.bind[input].orEmpty().take(MAX_BINDS).map(Binding::encode)
        if (binds.isNotEmpty()) line("bind", input.name, *binds.toTypedArray())
      }
    }
  }

  private fun number(v: Float) = "%.4f".format(Locale.ROOT, v)

  /** A tab or a line's end would end the field. */
  internal fun field(s: String) = s.map { if (it == '\t' || it == '\n' || it == '\r') ' ' else it }.joinToString("")

  /** A line has eight fields at most. */
  private const val MAX_BINDS = 6
}
