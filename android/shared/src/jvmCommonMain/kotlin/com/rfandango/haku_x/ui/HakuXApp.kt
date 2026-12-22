package com.rfandango.haku_x.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.navigation.NavBackStackEntry
import androidx.navigation.NavType
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import androidx.navigation.navArgument
import androidx.savedstate.read
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.GameOverrides
import com.rfandango.haku_x.data.Updates
import com.rfandango.haku_x.res.R
import com.rfandango.haku_x.res.stringResource
import com.rfandango.haku_x.ui.common.ConfirmDialog
import com.rfandango.haku_x.ui.controllers.ControllerMappingScreen
import com.rfandango.haku_x.ui.controllers.ControllersScreen
import com.rfandango.haku_x.ui.hdd.HddScreen
import com.rfandango.haku_x.ui.insignia.InsigniaWizard
import com.rfandango.haku_x.ui.library.LibraryScreen
import com.rfandango.haku_x.ui.mods.ModsScreen
import com.rfandango.haku_x.ui.platform.LocalPlatform
import com.rfandango.haku_x.ui.platform.NavBackHandler
import com.rfandango.haku_x.ui.settings.GameSettingsScreen
import com.rfandango.haku_x.ui.settings.SettingsScreen
import com.rfandango.haku_x.ui.setup.MigrateScreen
import com.rfandango.haku_x.ui.setup.SetupScreen
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private object Routes {
  const val MIGRATE = "migrate"
  /** The migration again, from the settings: back there when done. */
  const val MIGRATE_AGAIN = "migrate_again"
  const val SETUP = "setup"
  const val LIBRARY = "library"
  const val SETTINGS = "settings"
  const val CONTROLS = "controls"
  const val CONTROLLERS = "controllers"
  const val HDD = "hdd"
  const val GPU_DRIVER = "gpu_driver"
  /** Insignia's setup wizard (Xbox Live). */
  const val INSIGNIA = "insignia"
  /** One controller's mapping: its input device id. */
  const val MAPPING = "mapping/{id}"

  fun mapping(id: Int) = "mapping/$id"
  /** One game's settings: its override key and its title. */
  const val GAME = "game?key={key}&title={title}"

  fun game(key: String, title: String) = "game?key=${encoded(key)}&title=${encoded(title)}"
  /** One disc's mods and cheats: its game key and title. */
  const val MODS = "mods?key={key}&title={title}"

  fun mods(key: String, title: String) = "mods?key=${encoded(key)}&title=${encoded(title)}"
}

/** A route's argument: every byte but letters and digits escaped. */
private fun encoded(s: String) = s.toByteArray().joinToString("") { b ->
  val c = b.toInt().toChar()
  if (c in 'a'..'z' || c in 'A'..'Z' || c in '0'..'9') "$c" else "%%%02X".format(b)
}

/**
 * The app's screens: the first start after the update from the xemu-based release (its data brought
 * over), first-run setup, the game library, the settings, a game's settings.
 */
@Composable
internal fun HakuXApp(
  host: HakuXHost,
  needsMigration: Boolean,
  needsSetup: Boolean,
  /** Insignia's setup started a game that has closed: the setup opens again, over the library. */
  openInsignia: Boolean = false,
) {
  val nav = rememberNavController()
  // A newer release on GitHub, looked for once as the app's screens start: told in a toast, the
  // library's update button then shows it (Updates).
  val platform = LocalPlatform.current
  LaunchedEffect(Unit) {
    platform.updater?.let { updater -> Updates.checkAtStart(platform)?.let(updater::announce) }
  }
  val start = when {
    needsMigration -> Routes.MIGRATE
    needsSetup -> Routes.SETUP
    else -> Routes.LIBRARY
  }
  LaunchedEffect(Unit) {
    if (openInsignia && start == Routes.LIBRARY) nav.navigate(Routes.INSIGNIA)
  }
  val extras = host.extras
  NavBackHandler(nav)
  NavHost(nav, startDestination = start) {
    composable(Routes.MIGRATE) {
      MigrateScreen(
        onDone = {
          nav.navigate(if (needsSetup) Routes.SETUP else Routes.LIBRARY) { popUpTo(Routes.MIGRATE) { inclusive = true } }
        },
        driverName = extras?.let { it::driverName },
      )
    }
    composable(Routes.SETUP) {
      SetupScreen(onDone = {
        nav.navigate(Routes.LIBRARY) { popUpTo(Routes.SETUP) { inclusive = true } }
      })
    }
    composable(Routes.LIBRARY) {
      // once, on a Qualcomm phone running on its own driver older than Vulkan 1.3: Turnip recommended
      var turnipNote by remember { mutableStateOf(false) }
      LaunchedEffect(Unit) {
        val prefs = AppPrefs(platform)
        if (extras != null && !prefs.turnipNoteShown && withContext(Dispatchers.IO) { extras.turnipRecommended() }) {
          prefs.turnipNoteShown = true
          turnipNote = true
        }
      }
      if (turnipNote) {
        ConfirmDialog(
          title = stringResource(R.string.turnip_note_title),
          text = stringResource(R.string.turnip_note_text),
          confirm = stringResource(R.string.turnip_note_open),
          dismiss = stringResource(R.string.turnip_note_later),
          onConfirm = {
            turnipNote = false
            nav.navigate(Routes.GPU_DRIVER)
          },
          onDismiss = { turnipNote = false },
        )
      }
      LibraryScreen(
        onLaunch = host::launchGame,
        onLoadState = host::launchState,
        onDashboard = host::launchDashboard,
        onOpenSettings = { nav.navigate(Routes.SETTINGS) },
        onGameSettings = { game, disc ->
          val key = GameOverrides.gameKey(disc?.titleId ?: 0L, disc?.version ?: 0L, game.relativePath)
          nav.navigate(Routes.game(key, game.title))
        },
        onMods = { game, disc ->
          val key = GameOverrides.gameKey(disc.titleId, disc.version, game.relativePath)
          nav.navigate(Routes.mods(key, game.title))
        },
      )
    }
    composable(
      Routes.MODS,
      arguments = listOf(
        navArgument("key") { type = NavType.StringType; defaultValue = "" },
        navArgument("title") { type = NavType.StringType; defaultValue = "" },
      ),
    ) { entry ->
      ModsScreen(
        gameKey = entry.text("key"),
        title = entry.text("title"),
        onBack = { nav.popBackStack() },
      )
    }
    composable(Routes.SETTINGS) {
      SettingsScreen(
        onBack = { nav.popBackStack() },
        onEditControls = extras?.let { { nav.navigate(Routes.CONTROLS) } },
        onControllers = { nav.navigate(Routes.CONTROLLERS) },
        onHardDisk = { nav.navigate(Routes.HDD) },
        onGpuDriver = { nav.navigate(Routes.GPU_DRIVER) },
        drivers = extras,
        onMigrate = { nav.navigate(Routes.MIGRATE_AGAIN) },
        onInsignia = { nav.navigate(Routes.INSIGNIA) },
      )
    }
    composable(Routes.INSIGNIA) {
      InsigniaWizard(
        onBack = { nav.popBackStack() },
        onLaunchDashboard = host::launchDashboard,
        onLaunchSetup = host::launchSetup,
      )
    }
    if (extras != null) {
      composable(Routes.GPU_DRIVER) {
        extras.GpuDriver(onBack = { nav.popBackStack() })
      }
      composable(Routes.CONTROLS) {
        extras.ControlsEditor(onClose = { nav.popBackStack() })
      }
    }
    composable(Routes.MIGRATE_AGAIN) {
      MigrateScreen(onDone = { nav.popBackStack() }, driverName = extras?.let { it::driverName })
    }
    composable(Routes.HDD) {
      HddScreen(onBack = { nav.popBackStack() })
    }
    composable(Routes.CONTROLLERS) {
      ControllersScreen(onBack = { nav.popBackStack() }, onMap = { nav.navigate(Routes.mapping(it)) })
    }
    composable(Routes.MAPPING, arguments = listOf(navArgument("id") { type = NavType.StringType })) { entry ->
      ControllerMappingScreen(deviceId = entry.text("id").toIntOrNull() ?: -1, onBack = { nav.popBackStack() })
    }
    composable(
      Routes.GAME,
      arguments = listOf(
        navArgument("key") { type = NavType.StringType; defaultValue = "" },
        navArgument("title") { type = NavType.StringType; defaultValue = "" },
      ),
    ) { entry ->
      GameSettingsScreen(
        gameKey = entry.text("key"),
        title = entry.text("title"),
        onBack = { nav.popBackStack() },
      )
    }
  }
}

private fun NavBackStackEntry.text(name: String): String =
  arguments?.read { getStringOrNull(name) }.orEmpty()
