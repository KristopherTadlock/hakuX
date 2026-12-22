package com.rfandango.haku_x.linux.shell

import androidx.compose.runtime.snapshots.Snapshot
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.input.key.Key
import com.rfandango.haku_x.linux.input.KeyTarget
import com.rfandango.haku_x.linux.input.Keys
import com.rfandango.haku_x.linux.input.TextInput
import kotlinx.coroutines.CompletableDeferred
import sun.misc.Signal
import java.io.File

/**
 * The library's window from its opening to its end: input to the screens, and
 * a frame only when something changed. An idle screen draws nothing and waits
 * for its devices (shell_jni.c wait_input).
 */
internal class Shell(private val makeApp: (Shell) -> ShellApp) {
  private val events = SdlEvents()
  private val pads = LinkedHashMap<Int, PadInfo>()
  private val textInput = TextInput(Sdl::setTyping)
  private val keys = Keys(Target())

  private lateinit var app: ShellApp
  private lateinit var window: SkiaWindow
  private lateinit var scene: SceneHost

  @Volatile private var exitCode: Int? = null
  private var redraw = true
  private var nextFrameAt = 0L
  private var shot: Pair<File, CompletableDeferred<Unit>>? = null

  val stats = Stats()

  /** Ends the app with an exit code of the run contract; from any thread. */
  fun exit(code: Int) {
    exitCode = code
    Sdl.wake()
  }

  /** The exit code. */
  fun run(): Int {
    MainThread.become(Sdl::wake)
    val (width, height) = System.getenv("HAKUX_WINDOW")?.split('x')?.mapNotNull(String::toIntOrNull)
      ?.takeIf { it.size == 2 } ?: listOf(0, 0)
    Sdl.open(width, height)
    // the game program needs the display next, or something else does
    for (name in listOf("TERM", "INT", "HUP")) Signal.handle(Signal(name)) { exit(0) }
    window = SkiaWindow(readScreen())
    scene = SceneHost(window.screen, textInput) { Sdl.wake() }
    app = makeApp(this)
    scene.setContent { app.Content() }
    Script.fromEnvironment()?.start(this)
    try {
      while (exitCode == null) round()
      return exitCode!!
    } finally {
      scene.close()
      window.close()
      Sdl.close()
    }
  }

  private fun round() {
    val now = nowMs()
    val timeout = when {
      !MainThread.idle -> 0
      wantsFrame -> (nextFrameAt - now).coerceAtLeast(0)
      else -> keys.nextIn(now) ?: -1
    }
    events.wait(timeout.toInt()).forEach(::handle)
    MainThread.drain()
    keys.repeat(nowMs())
    Snapshot.sendApplyNotifications()
    if (wantsFrame && nowMs() >= nextFrameAt && exitCode == null) frame()
  }

  private val wantsFrame get() = redraw || shot != null || scene.wantsFrame

  private fun frame() {
    // the swap waits for the display; this is for where it doesn't
    nextFrameAt = nowMs() + 800 / window.screen.hz
    redraw = false
    val start = System.nanoTime()
    window.draw { scene.render(it, start) }
    shot?.let { (file, done) ->
      shot = null
      done.completeWith(runCatching { window.writePng(file) })
    }
    val drawn = System.nanoTime()
    Sdl.swap()
    stats.frame(drawn - start)
  }

  private fun readScreen(): Screen {
    val (width, height, hz, turn) = Sdl.screen()
    return Screen.of(width, height, turn, hz, System.getenv("HAKUX_DENSITY")?.toFloatOrNull())
  }

  private fun handle(e: ShellEvent) {
    when (e.kind) {
      ShellEvent.QUIT -> exit(0)
      ShellEvent.SIZE -> {
        val screen = readScreen()
        if (screen != window.screen) {
          window.screen = screen
          scene.resize(screen)
        }
        redraw = true
      }
      ShellEvent.REDRAW -> redraw = true
      ShellEvent.PAD -> {
        val info = if (e.c == 1) Sdl.padInfo(e.a) else null
        if (info == null) {
          pads -= e.a
          keys.gone(e.a, nowMs())
        } else {
          val (device, vendor, product, name) = info.split('\t', limit = 4)
          pads[e.a] = PadInfo(e.a, device, vendor.toInt(), product.toInt(), name)
        }
        app.padsChanged(pads.values.toList())
      }
      ShellEvent.BUTTON -> keys.button(e.a, e.b, e.c == 1, nowMs())
      ShellEvent.AXIS -> {
        val pad = pads[e.a]
        if (pad == null || !app.padAxis(pad, e.b, e.c / 32767f)) keys.axis(e.a, e.b, e.c, nowMs())
      }
      ShellEvent.KEY -> {
        if (textInput.active && (e.a == Keys.RETURN || e.a == Keys.KEYPAD_ENTER)) {
          if (e.c == 1) textInput.enter()
        } else {
          keys.keyboard(e.a, e.c == 1)
        }
      }
      ShellEvent.TEXT -> textInput.type(String(Character.toChars(e.a)))
      ShellEvent.FINGER -> scene.finger(e.a, e.b, (e.c ushr 16) / 65535f, (e.c and 0xFFFF) / 65535f)
    }
  }

  private inner class Target : KeyTarget {
    override fun raw(pad: Int, button: Int, down: Boolean) = pads[pad]?.let { app.padButton(it, button, down) } == true

    override fun key(key: Key, down: Boolean) = scene.key(key, down)

    override fun moveFocus(direction: FocusDirection) = scene.moveFocus(direction)

    override fun back() {
      if (!app.back()) exit(0)
    }

    override fun showKeyboard(): Boolean {
      textInput.show()
      return textInput.active
    }
  }

  /** The next frame, as a PNG file. */
  suspend fun screenshot(file: File) {
    val done = CompletableDeferred<Unit>()
    shot = file to done
    done.await()
  }

  /** Text and Return as Nano's keyboard sends them (Script.kt). */
  fun typed(text: String) {
    check(textInput.active) { "no text field has the input" }
    textInput.type(text)
    textInput.enter()
  }

  companion object {
    fun nowMs() = System.nanoTime() / 1_000_000
  }
}
