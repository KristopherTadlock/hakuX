package com.rfandango.haku_x.overlay

import android.content.Context
import java.io.File

/** How a control is drawn and how it takes touches. */
enum class ControlKind { FACE, GEM, PILL, STICK, DPAD, TRIGGER, CLICK, MENU }

/** The on-screen controller's controls, laid out like the original Xbox controller (the "Duke"). */
enum class ControlId(val kind: ControlKind, val label: String, val title: String) {
  A(ControlKind.FACE, "A", "A button"),
  B(ControlKind.FACE, "B", "B button"),
  X(ControlKind.FACE, "X", "X button"),
  Y(ControlKind.FACE, "Y", "Y button"),
  WHITE(ControlKind.GEM, "", "White button"),
  BLACK(ControlKind.GEM, "", "Black button"),
  BACK(ControlKind.PILL, "BACK", "Back"),
  START(ControlKind.PILL, "START", "Start"),
  LEFT_TRIGGER(ControlKind.TRIGGER, "L", "Left trigger"),
  RIGHT_TRIGGER(ControlKind.TRIGGER, "R", "Right trigger"),
  LEFT_STICK(ControlKind.STICK, "", "Left stick"),
  RIGHT_STICK(ControlKind.STICK, "", "Right stick"),
  LEFT_STICK_CLICK(ControlKind.CLICK, "LS", "Left stick click"),
  RIGHT_STICK_CLICK(ControlKind.CLICK, "RS", "Right stick click"),
  DPAD(ControlKind.DPAD, "", "D-pad"),
  MENU(ControlKind.MENU, "", "Menu"),
}

/**
 * One control's place on screen, in pixels of the overlay; radius is its
 * size, opacity how much of the game it hides (0.1-1).
 */
class ControlSpec(
  val id: ControlId,
  var cx: Float,
  var cy: Float,
  var radius: Float,
  var visible: Boolean = true,
  var opacity: Float = OverlayStore.DEFAULT_OPACITY,
) {
  fun copy() = ControlSpec(id, cx, cy, radius, visible, opacity)
}

/** All controls. */
class OverlayLayout(val controls: MutableMap<ControlId, ControlSpec>) {
  operator fun get(id: ControlId): ControlSpec = controls.getValue(id)
  fun copy() = OverlayLayout(controls.mapValuesTo(LinkedHashMap()) { it.value.copy() })
}

/**
 * The layout the user made, kept as a file in the app's storage: positions as
 * fractions of the overlay's width and height, sizes as fractions of its
 * height. The core reads and writes its text (native/app/touch_pad.c), which
 * also has the defaults and the limits.
 */
object OverlayStore {
  private const val FILE = "overlay_layout.json"
  /** Half see-through: the game stays visible under the controls. */
  const val DEFAULT_OPACITY = 0.5f

  /** The saved file's text, or null. */
  fun read(context: Context): String? =
    runCatching { File(context.filesDir, FILE).takeIf { it.isFile }?.readText() }.getOrNull()

  fun write(context: Context, text: String) {
    val tmp = File(context.filesDir, "$FILE.tmp")
    tmp.writeText(text)
    tmp.renameTo(File(context.filesDir, FILE))
  }
}
