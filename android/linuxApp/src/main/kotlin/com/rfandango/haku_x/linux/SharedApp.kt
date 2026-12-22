package com.rfandango.haku_x.linux

import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.platform.Font
import androidx.compose.runtime.Composable
import androidx.compose.ui.focus.FocusDirection
import com.rfandango.haku_x.linux.shell.Shell
import com.rfandango.haku_x.linux.shell.ShellApp
import java.io.File

/** The shared app in the shell's window (docs/linux/design/03-shared-app.md). */
internal class SharedApp(shell: Shell) : ShellApp {
  private val app = LinuxApp(
    Install.platform(),
    FontFamily(Font(File(Install.share, "fonts/ui.ttf"))),
    shell::exit,
  )

  @Composable override fun Content() = app.Content()
  override fun back() = app.back()
  override fun padButton(node: String, button: Int, down: Boolean) = app.padButton(node, button, down)
  override fun padAxis(node: String, axis: Int, value: Float) = app.padAxis(node, axis, value)
  override fun padsChanged() = app.padsChanged()
  override fun moveFocus(direction: FocusDirection) = app.moveFocus(direction)
  override fun close() = app.close()
}
