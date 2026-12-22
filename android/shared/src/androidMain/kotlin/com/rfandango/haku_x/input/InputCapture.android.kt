package com.rfandango.haku_x.input

import android.view.InputEvent
import android.view.KeyEvent
import android.view.MotionEvent

/** An activity's event to the listener, when there is one. */
fun InputCapture.dispatch(e: InputEvent): Boolean {
  if (listener == null) return false
  return when (e) {
    is KeyEvent -> when (e.action) {
      KeyEvent.ACTION_DOWN -> dispatch(PadInput.Key(e.deviceId, e.keyCode, down = true, repeat = e.repeatCount != 0))
      KeyEvent.ACTION_UP -> dispatch(PadInput.Key(e.deviceId, e.keyCode, down = false))
      else -> false
    }
    is MotionEvent -> e.actionMasked == MotionEvent.ACTION_MOVE && dispatch(PadInput.Motion(e.deviceId) { e.getAxisValue(it) })
    else -> false
  }
}
