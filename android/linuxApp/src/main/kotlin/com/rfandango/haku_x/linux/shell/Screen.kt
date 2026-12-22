package com.rfandango.haku_x.linux.shell

import kotlin.math.max
import kotlin.math.min

/**
 * The window's pixels, and how the picture is on them: [turn] counter-clockwise
 * degrees, 0 unless the app has to turn it itself (shell_jni.c find_turn).
 */
internal data class Screen(val windowWidth: Int, val windowHeight: Int, val turn: Int, val hz: Int, val density: Float) {
  private val onItsSide get() = turn == 90 || turn == 270

  /** The picture's size. */
  val width get() = if (onItsSide) windowHeight else windowWidth
  val height get() = if (onItsSide) windowWidth else windowHeight

  companion object {
    /**
     * At least 480 dp on the short side, so that a 640x480 handheld has 640x480
     * dp and a 720p or 1080p one 853x480: the sizes Android's handhelds have.
     */
    fun of(width: Int, height: Int, turn: Int, hz: Int, density: Float? = null) =
      Screen(width, height, turn, if (hz in 20..360) hz else 60, density ?: max(1f, min(width, height) / 480f))
  }
}
