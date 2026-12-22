package com.rfandango.haku_x.linux.shell

import androidx.compose.runtime.Composable
import androidx.compose.ui.focus.FocusDirection

/**
 * What the shell shows and tells of, all on the main thread: the shared app's
 * LinuxApp (Main.kt). A pad is named by its node, /dev/input/eventN.
 */
internal interface ShellApp {
  @Composable fun Content()

  /** Back, which no dialog took: true: a screen did. False ends the app. */
  fun back(): Boolean

  /** A pad's button before the screens get it; true: they don't. */
  fun padButton(node: String, button: Int, down: Boolean): Boolean

  /** An axis, -1..1, as [padButton]. */
  fun padAxis(node: String, axis: Int, value: Float): Boolean

  fun padsChanged()

  /** The focus to the next thing in a direction, also in a dialog on top. */
  fun moveFocus(direction: FocusDirection): Boolean

  /** The window is about to go. */
  fun close()
}
