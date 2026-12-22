package com.rfandango.haku_x.linux.input

/** What a gamepad does in the screens. */
internal enum class Move { UP, DOWN, LEFT, RIGHT }

/**
 * The direction held on any pad, by D-pad or left stick: [move] is called when
 * it is pressed, again while it is held (as Android repeats a key), with
 * down = false when it is let go.
 */
internal class PadKeys(private val move: (Move, down: Boolean) -> Unit) {
  private class Pad {
    val dpad = LinkedHashSet<Move>()
    var x = 0
    var y = 0
    var stick: Move? = null
  }

  private val pads = HashMap<Int, Pad>()
  private var held: Move? = null
  private var repeatAt = 0L

  fun dpad(pad: Int, dir: Move, down: Boolean, now: Long) {
    val p = pads.getOrPut(pad, ::Pad)
    if (down) p.dpad += dir else p.dpad -= dir
    update(now)
  }

  /** The left stick: axis 0 is x, 1 is y, down positive. */
  fun stick(pad: Int, axis: Int, value: Int, now: Long) {
    val p = pads.getOrPut(pad, ::Pad)
    if (axis == 0) p.x = value else p.y = value
    val ax = kotlin.math.abs(p.x)
    val ay = kotlin.math.abs(p.y)
    val was = p.stick
    val along = when (was) {
      Move.LEFT -> -p.x
      Move.RIGHT -> p.x
      Move.UP -> -p.y
      Move.DOWN -> p.y
      null -> 0
    }
    // let go later than pressed, and not turned by a slightly crooked push
    if (was == null || along < RELEASE) {
      p.stick = when {
        maxOf(ax, ay) < PRESS -> null
        ax > ay -> if (p.x > 0) Move.RIGHT else Move.LEFT
        else -> if (p.y > 0) Move.DOWN else Move.UP
      }
    }
    update(now)
  }

  /** The pad went, with whatever was held on it. */
  fun gone(pad: Int, now: Long) {
    pads.remove(pad)
    update(now)
  }

  private fun update(now: Long) {
    val dir = pads.values.firstNotNullOfOrNull { it.dpad.lastOrNull() ?: it.stick }
    if (dir == held) return
    val was = held
    held = dir
    if (was != null) move(was, false)
    if (dir != null) {
      repeatAt = now + REPEAT_DELAY_MS
      move(dir, true)
    }
  }

  /** Milliseconds to the next repeat; null: nothing is held. */
  fun nextIn(now: Long): Long? = if (held == null) null else (repeatAt - now).coerceAtLeast(0)

  fun repeat(now: Long) {
    val dir = held ?: return
    if (now < repeatAt) return
    repeatAt = now + REPEAT_MS       // from now: a slow frame doesn't bring a burst
    move(dir, true)
  }

  companion object {
    const val PRESS = 18000
    const val RELEASE = 12000
    const val REPEAT_DELAY_MS = 400L
    const val REPEAT_MS = 90L
  }
}
