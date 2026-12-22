package com.rfandango.haku_x.linux

import com.rfandango.haku_x.linux.shell.Sdl
import com.rfandango.haku_x.linux.shell.Shell
import kotlin.system.exitProcess

/**
 * The app on Linux, started by bin/hakux (hakux.c), which acts on the exit
 * code (docs/linux/design/01-run-contract.md).
 *
 *   --mode=library           the screens
 *   --mode=prepare <disc>    writes cache/run/next.args, with no window: nothing
 *                            of Compose, Skia or SDL is loaded for it
 */
fun main(args: Array<String>) {
  // a failed thread or coroutine ends the app, as on Android
  Thread.setDefaultUncaughtExceptionHandler { thread, e ->
    System.err.print("hakux: in ${thread.name}: ")
    e.printStackTrace()
    exitProcess(FAILED)
  }
  exitProcess(
    when (args.firstOrNull()) {
      "--mode=library" -> library()
      "--mode=prepare" -> prepare(args.getOrNull(1))
      else -> {
        System.err.println("hakux: --mode=library or --mode=prepare <disc>")
        FAILED
      }
    },
  )
}

private const val FAILED = 1
/** cache/run/next.args is there: the game program next. */
private const val GAME = 10

/** Its own function: the classes it names are loaded when it runs. */
private fun library(): Int {
  Sdl.load(System.getProperty("skiko.library.path"))
  return Shell(::SharedApp).run()
}

private fun prepare(disc: String?): Int {
  val problem = if (disc == null) "no disc" else PrepareRun.run(Install.platform(), disc) ?: return GAME
  System.err.println("hakux: $problem")
  return FAILED
}
