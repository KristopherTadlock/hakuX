package com.rfandango.haku_x.linux.shell

import androidx.compose.runtime.Composable

/** A gamepad: its /dev/input node and what SDL knows of it. */
internal data class PadInfo(val id: Int, val device: String, val vendor: Int, val product: Int, val name: String)

/** What the shell shows and tells of; all on the main thread. */
internal interface ShellApp {
  @Composable fun Content()

  /** Back, which no dialog took: true: a screen did. False ends the app. */
  fun back(): Boolean

  /** A pad's button before the screens get it; true: they don't. */
  fun padButton(pad: PadInfo, button: Int, down: Boolean): Boolean

  /** An axis, -1..1, as [padButton]. */
  fun padAxis(pad: PadInfo, axis: Int, value: Float): Boolean

  fun padsChanged(pads: List<PadInfo>)
}
