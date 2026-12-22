package com.rfandango.haku_x.linux.shell

import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.InternalComposeUiApi
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Canvas
import androidx.compose.ui.input.InputMode
import androidx.compose.ui.input.InputModeManager
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEvent
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.PointerType
import androidx.compose.ui.platform.PlatformContext
import androidx.compose.ui.platform.PlatformTextInputMethodRequest
import androidx.compose.ui.platform.WindowInfo
import androidx.compose.ui.scene.CanvasLayersComposeScene
import androidx.compose.ui.scene.ComposeScenePointer
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.IntSize
import com.rfandango.haku_x.linux.input.TextInput

/**
 * The Compose scene in the shell's window: Android's activity and window for
 * the shared screens. From Joey64's SceneHost (GPL-3.0-or-later).
 *
 * Compose's scene API is internal to it ("no guarantee of stability"): it is
 * used here alone, and its version is pinned in build.gradle.kts.
 */
@OptIn(InternalComposeUiApi::class, ExperimentalComposeUiApi::class)
internal class SceneHost(screen: Screen, textInput: TextInput, onInvalidate: () -> Unit) {
  private var size by mutableStateOf(IntSize(screen.width, screen.height))
  private var mode by mutableStateOf(InputMode.Keyboard)
  private val fingers = LinkedHashMap<Int, Offset>()

  private val platform = object : PlatformContext by PlatformContext.Empty {
    override val windowInfo = object : WindowInfo {
      override val isWindowFocused get() = true
      override val containerSize get() = size
    }

    override val inputModeManager = object : InputModeManager {
      override val inputMode get() = mode

      override fun requestInputMode(inputMode: InputMode): Boolean {
        mode = inputMode
        return true
      }
    }

    override suspend fun startInputMethod(request: PlatformTextInputMethodRequest): Nothing = textInput.run(request)
  }

  private val scene = CanvasLayersComposeScene(
    density = Density(screen.density),
    size = size,
    coroutineContext = MainThread,
    platformContext = platform,
    invalidate = onInvalidate,
  )

  fun setContent(content: @Composable () -> Unit) = scene.setContent(content)

  /** Something changed since the last frame, or is moving. */
  val wantsFrame get() = scene.hasInvalidations()

  fun render(canvas: Canvas, nanos: Long) = scene.render(canvas, nanos)

  fun resize(screen: Screen) {
    size = IntSize(screen.width, screen.height)
    scene.density = Density(screen.density)
    scene.size = size
  }

  /** A key to what has the focus; whether it was taken. */
  fun key(key: Key, down: Boolean): Boolean {
    mode = InputMode.Keyboard
    return scene.sendKeyEvent(KeyEvent(key, if (down) KeyEventType.KeyDown else KeyEventType.KeyUp))
  }

  /** The focus to the next thing in a direction; to the first one, where nothing has it. */
  fun moveFocus(direction: FocusDirection) {
    val focus = scene.focusManager
    if (focus.hasFocus) focus.moveFocus(direction) else focus.takeFocus(FocusDirection.Next)
  }

  /** A finger at a place of the picture (0..1): 0 down, 1 moved, 2 up. */
  fun finger(id: Int, action: Int, x: Float, y: Float) {
    mode = InputMode.Touch
    fingers[id] = Offset(x * size.width, y * size.height)
    scene.sendPointerEvent(
      eventType = when (action) {
        0 -> PointerEventType.Press
        1 -> PointerEventType.Move
        else -> PointerEventType.Release
      },
      pointers = fingers.map { (finger, at) ->
        ComposeScenePointer(PointerId(finger.toLong()), at, pressed = finger != id || action != 2, type = PointerType.Touch)
      },
    )
    if (action == 2) fingers -= id
  }

  fun close() = scene.close()
}
