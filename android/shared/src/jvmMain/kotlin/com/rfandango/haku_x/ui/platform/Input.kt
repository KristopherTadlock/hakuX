package com.rfandango.haku_x.ui.platform

import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.FocusManager

/** Who takes back on Linux: the newest handler that is enabled (LinuxApp.back). */
internal class BackHandlers {
  class Handler {
    var enabled = false
    var onBack: () -> Unit = {}
  }

  private val handlers = ArrayList<Handler>()

  fun add(h: Handler) {
    handlers += h
  }

  fun remove(h: Handler) {
    handlers -= h
  }

  /** false: nothing takes it. */
  fun back(): Boolean {
    val h = handlers.lastOrNull { it.enabled } ?: return false
    h.onBack()
    return true
  }
}

internal val LocalBackHandlers = staticCompositionLocalOf<BackHandlers> { error("no back handlers: outside LinuxApp") }

/** The screen's and each open dialog's or menu's focus, the topmost last. */
internal class FocusLayers {
  private val layers = ArrayList<FocusManager>()

  fun add(f: FocusManager) {
    layers += f
  }

  fun remove(f: FocusManager) {
    layers -= f
  }

  fun move(direction: FocusDirection) = layers.lastOrNull()?.moveFocus(direction) ?: false
}

internal val LocalFocusLayers = staticCompositionLocalOf<FocusLayers> { error("no focus layers: outside LinuxApp") }
