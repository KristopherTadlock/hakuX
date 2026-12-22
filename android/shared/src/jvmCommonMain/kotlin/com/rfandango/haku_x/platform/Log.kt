package com.rfandango.haku_x.platform

/** The app's log lines: logcat on Android, stderr on Linux (`hakux` puts it in the session's log). */
expect object Log {
  fun i(tag: String, message: String)
  fun w(tag: String, message: String, error: Throwable? = null)
  fun e(tag: String, message: String, error: Throwable? = null)
}
