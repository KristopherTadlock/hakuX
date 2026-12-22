package com.rfandango.haku_x.ui.platform

import android.app.DatePickerDialog
import android.app.TimePickerDialog
import android.content.Context
import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.text.format.DateFormat
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.input.InputMode
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalInputModeManager
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.navigation.NavController
import com.rfandango.haku_x.data.Pixels
import com.rfandango.haku_x.shared.R
import com.rfandango.haku_x.ui.theme.appInDarkTheme
import java.io.File
import java.util.Calendar
import java.util.GregorianCalendar

@Composable
actual fun systemInDarkTheme() = isSystemInDarkTheme()

@Composable
actual fun isLandscape() = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

@Composable
actual fun screenHeight(): Dp = LocalConfiguration.current.screenHeightDp.dp

@Composable
actual fun keysInUse() = LocalInputModeManager.current.inputMode == InputMode.Keyboard

@Composable
actual fun KeepScreenOn() {
  val view = LocalView.current
  DisposableEffect(Unit) {
    view.keepScreenOn = true
    onDispose { view.keepScreenOn = false }
  }
}

@Composable
actual fun BackHandler(enabled: Boolean, onBack: () -> Unit) = androidx.activity.compose.BackHandler(enabled, onBack)

@Composable
actual fun NavBackHandler(nav: NavController) = Unit

@Composable
actual fun FocusLayer() = Unit

@Composable
actual fun Modifier.upDownLeave(): Modifier = this

actual fun decodeImage(file: File, sample: Int): ImageBitmap? =
  BitmapFactory.decodeFile(file.path, BitmapFactory.Options().apply { inSampleSize = sample })?.asImageBitmap()

actual fun Pixels.toImageBitmap(): ImageBitmap =
  Bitmap.createBitmap(argb, width, height, Bitmap.Config.ARGB_8888).asImageBitmap()

@Composable
actual fun rememberFolderPicker(onPicked: (String?) -> Unit): (String?) -> Unit {
  val launcher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { onPicked(it?.toString()) }
  return { launcher.launch(it?.let(Uri::parse)) }
}

@Composable
actual fun rememberFilePicker(kind: FileKind, onPicked: (String?) -> Unit): () -> Unit {
  val launcher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { onPicked(it?.toString()) }
  return { launcher.launch(kind.mimeTypes) }
}

@Composable
actual fun rememberZipCreator(onPicked: (String?) -> Unit): (String) -> Unit {
  val launcher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) {
    onPicked(it?.toString())
  }
  return { launcher.launch(it) }
}

@Composable
actual fun rememberClockPicker(onSet: (Long) -> Unit): (Long) -> Unit {
  val context = LocalContext.current
  val dark = appInDarkTheme()
  return { pickClock(context, dark, it, onSet) }
}

/** The phone's own pickers (they fit a landscape screen), light or dark as the app is. */
private fun pickClock(context: Context, dark: Boolean, from: Long, onSet: (Long) -> Unit) {
  val c = Calendar.getInstance().apply { timeInMillis = from }
  val style = if (dark) R.style.Theme_HakuX_Picker_Dark else R.style.Theme_HakuX_Picker
  val date = DatePickerDialog(context, style, { _, year, month, day ->
    TimePickerDialog(context, style, { _, hour, minute ->
      c.set(year, month, day, hour, minute, 0)
      c.set(Calendar.MILLISECOND, 0)
      onSet(c.timeInMillis)
    }, c.get(Calendar.HOUR_OF_DAY), c.get(Calendar.MINUTE), DateFormat.is24HourFormat(context)).show()
  }, c.get(Calendar.YEAR), c.get(Calendar.MONTH), c.get(Calendar.DAY_OF_MONTH))
  date.datePicker.minDate = GregorianCalendar(2001, Calendar.JANUARY, 1).timeInMillis
  date.datePicker.maxDate = GregorianCalendar(2099, Calendar.DECEMBER, 31).timeInMillis
  date.show()
}
