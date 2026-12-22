package com.rfandango.haku_x.linux.input

import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.platform.PlatformTextInputMethodRequest
import androidx.compose.ui.text.input.CommitTextCommand
import androidx.compose.ui.text.input.ImeAction
import kotlinx.coroutines.awaitCancellation

/**
 * The text field that has the input. SDL's text input is on as long: under
 * Thimsy that shows Nano's keyboard, which types its text at once and then
 * Return; a keyboard types a character at a time.
 */
@OptIn(ExperimentalComposeUiApi::class)
internal class TextInput(private val setTyping: (Boolean) -> Unit) {
  private var field: PlatformTextInputMethodRequest? = null

  val active get() = field != null

  suspend fun run(request: PlatformTextInputMethodRequest): Nothing {
    field = request
    setTyping(true)
    try {
      awaitCancellation()
    } finally {
      if (field === request) {
        field = null
        setTyping(false)
      }
    }
  }

  fun type(text: String) {
    field?.onEditCommand?.invoke(listOf(CommitTextCommand(text, 1)))
  }

  /** Return: the field's own action. */
  fun enter() {
    val f = field ?: return
    val action = f.imeOptions.imeAction
    f.onImeAction?.invoke(if (action == ImeAction.Default || action == ImeAction.Unspecified) ImeAction.Done else action)
  }

  /** The keyboard again, for a field it was closed on. */
  fun show() {
    if (active) {
      setTyping(false)
      setTyping(true)
    }
  }
}
