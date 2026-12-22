package com.rfandango.haku_x.linux

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.BasicText
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.FocusManager
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.platform.Font
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rfandango.haku_x.linux.shell.Shell
import com.rfandango.haku_x.linux.shell.ShellApp
import java.io.File

/** Until the shared screens (03-shared-app.md) are here. */
internal class PlaceholderApp(private val shell: Shell) : ShellApp {
  private var pads by mutableIntStateOf(0)
  private var focus: FocusManager? = null

  @Composable
  override fun Content() {
    focus = LocalFocusManager.current
    val font = remember { FontFamily(Font(File(System.getProperty("hakux.install"), "share/hakux/fonts/ui.ttf"))) }
    val style = TextStyle(color = Color.White, fontSize = 20.sp, fontFamily = font)
    var pressed by remember { mutableIntStateOf(0) }
    var text by remember { mutableStateOf("") }
    Column(
      Modifier.fillMaxSize().background(Color(0xFF101810)).padding(24.dp),
      verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
      BasicText("hakuX, gamepads changed $pads times", style = style)
      for (i in 1..4) {
        val source = remember { MutableInteractionSource() }
        val focused by source.collectIsFocusedAsState()
        BasicText(
          "Entry $i" + if (pressed == i) ", chosen" else "",
          Modifier.border(2.dp, if (focused) Color.Green else Color.DarkGray)
            .clickable(source, null) { pressed = i }.padding(12.dp),
          style,
        )
      }
      BasicTextField(text, { text = it }, Modifier.border(1.dp, Color.Gray).padding(12.dp), textStyle = style, singleLine = true)
    }
  }

  override fun back() = false

  override fun padButton(node: String, button: Int, down: Boolean) = false

  override fun padAxis(node: String, axis: Int, value: Float) = false

  override fun padsChanged() {
    pads++
  }

  override fun moveFocus(direction: FocusDirection) = focus?.moveFocus(direction) == true

  override fun close() {}
}
