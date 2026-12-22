package com.rfandango.haku_x.ui.platform

import androidx.compose.runtime.Composable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.unit.Dp
import androidx.navigation.NavController
import com.rfandango.haku_x.data.Pixels
import com.rfandango.haku_x.platform.AppPlatform
import java.io.File

/*
 * What the screens need of the system beyond AppPlatform: Compose's side of
 * it, which a game's preparation (run/PrepareRun) never loads.
 */

/** The platform, to every screen (HakuXRoot provides it). */
val LocalPlatform = staticCompositionLocalOf<AppPlatform> { error("no platform: outside HakuXRoot") }

/** The system's own dark mode; always on where there is none. */
@Composable
expect fun systemInDarkTheme(): Boolean

/** The window is wider than high. */
@Composable
expect fun isLandscape(): Boolean

@Composable
expect fun screenHeight(): Dp

/** A controller or keyboard was used last, not touch. */
@Composable
expect fun keysInUse(): Boolean

/** The screen stays on while this is shown. */
@Composable
expect fun KeepScreenOn()

/** Back does onBack while enabled, before what is under it gets it. */
@Composable
expect fun BackHandler(enabled: Boolean = true, onBack: () -> Unit)

/** Back leaves the screen shown for the one before it; for the root, before its NavHost (Android's does it itself). */
@Composable
expect fun NavBackHandler(nav: NavController)

/**
 * In the content of each dialog and menu: a layer of its own has its own focus, and on Linux the shell
 * moves the topmost one's (LinuxApp.moveFocus). Nothing on Android, whose windows do that.
 */
@Composable
expect fun FocusLayer()

/** On a field of one line: a controller's up and down leave it (Android's fields let it go by themselves). */
@Composable
expect fun Modifier.upDownLeave(): Modifier

/** A picture file; sample: one in so many pixels each way is enough. null: none that can be read. Blocking. */
expect fun decodeImage(file: File, sample: Int = 1): ImageBitmap?

expect fun Pixels.toImageBitmap(): ImageBitmap

/** The files a picker offers. */
enum class FileKind(internal val mimeTypes: Array<String>) {
  ANY(arrayOf("*/*")),
  ZIP(arrayOf("application/zip", "application/x-zip-compressed")),
  /** ZIPs, also those a provider doesn't know as such. */
  ZIP_OR_UNKNOWN(arrayOf("application/zip", "application/x-zip-compressed", "application/octet-stream")),
}

/** Asks for a folder, starting at the one given: onPicked gets it (GamesStorage's string), or null for none. */
@Composable
expect fun rememberFolderPicker(onPicked: (String?) -> Unit): (start: String?) -> Unit

/** Asks for a file to read. */
@Composable
expect fun rememberFilePicker(kind: FileKind, onPicked: (String?) -> Unit): () -> Unit

/** Asks where to save a new ZIP of the name given. */
@Composable
expect fun rememberZipCreator(onPicked: (String?) -> Unit): (name: String) -> Unit

/** Asks for the console's date (2001-2099) and time, from the moment given (ms); onSet gets the one picked. */
@Composable
expect fun rememberClockPicker(onSet: (Long) -> Unit): (from: Long) -> Unit
