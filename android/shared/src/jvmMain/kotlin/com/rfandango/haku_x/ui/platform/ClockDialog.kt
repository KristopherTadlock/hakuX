package com.rfandango.haku_x.ui.platform

import androidx.compose.foundation.border
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowLeft
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.rfandango.haku_x.res.R
import com.rfandango.haku_x.res.stringResource
import com.rfandango.haku_x.ui.common.AppDialog
import com.rfandango.haku_x.ui.common.rememberFocusOnShow
import java.time.Instant
import java.time.LocalDateTime
import java.time.Month
import java.time.ZoneId
import java.time.format.TextStyle
import java.util.Locale

/** A part of the clock, changed on its own: the others stay (but a day its month hasn't). */
internal enum class ClockPart(val label: Int) {
  YEAR(R.string.clock_year) {
    override fun step(t: LocalDateTime, by: Int): LocalDateTime = t.withYear((t.year + by).coerceIn(2001, 2099))
  },
  MONTH(R.string.clock_month) {
    override fun step(t: LocalDateTime, by: Int): LocalDateTime = t.withMonth(around(t.monthValue + by, 1, 12))
  },
  DAY(R.string.clock_day) {
    override fun step(t: LocalDateTime, by: Int): LocalDateTime =
      t.withDayOfMonth(around(t.dayOfMonth + by, 1, t.toLocalDate().lengthOfMonth()))
  },
  HOUR(R.string.clock_hour) {
    override fun step(t: LocalDateTime, by: Int): LocalDateTime = t.withHour(around(t.hour + by, 0, 23))
  },
  MINUTE(R.string.clock_minute) {
    override fun step(t: LocalDateTime, by: Int): LocalDateTime = t.withMinute(around(t.minute + by, 0, 59))
  };

  /** Past either end it goes on at the other; the years stop. */
  abstract fun step(t: LocalDateTime, by: Int): LocalDateTime

  fun shown(t: LocalDateTime): String = when (this) {
    YEAR -> "${t.year}"
    MONTH -> Month.of(t.monthValue).getDisplayName(TextStyle.FULL, Locale.US)
    DAY -> "${t.dayOfMonth}"
    HOUR -> "%02d".format(t.hour)
    MINUTE -> "%02d".format(t.minute)
  }

  protected fun around(v: Int, min: Int, max: Int) = Math.floorMod(v - min, max - min + 1) + min
}

/** The console's date and time, set with a controller: up and down choose a part, left and right change it. */
@Composable
internal fun ClockDialog(from: Long, onDone: (Long?) -> Unit) {
  val zone = remember { ZoneId.systemDefault() }
  var time by remember {
    val t = LocalDateTime.ofInstant(Instant.ofEpochMilli(from), zone).withSecond(0).withNano(0)
    mutableStateOf(ClockPart.YEAR.step(t, 0))
  }
  val first = rememberFocusOnShow()
  AppDialog(
    onDismissRequest = { onDone(null) },
    title = { Text(stringResource(R.string.clock_title)) },
    text = {
      Column {
        for (part in ClockPart.entries) {
          PartRow(part, time, if (part == ClockPart.YEAR) Modifier.focusRequester(first) else Modifier) { time = part.step(time, it) }
        }
      }
    },
    confirmButton = {
      TextButton(onClick = { onDone(time.atZone(zone).toInstant().toEpochMilli()) }) { Text(stringResource(R.string.clock_set)) }
    },
    dismissButton = { TextButton(onClick = { onDone(null) }) { Text(stringResource(R.string.common_cancel)) } },
  )
}

@Composable
private fun PartRow(part: ClockPart, time: LocalDateTime, modifier: Modifier, onStep: (Int) -> Unit) {
  var focused by remember { mutableStateOf(false) }
  Row(
    modifier
      .fillMaxWidth()
      .onFocusChanged { focused = it.isFocused }
      .onKeyEvent { e ->
        val by = when (e.key) {
          Key.DirectionLeft -> -1
          Key.DirectionRight -> 1
          else -> return@onKeyEvent false
        }
        if (e.type == KeyEventType.KeyDown) onStep(by)
        true
      }
      .focusable()
      .border(2.dp, if (focused) MaterialTheme.colorScheme.primary else Color.Transparent, RoundedCornerShape(8.dp))
      .padding(start = 12.dp),
    verticalAlignment = Alignment.CenterVertically,
  ) {
    Text(stringResource(part.label), Modifier.weight(1f))
    // for touch; a controller's left and right do it on the row
    val touchOnly = Modifier.focusProperties { canFocus = false }
    IconButton(onClick = { onStep(-1) }, modifier = touchOnly) {
      Icon(Icons.AutoMirrored.Filled.KeyboardArrowLeft, contentDescription = stringResource(R.string.clock_less))
    }
    Text(part.shown(time), Modifier.width(112.dp), textAlign = TextAlign.Center)
    IconButton(onClick = { onStep(1) }, modifier = touchOnly) {
      Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = stringResource(R.string.clock_more))
    }
  }
}
