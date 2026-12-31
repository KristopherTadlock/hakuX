package com.rfandango.haku_x.overlay

/**
 * The on-screen controller in the core (native/app/touch_pad.c, shared with
 * Linux; app_main.c's JNI). The UI thread only; the core sends the game what
 * the fingers hold.
 */
object NativePad {
  /* what a touch did (TP_*) */
  const val REDRAW = 1
  const val OPEN_MENU = 2
  const val EDITED = 4
  /** look(): values per control: cx, cy, radius, visible, opacity, pressed, kx, ky, d-pad bits, off. */
  const val VALUES = 10

  @JvmStatic external fun size(w: Float, h: Float, density: Float, slop: Float)
  @JvmStatic external fun load(json: String): Boolean
  @JvmStatic external fun save(): String?
  @JvmStatic external fun down(finger: Int, x: Float, y: Float): Int
  @JvmStatic external fun move(finger: Int, x: Float, y: Float): Int
  @JvmStatic external fun up(finger: Int): Int
  @JvmStatic external fun release()
  @JvmStatic external fun mode(minimal: Boolean, jewelHidden: Boolean, editing: Boolean)
  @JvmStatic external fun look(out: FloatArray)
  @JvmStatic external fun selected(): Int
  @JvmStatic external fun resize(factor: Float)
  @JvmStatic external fun toggleVisible()
  @JvmStatic external fun changeOpacity(delta: Float)
  @JvmStatic external fun reset()
  @JvmStatic external fun scalePercent(): Int
  @JvmStatic external fun opacityPercent(): Int
}
