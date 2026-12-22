package com.rfandango.haku_x.platform

import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

actual object Log {
  actual fun i(tag: String, message: String) = line('I', tag, message, null)
  actual fun w(tag: String, message: String, error: Throwable?) = line('W', tag, message, error)
  actual fun e(tag: String, message: String, error: Throwable?) = line('E', tag, message, error)

  private fun line(level: Char, tag: String, message: String, error: Throwable?) {
    val time = SimpleDateFormat("MM-dd HH:mm:ss.SSS", Locale.US).format(Date())
    System.err.println("$time $level $tag: $message" + (error?.let { "\n" + it.stackTraceToString() } ?: ""))
  }
}
