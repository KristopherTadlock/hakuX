package com.rfandango.haku_x

import android.content.Intent
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.net.Uri
import android.os.Bundle
import android.util.Log
import android.view.KeyEvent
import android.view.MotionEvent
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.SideEffect
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Game
import com.rfandango.haku_x.data.SaveStateStore
import com.rfandango.haku_x.data.hdd.Dashboard
import com.rfandango.haku_x.input.InputCapture
import com.rfandango.haku_x.input.dispatch
import com.rfandango.haku_x.platform.platform
import com.rfandango.haku_x.ui.AndroidScreens
import com.rfandango.haku_x.ui.AppStart
import com.rfandango.haku_x.ui.HakuXHost
import com.rfandango.haku_x.ui.HakuXRoot
import com.rfandango.haku_x.ui.theme.AppTheme
import com.rfandango.haku_x.ui.theme.HakuXTheme
import com.rfandango.haku_x.ui.theme.appInDarkTheme
import com.rfandango.haku_x.ui.theme.isDark
import java.io.File

/**
 * The app's one screen host (Compose: setup, library, settings), and the
 * entry for frontends that launch a game directly (a VIEW intent with the
 * image, or a rom_path extra): those go straight to the core.
 */
class LauncherActivity : ComponentActivity() {
  override fun onCreate(savedInstanceState: Bundle?) {
    super.onCreate(savedInstanceState)
    val start = AppStart(platform)
    if (start.folderReady && launchExternal()) {
      return
    }

    AppTheme.load(platform)
    var windowDark = AppTheme.isDark(this)
    windowTheme(windowDark)
    setContent {
      val dark = appInDarkTheme()
      if (dark != windowDark) {
        SideEffect {
          windowDark = dark
          windowTheme(dark)
        }
      }
      HakuXTheme(dark) {
        HakuXRoot(platform, host, start)
      }
    }
  }

  /** The screens' games and the dashboard: each in the core's activity, and this one closes. */
  private val host = object : HakuXHost {
    override fun launchGame(game: Game) {
      Log.i(TAG, "launch: path=${game.relativePath} uri=${game.uri} size=${game.sizeBytes}")
      platform.storage.persistPermission(game.uri)
      startCore(game.uri, game.relativePath, game.title, launchedExternally = false)
    }

    override fun launchState(game: Game, states: SaveStateStore, slot: Int) {
      Log.i(TAG, "launch: path=${game.relativePath} into savestate slot $slot")
      platform.storage.persistPermission(game.uri)
      /* the state's frame on screen while the core starts (NativeCoreActivity holds it) */
      val held = RelaunchActivity.heldFrame(this@LauncherActivity)
      runCatching { states.thumb(slot).copyTo(held, overwrite = true) }.onFailure { held.delete() }
      startCore(game.uri, game.relativePath, game.title, launchedExternally = false,
                state = states.state(slot).absolutePath)
    }

    override fun launchDashboard() {
      Log.i(TAG, "launch: the dashboard")
      startOnce(Dashboard.URI)
    }

    override fun launchSetup(disc: String) {
      Log.i(TAG, "launch: $disc (Insignia's setup)")
      startOnce(disc)
    }

    /** Not remembered as the last game: no disc, or no library game. */
    private fun startOnce(uri: String) {
      startActivity(Intent(this@LauncherActivity, NativeCoreActivity::class.java)
        .putExtra(NativeCoreActivity.EXTRA_DVD_URI, uri))
      finish()
    }

    override val extras = AndroidScreens(applicationContext)
  }

  /** The system bars' icons and the window behind Compose, light or dark as the app's theme is. */
  private fun windowTheme(dark: Boolean) {
    val bars = if (dark) SystemBarStyle.dark(Color.TRANSPARENT) else SystemBarStyle.light(Color.TRANSPARENT, Color.TRANSPARENT)
    enableEdgeToEdge(statusBarStyle = bars, navigationBarStyle = bars)
    window.setBackgroundDrawable(ColorDrawable(if (dark) DARK_WINDOW else Color.WHITE))
  }

  /** The core runs in its own process; this one is done until the next launch. */
  private fun startCore(
    uri: String,
    relativePath: String?,
    title: String?,
    launchedExternally: Boolean,
    state: String? = null,
  ) {
    AppPrefs(platform).rememberLaunch(uri, relativePath, title)
    startActivity(Intent(this, NativeCoreActivity::class.java).apply {
      putExtra(NativeCoreActivity.EXTRA_DVD_URI, uri)
      putExtra(EXTRA_LAUNCHED_EXTERNALLY, launchedExternally)
      if (state != null) putExtra(NativeCoreActivity.EXTRA_LOADSTATE, state)
      /* a frontend's: the game alone in the app's task (a library left in it
       * goes), so that what's under it when it closes is the frontend */
      if (launchedExternally) addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK)
    })
    finish()
  }

  /* A frontend's launch while the library is open (singleTop). */
  override fun onNewIntent(intent: Intent) {
    super.onNewIntent(intent)
    setIntent(intent)
    if (AppPrefs(platform).gamesFolders.any(platform.storage::hasReadPermission)) {
      launchExternal()
    }
  }

  /** The game a frontend asked for, straight to the core; false: none asked. */
  private fun launchExternal(): Boolean {
    val external = externalGame() ?: return false
    platform.storage.persistPermission(external, write = false)
    startCore(external, null, null, launchedExternally = true)
    return true
  }

  private fun externalGame(): String? {
    intent?.data?.let { return it.toString() }
    val path = intent?.getStringExtra("rom_path") ?: return null
    val file = File(path)
    return if (file.isFile) Uri.fromFile(file).toString() else null
  }

  /* Controllers' events to the controller settings first (InputCapture). */
  override fun dispatchKeyEvent(event: KeyEvent): Boolean =
    InputCapture.dispatch(event) || super.dispatchKeyEvent(event)

  override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean =
    InputCapture.dispatch(event) || super.dispatchGenericMotionEvent(event)

  companion object {
    private const val TAG = "hakuX-library"
    /** The dark theme's background (ui/theme Theme.kt), behind Compose. */
    private const val DARK_WINDOW = 0xFF121212.toInt()
    /** Set when a frontend launched the game (no library to go back to). */
    const val EXTRA_LAUNCHED_EXTERNALLY = "launched_externally"
  }
}
