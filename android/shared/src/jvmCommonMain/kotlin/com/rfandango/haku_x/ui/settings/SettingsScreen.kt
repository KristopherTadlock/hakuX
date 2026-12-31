package com.rfandango.haku_x.ui.settings

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material3.ListItem
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.PreviousVersion
import com.rfandango.haku_x.data.Updates
import com.rfandango.haku_x.res.R
import com.rfandango.haku_x.res.stringResource
import com.rfandango.haku_x.ui.HostScreens
import com.rfandango.haku_x.ui.common.ActionItem
import com.rfandango.haku_x.ui.common.ChoiceDialog
import com.rfandango.haku_x.ui.common.ConfirmDialog
import com.rfandango.haku_x.ui.common.DeleteButton
import com.rfandango.haku_x.ui.common.Hint
import com.rfandango.haku_x.ui.common.Section
import com.rfandango.haku_x.ui.common.SubScreen
import com.rfandango.haku_x.ui.common.SwitchItem
import com.rfandango.haku_x.ui.common.notify
import com.rfandango.haku_x.ui.platform.LocalPlatform
import com.rfandango.haku_x.ui.platform.rememberClockPicker
import com.rfandango.haku_x.ui.platform.rememberFolderPicker
import com.rfandango.haku_x.ui.theme.AppTheme
import com.rfandango.haku_x.ui.update.UpdateDialog
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** What the core reads at game start, plus the games folders the library scans. */
@Composable
fun SettingsScreen(
  onBack: () -> Unit,
  /** The on-screen controls' editor; null: there are none. */
  onEditControls: (() -> Unit)?,
  onControllers: () -> Unit,
  onHardDisk: () -> Unit,
  onGpuDriver: () -> Unit,
  /** The custom GPU drivers (HostScreens); null: there are none. */
  drivers: HostScreens?,
  /** The first-start screen again: the xemu-based release's data brought over. */
  onMigrate: () -> Unit,
  /** Insignia's setup wizard (Xbox Live). */
  onInsignia: () -> Unit,
) {
  val platform = LocalPlatform.current
  val prefs = remember { AppPrefs(platform) }
  // the xemu-based release left its data here: its migration can run again
  val previous by produceState(false) { value = withContext(Dispatchers.IO) { PreviousVersion(platform).find() != null } }
  val scope = rememberCoroutineScope()

  var folders by remember { mutableStateOf(prefs.gamesFolders) }
  var replacing by remember { mutableStateOf<String?>(null) }     /* the folder a pick replaces; null: adds */
  var removing by remember { mutableStateOf<String?>(null) }
  var uncapped by remember { mutableStateOf(prefs.uncapped) }
  var asyncShaders by remember { mutableStateOf(prefs.asyncShaders) }
  var prebuildShaders by remember { mutableStateOf(prefs.prebuildShaders) }
  var consoleTiming by remember { mutableStateOf(prefs.consoleTiming) }
  var showFps by remember { mutableStateOf(prefs.showFps) }
  var showHitches by remember { mutableStateOf(prefs.showHitches) }
  var scale by remember { mutableIntStateOf(prefs.renderScale) }
  var aspect by remember { mutableStateOf(prefs.aspectRatio) }
  var lines by remember { mutableIntStateOf(prefs.linesDrawn) }
  var linesDialog by remember { mutableStateOf(false) }
  var cutReflections by remember { mutableStateOf(prefs.cutReflections) }
  var cutShadows by remember { mutableStateOf(prefs.cutShadows) }
  var cutLights by remember { mutableStateOf(prefs.cutLights) }
  var cutGlow by remember { mutableStateOf(prefs.cutGlow) }
  var fxaa by remember { mutableStateOf(prefs.fxaa) }
  var upscale by remember { mutableStateOf(prefs.upscaleFilter) }
  var upscaleDialog by remember { mutableStateOf(false) }
  var format by remember { mutableStateOf(prefs.screenFormat) }
  var p480 by remember { mutableStateOf(prefs.video480p) }
  var p720 by remember { mutableStateOf(prefs.video720p) }
  var i1080 by remember { mutableStateOf(prefs.video1080i) }
  var pal60 by remember { mutableStateOf(prefs.pal60) }
  var avPack by remember { mutableStateOf(prefs.avPack) }
  var language by remember { mutableStateOf(prefs.language) }
  var languageDialog by remember { mutableStateOf(false) }
  var clockOffset by remember { mutableStateOf(prefs.clockOffset) }
  var clockDialog by remember { mutableStateOf(false) }
  var updateChecking by remember { mutableStateOf(false) }
  var updateRelease by remember { mutableStateOf<Updates.Release?>(null) }
  var formatDialog by remember { mutableStateOf(false) }
  var cableDialog by remember { mutableStateOf(false) }
  var aspectDialog by remember { mutableStateOf(false) }
  val driver = remember { drivers?.driverLabel() }       /* read again when back from its screen */
  var scaleDialog by remember { mutableStateOf(false) }
  val theme by AppTheme.mode.collectAsState()
  var themeDialog by remember { mutableStateOf(false) }
  val pickClock = rememberClockPicker {
    clockOffset = it - System.currentTimeMillis()
    prefs.clockOffset = clockOffset
  }

  val pickFolder = rememberFolderPicker { uri ->
    val old = replacing
    replacing = null
    if (uri != null) {
      platform.storage.persistPermission(uri)
      prefs.gamesFolders = if (old != null) folders.map { if (it == old) uri else it } else folders + uri
      folders = prefs.gamesFolders
      if (old != null && old !in folders) {
        platform.storage.releasePermission(old)
      }
    }
  }
  val snackbar = remember { SnackbarHostState() }
  /* The folder the logs' ZIP goes to (AppPlatform.logs). */
  val pickLogsFolder = rememberFolderPicker { uri ->
    val logs = platform.logs
    if (uri != null && logs != null) {
      snackbar.notify(scope, platform.getString(R.string.settings_export_logs_working))
      scope.launch {
        val name = withContext(Dispatchers.IO) { logs.export(uri) }
        snackbar.notify(
          scope,
          if (name != null) platform.getString(R.string.settings_export_logs_done, name)
          else platform.getString(R.string.settings_export_logs_failed),
        )
      }
    }
  }
  SubScreen(title = stringResource(R.string.settings_title), onBack = onBack, snackbar = snackbar) { padding ->
    Column(Modifier.padding(padding).fillMaxSize().verticalScroll(rememberScrollState())) {
      Section(stringResource(R.string.settings_section_games))
      for (f in folders) {
        ListItem(
          headlineContent = { Text(platform.storage.folderLabel(f)) },
          supportingContent = { Text(platform.storage.folderPlace(f)) },
          trailingContent = if (folders.size > 1) {
            { DeleteButton(onClick = { removing = f }, description = stringResource(R.string.settings_games_folder_remove)) }
          } else {
            null
          },
          modifier = Modifier.clickable {
            replacing = f
            pickFolder(f)
          },
        )
      }
      // the system's own (AppPlatform.providedGamesFolders): nothing here to change
      for (f in prefs.allGamesFolders - folders.toSet()) {
        ListItem(
          headlineContent = { Text(platform.storage.folderLabel(f)) },
          supportingContent = { Text(stringResource(R.string.settings_games_folder_provided, platform.storage.folderPlace(f))) },
        )
      }
      ActionItem(
        title = stringResource(R.string.settings_games_folder_add),
        summary = stringResource(R.string.settings_games_folder_add_desc),
        icon = Icons.Filled.Add,
      ) {
        replacing = null
        pickFolder(folders.lastOrNull())
      }

      Section(stringResource(R.string.settings_section_controls))
      if (onEditControls != null) {
        ListItem(
          headlineContent = { Text(stringResource(R.string.settings_overlay)) },
          supportingContent = { Text(stringResource(R.string.settings_overlay_desc)) },
          modifier = Modifier.clickable(onClick = onEditControls),
        )
      }
      ListItem(
        headlineContent = { Text(stringResource(R.string.controllers_title)) },
        supportingContent = { Text(stringResource(R.string.controllers_settings_desc)) },
        modifier = Modifier.clickable(onClick = onControllers),
      )

      Section(stringResource(R.string.settings_section_display))
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_theme)) },
        supportingContent = { Text(stringResource(themeLabel(theme))) },
        modifier = Modifier.clickable { themeDialog = true },
      )
      SwitchItem(
        title = stringResource(R.string.settings_uncap),
        summary = stringResource(R.string.settings_uncap_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = uncapped,
        onChange = { uncapped = it; prefs.uncapped = it },
      )
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_aspect)) },
        supportingContent = {
          Text(stringResource(aspectLabel(aspect)) + ". " + stringResource(R.string.settings_applies_next_start))
        },
        modifier = Modifier.clickable { aspectDialog = true },
      )
      SwitchItem(
        title = stringResource(R.string.settings_show_fps),
        summary = stringResource(R.string.settings_show_fps_desc),
        checked = showFps,
        onChange = { showFps = it; prefs.showFps = it },
      )
      if (platform.build.debug) {
        SwitchItem(
          title = stringResource(R.string.settings_show_hitches),
          summary = stringResource(R.string.settings_show_hitches_desc),
          checked = showHitches,
          onChange = { showHitches = it; prefs.showHitches = it },
        )
      }

      Section(stringResource(R.string.settings_section_console))
      ListItem(
        headlineContent = { Text(stringResource(R.string.hdd_title)) },
        supportingContent = { Text(stringResource(R.string.hdd_settings_desc)) },
        modifier = Modifier.clickable(onClick = onHardDisk),
      )
      if (previous) {
        ListItem(
          headlineContent = { Text(stringResource(R.string.settings_migrate)) },
          supportingContent = { Text(stringResource(R.string.settings_migrate_desc)) },
          modifier = Modifier.clickable(onClick = onMigrate),
        )
      }
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_language)) },
        supportingContent = {
          Text(
            languageLabel(language) + ". " + stringResource(R.string.settings_language_desc)
          )
        },
        modifier = Modifier.clickable { languageDialog = true },
      )
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_clock)) },
        supportingContent = { Text(clockLabel(clockOffset) + ". " + stringResource(R.string.settings_clock_desc)) },
        modifier = Modifier.clickable { clockDialog = true },
      )
      if (platform.build.debug) {
        SwitchItem(
          title = stringResource(R.string.settings_console_timing),
          summary = stringResource(R.string.settings_console_timing_desc) + " " +
            stringResource(R.string.settings_applies_next_start),
          checked = consoleTiming,
          onChange = { consoleTiming = it; prefs.consoleTiming = it },
        )
      }

      NetworkSettings(prefs, onInsignia)

      Section(stringResource(R.string.settings_section_console_video))
      Hint(stringResource(R.string.settings_console_video_desc))
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_screen_format)) },
        supportingContent = { Text(stringResource(formatLabel(format))) },
        modifier = Modifier.clickable { formatDialog = true },
      )
      SwitchItem(
        title = stringResource(R.string.settings_480p),
        summary = stringResource(R.string.settings_480p_desc),
        checked = p480,
        onChange = { p480 = it; prefs.video480p = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_720p),
        summary = stringResource(R.string.settings_720p_desc),
        checked = p720,
        onChange = { p720 = it; prefs.video720p = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_1080i),
        summary = stringResource(R.string.settings_1080i_desc),
        checked = i1080,
        onChange = { i1080 = it; prefs.video1080i = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_pal60),
        summary = stringResource(R.string.settings_pal60_desc),
        checked = pal60,
        onChange = { pal60 = it; prefs.pal60 = it },
      )
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_av_cable)) },
        supportingContent = { Text(stringResource(cableLabel(avPack))) },
        modifier = Modifier.clickable { cableDialog = true },
      )

      Section(stringResource(R.string.settings_section_graphics))
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_scale)) },
        supportingContent = {
          Text(
            stringResource(R.string.settings_scale_value, scale) + ". " +
              stringResource(R.string.settings_applies_next_start)
          )
        },
        modifier = Modifier.clickable { scaleDialog = true },
      )
      SwitchItem(
        title = stringResource(R.string.settings_fxaa),
        summary = stringResource(R.string.settings_fxaa_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = fxaa,
        onChange = { fxaa = it; prefs.fxaa = it },
      )
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_upscale)) },
        supportingContent = {
          Text(
            stringResource(upscaleLabel(upscale)) + ". " + stringResource(R.string.settings_upscale_desc) + " " +
              stringResource(R.string.settings_applies_next_start)
          )
        },
        modifier = Modifier.clickable { upscaleDialog = true },
      )
      SwitchItem(
        title = stringResource(R.string.settings_async_shaders),
        summary = stringResource(R.string.settings_async_shaders_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = asyncShaders,
        onChange = { asyncShaders = it; prefs.asyncShaders = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_prebuild_shaders),
        summary = stringResource(R.string.settings_prebuild_shaders_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = prebuildShaders,
        onChange = { prebuildShaders = it; prefs.prebuildShaders = it },
      )
      if (drivers != null && driver != null) {
        ListItem(
          headlineContent = { Text(stringResource(R.string.settings_gpu_driver_title)) },
          supportingContent = { Text(driver) },
          modifier = Modifier.clickable(enabled = drivers.customDrivers, onClick = onGpuDriver),
        )
      }

      Section(stringResource(R.string.settings_section_hacks))
      ListItem(
        headlineContent = { Text(stringResource(R.string.settings_lines)) },
        supportingContent = {
          Text(
            "$lines. " + stringResource(R.string.settings_lines_desc) + " " +
              stringResource(R.string.settings_applies_next_start)
          )
        },
        modifier = Modifier.clickable { linesDialog = true },
      )
      SwitchItem(
        title = stringResource(R.string.settings_cut_reflections),
        summary = stringResource(R.string.settings_cut_reflections_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = cutReflections,
        onChange = { cutReflections = it; prefs.cutReflections = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_cut_shadows),
        summary = stringResource(R.string.settings_cut_shadows_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = cutShadows,
        onChange = { cutShadows = it; prefs.cutShadows = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_cut_lights),
        summary = stringResource(R.string.settings_cut_lights_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = cutLights,
        onChange = { cutLights = it; prefs.cutLights = it },
      )
      SwitchItem(
        title = stringResource(R.string.settings_cut_glow),
        summary = stringResource(R.string.settings_cut_glow_desc) + " " +
          stringResource(R.string.settings_applies_next_start),
        checked = cutGlow,
        onChange = { cutGlow = it; prefs.cutGlow = it },
      )

      if (platform.updater != null) {
        Section(stringResource(R.string.settings_section_updates))
        ListItem(
          headlineContent = { Text(stringResource(R.string.settings_update_check)) },
          supportingContent = {
            Text(
              if (updateChecking) stringResource(R.string.settings_update_checking)
              else stringResource(R.string.settings_update_check_desc, Updates.installedVersion(platform))
            )
          },
          modifier = Modifier.clickable(enabled = !updateChecking) {
            updateChecking = true
            scope.launch {
              val found = runCatching { Updates.check(platform) }
              updateChecking = false
              found.onSuccess { release ->
                if (release != null) {
                  updateRelease = release
                } else {
                  snackbar.notify(scope, platform.getString(R.string.update_none, Updates.installedVersion(platform)))
                }
              }.onFailure {
                snackbar.notify(
                  scope, platform.getString(R.string.update_check_failed, it.message ?: it.javaClass.simpleName),
                )
              }
            }
          },
        )
      }

      if (platform.logs != null) {
        Section(stringResource(R.string.settings_section_logs))
        ListItem(
          headlineContent = { Text(stringResource(R.string.settings_export_logs)) },
          supportingContent = { Text(stringResource(R.string.settings_export_logs_desc)) },
          modifier = Modifier.clickable { pickLogsFolder(null) },
        )
      }
    }
  }

  if (languageDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_language),
      options = LANGUAGES.map { it to languageLabel(it) },
      current = language,
      onPick = { language = it; prefs.language = it; languageDialog = false },
      onDismiss = { languageDialog = false },
    )
  }
  updateRelease?.let { UpdateDialog(it, onDismiss = { updateRelease = null }) }
  if (clockDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_clock),
      options = listOf(false to stringResource(R.string.settings_clock_phone),
                       true to stringResource(R.string.settings_clock_set_pick)),
      current = clockOffset != null,
      onPick = { set ->
        clockDialog = false
        if (set) {
          pickClock(System.currentTimeMillis() + (clockOffset ?: 0L))
        } else {
          clockOffset = null
          prefs.clockOffset = null
        }
      },
      onDismiss = { clockDialog = false },
    )
  }
  if (formatDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_screen_format),
      options = FORMATS.map { it to stringResource(formatLabel(it)) },
      current = format,
      onPick = { format = it; prefs.screenFormat = it; formatDialog = false },
      onDismiss = { formatDialog = false },
    )
  }
  if (cableDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_av_cable),
      options = CABLES.map { it to stringResource(cableLabel(it)) },
      current = avPack,
      onPick = { avPack = it; prefs.avPack = it; cableDialog = false },
      onDismiss = { cableDialog = false },
    )
  }
  if (aspectDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_aspect),
      options = ASPECTS.map { it to stringResource(aspectLabel(it)) },
      current = aspect,
      onPick = { aspect = it; prefs.aspectRatio = it; aspectDialog = false },
      onDismiss = { aspectDialog = false },
    )
  }
  if (linesDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_lines),
      options = LINES.map { it to "$it" },
      current = lines,
      onPick = { lines = it; prefs.linesDrawn = it; linesDialog = false },
      onDismiss = { linesDialog = false },
    )
  }
  if (upscaleDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_upscale),
      options = UPSCALERS.map { it to stringResource(upscaleLabel(it)) },
      current = upscale,
      onPick = { upscale = it; prefs.upscaleFilter = it; upscaleDialog = false },
      onDismiss = { upscaleDialog = false },
    )
  }
  if (scaleDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_scale),
      options = SCALES.map { it to scaleLabel(it) },
      current = scale,
      onPick = { scale = it; prefs.renderScale = it; scaleDialog = false },
      onDismiss = { scaleDialog = false },
    )
  }
  if (themeDialog) {
    ChoiceDialog(
      title = stringResource(R.string.settings_theme),
      options = THEMES.map { it to stringResource(themeLabel(it)) },
      current = theme,
      onPick = { AppTheme.set(platform, it); themeDialog = false },
      onDismiss = { themeDialog = false },
    )
  }
  removing?.let { f ->
    ConfirmDialog(
      title = stringResource(R.string.settings_games_folder_remove),
      text = stringResource(R.string.settings_games_folder_remove_text, platform.storage.folderPlace(f)),
      confirm = stringResource(R.string.settings_games_folder_remove_confirm),
      onConfirm = {
        prefs.gamesFolders = folders - f
        folders = prefs.gamesFolders
        platform.storage.releasePermission(f)
        removing = null
      },
      onDismiss = { removing = null },
    )
  }
}

/** The app's themes: the phone's, light, dark. */
private val THEMES = listOf(AppPrefs.THEME_SYSTEM, AppPrefs.THEME_LIGHT, AppPrefs.THEME_DARK)

private fun themeLabel(value: String) = when (value) {
  AppPrefs.THEME_LIGHT -> R.string.settings_theme_light
  AppPrefs.THEME_DARK -> R.string.settings_theme_dark
  else -> R.string.settings_theme_system
}

/** The render scales: native, then 2x to 4x. */
internal val SCALES = (1..4).toList()
internal val LINES = listOf(480, 360, 240)

@Composable
internal fun scaleLabel(value: Int) = if (value == 1) stringResource(R.string.settings_scale_native) else "${value}x"

internal val ASPECTS = listOf("auto", "4:3", "16:9", "stretch")

internal val UPSCALERS = listOf(AppPrefs.UPSCALE_BILINEAR, AppPrefs.UPSCALE_SGSR)
internal val FORMATS = listOf(AppPrefs.FORMAT_NORMAL, AppPrefs.FORMAT_LETTERBOX, AppPrefs.FORMAT_WIDESCREEN)
internal val CABLES = listOf(AppPrefs.AV_HDTV, AppPrefs.AV_STANDARD, AppPrefs.AV_SVIDEO)
internal val LANGUAGES = listOf(AppPrefs.LANG_AUTO) + AppPrefs.XBOX_LANGUAGES

/* Each language in its own words, as the dashboard lists them. */
private val LANGUAGE_NAMES = mapOf(
  "en" to "English",
  "ja" to "日本語",
  "de" to "Deutsch",
  "fr" to "Français",
  "es" to "Español",
  "it" to "Italiano",
  "ko" to "한국어",
  "zh" to "中文（繁體）",
  "pt" to "Português",
)

@Composable
internal fun languageLabel(value: String) =
  if (value == AppPrefs.LANG_AUTO) {
    stringResource(R.string.settings_language_auto, LANGUAGE_NAMES.getValue(AppPrefs.autoLanguage(LocalPlatform.current)))
  } else {
    LANGUAGE_NAMES[value] ?: value
  }

/** The console's clock: the phone's time, or the time set by hand it shows now. */
@Composable
private fun clockLabel(offset: Long?) =
  if (offset == null) {
    stringResource(R.string.settings_clock_phone)
  } else {
    val now = System.currentTimeMillis() + offset
    stringResource(
      R.string.settings_clock_set,
      LocalPlatform.current.formats.dayAndTime(now, year = true),
    )
  }

internal fun formatLabel(value: String) = when (value) {
  AppPrefs.FORMAT_LETTERBOX -> R.string.settings_format_letterbox
  AppPrefs.FORMAT_WIDESCREEN -> R.string.settings_format_widescreen
  else -> R.string.settings_format_normal
}

internal fun cableLabel(value: String) = when (value) {
  AppPrefs.AV_STANDARD -> R.string.settings_av_standard
  AppPrefs.AV_SVIDEO -> R.string.settings_av_svideo
  else -> R.string.settings_av_hdtv
}

internal fun upscaleLabel(value: String) = when (value) {
  AppPrefs.UPSCALE_SGSR -> R.string.settings_upscale_sgsr
  else -> R.string.settings_upscale_bilinear
}

internal fun aspectLabel(value: String) = when (value) {
  "4:3" -> R.string.settings_aspect_4_3
  "16:9" -> R.string.settings_aspect_16_9
  "stretch" -> R.string.settings_aspect_stretch
  else -> R.string.settings_aspect_auto
}
