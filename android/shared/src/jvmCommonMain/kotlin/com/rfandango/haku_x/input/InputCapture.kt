package com.rfandango.haku_x.input

/** A controller's input as it comes, in its platform's numbers (PadDevice.id, Binding). */
sealed interface PadInput {
  val pad: Int

  class Key(override val pad: Int, val code: Int, val down: Boolean, val repeat: Boolean = false) : PadInput
  /** Its axes moved: each one's value now. */
  class Motion(override val pad: Int, val axis: (Int) -> Float) : PadInput
}

/**
 * Controllers' events in the app's own screens (LauncherActivity, and Linux's
 * shell, hand each one here first): the controller mapping screen watches
 * them for its test panel and takes them while it captures a binding. The
 * listener returns true to take the event.
 */
object InputCapture {
  var listener: ((PadInput) -> Boolean)? = null

  fun dispatch(e: PadInput): Boolean = listener?.invoke(e) ?: false
}
