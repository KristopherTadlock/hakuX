package com.rfandango.haku_x.linux.shell

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** libhakuxshell.so (shell_jni.c): SDL2's window, input and waiting. The shell's thread only, but for [wake]. */
internal object Sdl {
  /** A window of that size, or (0, 0) the whole display; throws where there is no display. */
  external fun open(width: Int, height: Int)

  external fun close()

  external fun driver(): String

  /** Width and height in pixels, the refresh rate (0: not known), the app's own turn. */
  external fun screen(): IntArray

  external fun swap()

  external fun setTyping(on: Boolean)

  /** The /dev/input node of the pad with SDL's id ("": it has none); null: it went. */
  external fun padNode(id: Int): String?

  external fun scriptButton(button: Int, down: Boolean): Boolean

  external fun waitEvents(timeoutMs: Int, out: ByteBuffer): Int

  external fun wake()

  external fun loadStubs(dir: String)

  /**
   * Loads the shell's library, and the stand-ins for libraries Skia's needs:
   * before the first Skia class.
   */
  fun load(natives: String) {
    System.load("$natives/libhakuxshell.so")
    loadStubs("$natives/stubs")
  }
}

/** One of waitEvents' records: a kind (OUT_ in shell_jni.c) and three numbers. */
internal class ShellEvent(val kind: Int, val a: Int, val b: Int, val c: Int) {
  companion object {
    const val QUIT = 1

    /** The window's size changed. */
    const val SIZE = 2

    /** Pad, SDL_GamepadButton, 1 down or 0 up. */
    const val BUTTON = 3

    /** Pad, SDL_GamepadAxis, -32768..32767. */
    const val AXIS = 4

    /** Pad, -, 1 came or 0 went. */
    const val PAD = 5

    /** SDL_Keycode, SDL_Keymod, 1 down or 0 up. */
    const val KEY = 6

    /** One typed character. */
    const val TEXT = 7

    /** Finger, 0 down 1 moved 2 up, x << 16 | y as parts of 65535. */
    const val FINGER = 8

    /** The picture has to be shown again. */
    const val REDRAW = 9
  }
}

internal class SdlEvents {
  private val buffer = ByteBuffer.allocateDirect(16 * 256).order(ByteOrder.nativeOrder())

  /** Waits up to [timeoutMs] (-1: until there is something, or wake()). */
  fun wait(timeoutMs: Int): List<ShellEvent> =
    List(Sdl.waitEvents(timeoutMs, buffer)) {
      val at = 16 * it
      ShellEvent(buffer.getInt(at), buffer.getInt(at + 4), buffer.getInt(at + 8), buffer.getInt(at + 12))
    }
}
