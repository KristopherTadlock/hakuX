package com.rfandango.haku_x.platform

import java.text.DateFormat
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Date
import java.util.Locale

/** Sizes and dates as Android writes them, in English as the app's texts are. */
internal object LinuxFormats : Formats {
  private val UNITS = listOf("kB", "MB", "GB", "TB")

  /** Formatter.formatShortFileSize's: decimal units, the next one from 900 on, fewer digits the larger the number. */
  override fun size(bytes: Long): String {
    var v = bytes.toDouble()
    var unit = "B"
    for (u in UNITS) {
      if (v <= 900) break
      v /= 1000
      unit = u
    }
    val digits = when {
      unit == "B" || v >= 100 -> 0
      v < 1 -> 2
      v < 10 -> 1
      else -> 0
    }
    return "%.${digits}f $unit".format(Locale.US, v)
  }

  override fun day(ms: Long): String = DateFormat.getDateInstance(DateFormat.MEDIUM, Locale.US).format(Date(ms))

  override fun dayAndTime(ms: Long, year: Boolean): String {
    val zone = ZoneId.systemDefault()
    val t = Instant.ofEpochMilli(ms).atZone(zone)
    val shown = year || t.year != Instant.now().atZone(zone).year
    return DateTimeFormatter.ofPattern(if (shown) "MMMM d, yyyy, HH:mm" else "MMMM d, HH:mm", Locale.US).format(t)
  }
}
