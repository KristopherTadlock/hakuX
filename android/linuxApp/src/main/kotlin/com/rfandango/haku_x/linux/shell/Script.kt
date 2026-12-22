package com.rfandango.haku_x.linux.shell

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import java.io.File

/**
 * A run without hands, for the smoke test and for a look at a device: the
 * commands of HAKUX_SCRIPT, one after the other, separated by ";".
 *
 *   wait <ms>
 *   settle          until nothing has been drawn for a moment
 *   press <button>  up, down, left, right, south, east, west, north, start,
 *                   back, l1, r1: on a gamepad of SDL's own making
 *   type <text>     as Nano's keyboard types it, with its Return
 *   shot <file>     the picture as a PNG
 *   idle <ms>       fails when a screen at rest draws all the same
 *   report <file>   Stats
 *   quit
 */
internal class Script(private val commands: List<String>) {
  private var plugged = false

  fun start(shell: Shell) {
    CoroutineScope(MainThread).launch {
      try {
        for (c in commands) run(shell, c.substringBefore(' '), c.substringAfter(' ', "").trim())
      } catch (e: Exception) {
        System.err.println("hakux: the script failed: $e")
        shell.exit(1)
      }
    }
  }

  private suspend fun run(shell: Shell, command: String, arg: String) {
    when (command) {
      "wait" -> delay(arg.toLong())
      "settle" -> {
        var seen = -1
        val end = Shell.nowMs() + 20_000
        while (seen != shell.stats.frames) {
          check(Shell.nowMs() < end) { "it never comes to rest" }
          seen = shell.stats.frames
          delay(500)
        }
      }
      "press" -> {
        val button = requireNotNull(BUTTONS[arg]) { "no button \"$arg\"" }
        if (!plugged) {
          check(Sdl.scriptButton(button, false)) { "SDL makes no gamepad" }
          plugged = true
          delay(200)
        }
        Sdl.scriptButton(button, true)
        delay(60)
        Sdl.scriptButton(button, false)
        delay(60)
      }
      "type" -> shell.typed(arg)
      "shot" -> shell.screenshot(File(arg))
      "idle" -> {
        val before = shell.stats.frames
        delay(arg.toLong())
        val drawn = shell.stats.frames - before
        check(drawn <= 1) { "$drawn frames in $arg ms at rest" }
      }
      "report" -> shell.stats.write(File(arg))
      "quit" -> shell.exit(0)
      else -> error("unknown command \"$command\"")
    }
  }

  companion object {
    private val BUTTONS = mapOf(
      "south" to 0, "east" to 1, "west" to 2, "north" to 3, "back" to 4, "start" to 6,
      "l1" to 9, "r1" to 10, "up" to 11, "down" to 12, "left" to 13, "right" to 14,
    )

    fun fromEnvironment(): Script? = System.getenv("HAKUX_SCRIPT")?.takeIf(String::isNotBlank)?.let(::parse)

    fun parse(text: String) = Script(text.split(';').map(String::trim).filter(String::isNotEmpty))
  }
}
