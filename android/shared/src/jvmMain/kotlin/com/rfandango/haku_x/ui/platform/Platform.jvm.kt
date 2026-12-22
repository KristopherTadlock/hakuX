package com.rfandango.haku_x.ui.platform

import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asComposeImageBitmap
import androidx.compose.ui.graphics.toComposeImageBitmap
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.unit.Dp
import androidx.navigation.NavController
import androidx.navigation.compose.currentBackStackEntryAsState
import com.rfandango.haku_x.data.Pixels
import java.io.File
import org.jetbrains.skia.Bitmap
import org.jetbrains.skia.ColorAlphaType
import org.jetbrains.skia.ColorInfo
import org.jetbrains.skia.ColorSpace
import org.jetbrains.skia.ColorType
import org.jetbrains.skia.Image
import org.jetbrains.skia.ImageInfo
import org.jetbrains.skia.SamplingMode

@Composable
actual fun systemInDarkTheme() = true

@Composable
actual fun isLandscape() = LocalWindowInfo.current.containerSize.let { it.width > it.height }

@Composable
actual fun screenHeight(): Dp = with(LocalDensity.current) { LocalWindowInfo.current.containerSize.height.toDp() }

/** The app starts under a controller, and touch leaves the focus where it is. */
@Composable
actual fun keysInUse() = true

/** The screen's time is the session's. */
@Composable
actual fun KeepScreenOn() = Unit

@Composable
actual fun BackHandler(enabled: Boolean, onBack: () -> Unit) {
  val handlers = LocalBackHandlers.current
  val handler = remember { BackHandlers.Handler() }
  SideEffect {
    handler.enabled = enabled
    handler.onBack = onBack
  }
  DisposableEffect(handlers) {
    handlers.add(handler)
    onDispose { handlers.remove(handler) }
  }
}

@Composable
actual fun NavBackHandler(nav: NavController) {
  val entry by nav.currentBackStackEntryAsState()
  BackHandler(enabled = entry != null && nav.previousBackStackEntry != null) { nav.popBackStack() }
}

@Composable
actual fun FocusLayer() {
  val layers = LocalFocusLayers.current
  val focus = LocalFocusManager.current
  DisposableEffect(layers, focus) {
    layers.add(focus)
    onDispose { layers.remove(focus) }
  }
}

@Composable
actual fun Modifier.upDownLeave(): Modifier {
  val focus = LocalFocusManager.current
  return onPreviewKeyEvent { e ->
    val direction = when (e.key) {
      Key.DirectionUp -> FocusDirection.Up
      Key.DirectionDown -> FocusDirection.Down
      else -> return@onPreviewKeyEvent false
    }
    if (e.type == KeyEventType.KeyDown) focus.moveFocus(direction)
    true
  }
}

actual fun decodeImage(file: File, sample: Int): ImageBitmap? = runCatching {
  val image = Image.makeFromEncoded(file.readBytes())
  if (sample <= 1) return@runCatching image.toComposeImageBitmap()
  val small = Bitmap()
  small.allocN32Pixels(maxOf(1, image.width / sample), maxOf(1, image.height / sample))
  check(image.scalePixels(small.peekPixels()!!, SamplingMode.LINEAR, false))
  small.asComposeImageBitmap()
}.getOrNull()

actual fun Pixels.toImageBitmap(): ImageBitmap {
  val bytes = ByteArray(argb.size * 4)
  for ((i, p) in argb.withIndex()) for (k in 0..3) bytes[i * 4 + k] = (p ushr (8 * k)).toByte()
  val info = ImageInfo(ColorInfo(ColorType.BGRA_8888, ColorAlphaType.UNPREMUL, ColorSpace.sRGB), width, height)
  return Bitmap().apply {
    allocPixels(info)
    installPixels(bytes)
  }.asComposeImageBitmap()
}

@Composable
actual fun rememberFolderPicker(onPicked: (String?) -> Unit): (String?) -> Unit {
  var open by remember { mutableStateOf<Browse?>(null) }
  open?.let { b ->
    FileBrowser(b) {
      open = null
      onPicked(it)
    }
  }
  return { open = Browse.Folder(it) }
}

@Composable
actual fun rememberFilePicker(kind: FileKind, onPicked: (String?) -> Unit): () -> Unit {
  var open by remember { mutableStateOf<Browse?>(null) }
  open?.let { b ->
    FileBrowser(b) {
      open = null
      onPicked(it)
    }
  }
  return { open = Browse.OpenFile(if (kind == FileKind.ANY) null else "zip") }
}

@Composable
actual fun rememberZipCreator(onPicked: (String?) -> Unit): (String) -> Unit {
  var open by remember { mutableStateOf<Browse?>(null) }
  open?.let { b ->
    FileBrowser(b) {
      open = null
      onPicked(it)
    }
  }
  return { open = Browse.Save(it) }
}

@Composable
actual fun rememberClockPicker(onSet: (Long) -> Unit): (Long) -> Unit {
  var from by remember { mutableStateOf<Long?>(null) }
  from?.let { f ->
    ClockDialog(f) {
      from = null
      if (it != null) onSet(it)
    }
  }
  return { from = it }
}
