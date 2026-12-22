package com.rfandango.haku_x.platform

import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.PadProfile
import com.rfandango.haku_x.data.XInput
import java.io.File

/**
 * The controllers on Linux, from sysfs (docs/linux/design/01-run-contract.md has their keys): the same
 * with a window and without (PrepareRun). A binding's numbers are SDL's gamepad buttons and axes.
 */
internal class LinuxPads(private val inputDir: File, private val deviceDir: File) : PadDevices {
  private val listeners = LinkedHashSet<() -> Unit>()

  /** The shell saw one come or go. */
  fun changed() = listeners.toList().forEach { it() }

  override fun listen(onChange: () -> Unit): () -> Unit {
    val l = { onChange() }
    listeners += l
    return { listeners -= l }
  }

  override fun connected(): List<PadDevice> =
    inputDir.list().orEmpty().mapNotNull(::eventNumber).sorted().mapNotNull(::pad)

  private fun pad(event: Int): PadDevice? {
    val dir = File(inputDir, "event$event/device")
    if (!isGamepad(dir)) return null
    // one kept from this user (Thimsy's own reading of it): the game can't open it either
    if (File(deviceDir, "event$event").let { it.exists() && !it.canRead() }) return null
    return LinuxPad(
      event, line(dir, "id/vendor", 8), line(dir, "id/product", 8), line(dir, "name", 96), line(dir, "uniq", 64),
      line(dir, "phys", 128),
    )
  }

  override fun defaults() = DEFAULTS

  override fun label(b: Binding): String = when (b) {
    is Binding.Key -> BUTTONS.getOrNull(b.code) ?: "BUTTON ${b.code}"
    is Binding.Axis -> (AXES.getOrNull(b.axis) ?: "AXIS ${b.axis}") + if (b.dir < 0) " −" else " +"
  }

  companion object {
    /** "/dev/input/event7" or "event7": 7. */
    fun eventNumber(node: String): Int? = node.substringAfterLast('/').takeIf { it.startsWith("event") }?.drop(5)?.toIntOrNull()

    /** Buttons where a gamepad's or joystick's are, and a stick. */
    private fun isGamepad(dir: File): Boolean {
      val keys = line(dir, "capabilities/key", 4096)
      val abs = line(dir, "capabilities/abs", 4096)
      return (0x120..0x13E).any { bit(keys, it) } && bit(abs, 0) && bit(abs, 1)
    }

    /** A bit of a sysfs bitmap: 64-bit words in hex, the highest first. */
    private fun bit(map: String, n: Int): Boolean {
      val word = map.split(' ').asReversed().getOrNull(n / 64)?.toULongOrNull(16) ?: return false
      return (word shr (n % 64)) and 1u == 1uL
    }

    /** A sysfs file's line, cut where the game program's buffer cuts it (linux_pads.c sys_line). */
    private fun line(dir: File, file: String, buffer: Int): String {
      val bytes = runCatching { File(dir, file).readBytes() }.getOrNull() ?: return ""
      val end = bytes.indexOf('\n'.code.toByte()).let { if (it < 0) bytes.size else it }
      return String(bytes, 0, minOf(end, buffer - 1), Charsets.UTF_8).replace('\t', ' ')
    }

    private val BUTTONS = listOf(
      "A", "B", "X", "Y", "SELECT", "MODE", "START", "THUMBL", "THUMBR", "L1", "R1",
      "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT",
    )
    private val AXES = listOf("LEFT X", "LEFT Y", "RIGHT X", "RIGHT Y", "L2", "R2")

    /** The game program's own mapping of a controller with none saved (native/app/pad_sdl.c), which it must equal. */
    val DEFAULTS: PadProfile = run {
      fun key(code: Int) = listOf(Binding.Key(code))
      fun axis(axis: Int, dir: Int) = listOf(Binding.Axis(axis, dir))
      PadProfile(
        mapOf(
          XInput.A to key(0), XInput.B to key(1), XInput.X to key(2), XInput.Y to key(3),
          XInput.BLACK to key(10), XInput.WHITE to key(9),
          XInput.START to key(6), XInput.BACK to key(4),
          XInput.LTHUMB to key(7), XInput.RTHUMB to key(8),
          XInput.DPAD_UP to key(11), XInput.DPAD_DOWN to key(12), XInput.DPAD_LEFT to key(13), XInput.DPAD_RIGHT to key(14),
          XInput.LT to axis(4, 1), XInput.RT to axis(5, 1),
          // SDL's Y axes point down, the Duke's up
          XInput.LS_X to axis(0, 1), XInput.LS_Y to axis(1, -1),
          XInput.RS_X to axis(2, 1), XInput.RS_Y to axis(3, -1),
        ),
      )
    }
  }
}

private class LinuxPad(
  /** N of /dev/input/eventN. */
  override val id: Int,
  vendor: String,
  product: String,
  override val name: String,
  uniq: String,
  phys: String,
) : PadDevice {
  override val modelKey = "m:$vendor:$product:$name".cut()
  override val unitKey = "u:$vendor:$product:${uniq.ifEmpty { name }}".cut()
  /** Thimsy OS's own controls, as its thimsy-padd presents them. */
  override val builtin = vendor == "5448" && product == "0001"
  /** thimsy-padd's other controllers have their player in their physical path. */
  override val player = Regex("^thimsy-padd/p(\\d{1,2})(/.*)?$").find(phys)?.let { it.groupValues[1].toInt() - 1 }?.takeIf { it >= 0 }
  override fun defaults() = LinuxPads.DEFAULTS

  /** The game program's keys end here (PAD_KEY_MAX). */
  private fun String.cut() = take(159)
}
