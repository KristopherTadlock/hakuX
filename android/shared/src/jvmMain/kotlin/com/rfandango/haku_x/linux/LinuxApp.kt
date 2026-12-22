package com.rfandango.haku_x.linux

import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.platform.UriHandler
import androidx.compose.ui.text.font.FontFamily
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.ViewModelStore
import androidx.lifecycle.ViewModelStoreOwner
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.viewmodel.compose.LocalViewModelStoreOwner
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Game
import com.rfandango.haku_x.data.SaveStateStore
import com.rfandango.haku_x.input.InputCapture
import com.rfandango.haku_x.input.PadInput
import com.rfandango.haku_x.platform.LinuxPads
import com.rfandango.haku_x.platform.LinuxPlatform
import com.rfandango.haku_x.res.R
import com.rfandango.haku_x.res.stringResource
import com.rfandango.haku_x.ui.AppStart
import com.rfandango.haku_x.ui.HakuXHost
import com.rfandango.haku_x.ui.HakuXRoot
import com.rfandango.haku_x.ui.common.AppDialog
import com.rfandango.haku_x.ui.common.rememberFocusOnShow
import com.rfandango.haku_x.ui.platform.BackHandlers
import com.rfandango.haku_x.ui.platform.FocusLayer
import com.rfandango.haku_x.ui.platform.FocusLayers
import com.rfandango.haku_x.ui.platform.LocalBackHandlers
import com.rfandango.haku_x.ui.platform.LocalFocusLayers
import com.rfandango.haku_x.ui.platform.LocalPlatform
import com.rfandango.haku_x.ui.theme.AppTheme
import com.rfandango.haku_x.ui.theme.HakuXTheme
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * The app on Linux, as the shell shows it (docs/linux/design/03-shared-app.md): the shared screens, with
 * what Android's LauncherActivity and system give them. Made and called on the shell's main thread.
 *
 * font: the texts'; null: Skia's own choice. exit: ends the app with this code, from any thread: 10 once
 * cache/run/next.args is written (a game was chosen).
 */
class LinuxApp(
  private val platform: LinuxPlatform,
  private val font: FontFamily?,
  private val exit: (Int) -> Unit,
) {
  private val owner = Owner()
  private val backs = BackHandlers()
  private val focus = FocusLayers()
  /** Each controller's axes as last told, by its event number: a movement comes one axis at a time. */
  private val axes = HashMap<Int, FloatArray>()
  private val start: AppStart
  private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)

  /** A game is being started: a second press starts no other. */
  private var starting = false
  /** Why the game chosen can't start. */
  private var failure by mutableStateOf<String?>(null)
  /** A web page's address: there is no browser to open it in. */
  private var link by mutableStateOf<String?>(null)

  init {
    PrepareRun.takeInChanges(platform)
    AppTheme.load(platform)
    start = AppStart(platform)
  }

  /** The whole window: its own theme, lifecycle and view models. */
  @Composable
  fun Content() {
    val links = object : UriHandler {
      override fun openUri(uri: String) {
        link = uri
      }
    }
    CompositionLocalProvider(
      LocalPlatform provides platform,
      LocalLifecycleOwner provides owner,
      LocalViewModelStoreOwner provides owner,
      LocalBackHandlers provides backs,
      LocalFocusLayers provides focus,
      LocalUriHandler provides links,
    ) {
      FocusLayer()
      DisposableEffect(Unit) {
        owner.resume()
        onDispose {}
      }
      HakuXTheme(font = font) {
        Surface(Modifier.fillMaxSize()) {
          HakuXRoot(platform, host, start)
        }
        failure?.let { Notice(stringResource(R.string.run_failed_title), it) { failure = null } }
        link?.let { Notice(stringResource(R.string.link_title), it) { link = null } }
      }
    }
  }

  @Composable
  private fun Notice(title: String, text: String, onClose: () -> Unit) {
    val ok = rememberFocusOnShow()
    AppDialog(
      onDismissRequest = onClose,
      title = { Text(title) },
      text = { SelectionContainer { Text(text) } },
      confirmButton = {
        TextButton(onClick = onClose, modifier = Modifier.focusRequester(ok)) { Text(stringResource(R.string.common_ok)) }
      },
    )
  }

  /** Back, where no dialog or menu took it as Escape. false: nothing to go back to, the app ends (0). */
  fun back(): Boolean = backs.back()

  /**
   * A controller's SDL gamepad button, before the shell acts on it. node: its /dev/input/eventN. true: the
   * mapping screen took it, and it does nothing else.
   */
  fun padButton(node: String, button: Int, down: Boolean): Boolean {
    val id = LinuxPads.eventNumber(node) ?: return false
    return InputCapture.dispatch(PadInput.Key(id, button, down))
  }

  /** The same for an SDL gamepad axis, -1..1. */
  fun padAxis(node: String, axis: Int, value: Float): Boolean {
    val id = LinuxPads.eventNumber(node) ?: return false
    val now = axes.getOrPut(id) { FloatArray(PAD_AXES) }
    if (axis in now.indices) now[axis] = value
    return InputCapture.dispatch(PadInput.Motion(id) { now.getOrElse(it) { 0f } })
  }

  /** A controller came or went. */
  fun padsChanged() {
    axes.clear()
    platform.linuxPads.changed()
  }

  /** The focus in the topmost dialog or menu, else the screen. false: nothing there to move to. */
  fun moveFocus(direction: FocusDirection): Boolean = focus.move(direction)

  /** The window is gone: the view models end. */
  fun close() {
    scope.cancel()
    owner.destroy()
  }

  private val host = object : HakuXHost {
    override fun launchGame(game: Game) = startGame {
      AppPrefs(platform).rememberLaunch(game.uri, game.relativePath, game.title)
      PrepareRun.disc(platform, game.uri)
    }

    override fun launchState(game: Game, states: SaveStateStore, slot: Int) = startGame {
      AppPrefs(platform).rememberLaunch(game.uri, game.relativePath, game.title)
      PrepareRun.disc(platform, game.uri, states.state(slot).absolutePath)
    }

    override fun launchDashboard() = startGame { PrepareRun.dashboard(platform, toLibrary = true) }

    override fun launchSetup(disc: String) = startGame {
      // not a library game: not remembered as the last one
      PrepareRun.disc(platform, disc)
    }
  }

  /** prepare makes the game's files (it reads the disc and may unpack mods: off the main thread). */
  private fun startGame(prepare: () -> String?) {
    if (starting) return
    starting = true
    scope.launch {
      val error = withContext(Dispatchers.IO) { runCatching(prepare).getOrElse { it.message ?: it.toString() } }
      if (error == null) {
        exit(GAME)
      } else {
        failure = error
        starting = false
      }
    }
  }

  /** Android's activity, to the screens: resumed from the first frame to the end. */
  private class Owner : LifecycleOwner, ViewModelStoreOwner {
    private val registry = LifecycleRegistry(this)
    override val lifecycle: Lifecycle get() = registry
    override val viewModelStore = ViewModelStore()

    fun resume() {
      if (registry.currentState == Lifecycle.State.INITIALIZED) registry.currentState = Lifecycle.State.RESUMED
    }

    fun destroy() {
      if (registry.currentState == Lifecycle.State.DESTROYED) return
      // never shown: it can't end what hasn't begun
      if (registry.currentState != Lifecycle.State.INITIALIZED) registry.currentState = Lifecycle.State.DESTROYED
      viewModelStore.clear()
    }
  }

  private companion object {
    /** The exit code that starts the game program (01-run-contract.md). */
    const val GAME = 10
    /** SDL_GAMEPAD_AXIS_COUNT. */
    const val PAD_AXES = 6
  }
}
