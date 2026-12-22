package com.rfandango.haku_x.data

import com.rfandango.haku_x.platform.AppPlatform
import com.rfandango.haku_x.platform.PadDevice
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * The physical controllers: which controller plays as which of the Xbox's
 * four players, and each controller's mapping onto the Xbox controller (the
 * Duke). The core's activity routes every controller's events through its
 * mapping to its player (NativeCoreActivity; on Linux the game program, told by
 * run/UiFile); the settings edit them. Which numbers a mapping's keys and axes
 * are is the platform's (PadDevice): Android's key codes and axes, or SDL's.
 *
 * Stored in one JSON file both processes read afresh (the game runs in its
 * own process; shared preferences would serve each its cached copy), written
 * whole and renamed into place.
 */

/** The Duke's inputs, as a mapping binds them. */
enum class XInput(val stick: Boolean = false) {
  A, B, X, Y, BLACK, WHITE, START, BACK, LTHUMB, RTHUMB,
  DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT, LT, RT,
  LS_X(true), LS_Y(true), RS_X(true), RS_Y(true),
}

/** One source of an input: a key, or one half of an axis (dir +1 / -1; a stick input's direction). */
sealed class Binding {
  data class Key(val code: Int) : Binding()
  data class Axis(val axis: Int, val dir: Int) : Binding()

  fun encode(): String = when (this) {
    is Key -> "k$code"
    is Axis -> "a$axis${if (dir < 0) "-" else "+"}"
  }

  companion object {
    fun decode(s: String): Binding? = when {
      s.startsWith("k") -> s.drop(1).toIntOrNull()?.let { Key(it) }
      s.startsWith("a") && s.length > 2 ->
        s.substring(1, s.length - 1).toIntOrNull()?.let { Axis(it, if (s.last() == '-') -1 else 1) }
      else -> null
    }
  }
}

/** A controller's mapping: up to two bindings per input, the sticks' dead zones, the press threshold of an axis bound to a button. */
data class PadProfile(
  val bind: Map<XInput, List<Binding>>,
  val deadzoneL: Float = 0f,
  val deadzoneR: Float = 0f,
  val threshold: Float = 0.5f,
) {
  fun toJson(): JSONObject = JSONObject().apply {
    put("deadzoneL", deadzoneL.toDouble())
    put("deadzoneR", deadzoneR.toDouble())
    put("threshold", threshold.toDouble())
    put("bind", JSONObject().apply {
      for ((input, list) in bind) put(input.name, JSONArray(list.map { it.encode() }))
    })
  }

  /** A and B, X and Y trade places (a controller laid out the other way round). */
  fun swapFaceButtons(): PadProfile {
    val m = bind.toMutableMap()
    fun swap(a: XInput, b: XInput) {
      val ba = m[a]
      val bb = m[b]
      if (bb != null) m[a] = bb else m.remove(a)
      if (ba != null) m[b] = ba else m.remove(b)
    }
    swap(XInput.A, XInput.B)
    swap(XInput.X, XInput.Y)
    return copy(bind = m)
  }

  companion object {
    fun fromJson(o: JSONObject): PadProfile {
      val b = o.optJSONObject("bind") ?: JSONObject()
      val bind = mutableMapOf<XInput, List<Binding>>()
      for (input in XInput.entries) {
        val arr = b.optJSONArray(input.name) ?: continue
        bind[input] = (0 until arr.length()).mapNotNull { Binding.decode(arr.optString(it)) }
      }
      return PadProfile(
        bind,
        o.optDouble("deadzoneL", 0.0).toFloat(),
        o.optDouble("deadzoneR", 0.0).toFloat(),
        o.optDouble("threshold", 0.5).toFloat(),
      )
    }
  }
}

/** A player's controller: the next connected one (AUTO), a chosen one, or none (OFF: no controller plugged in for that player). */
data class PlayerSlot(val mode: String = AUTO, val key: String = "", val name: String = "") {
  companion object {
    const val AUTO = "auto"
    const val DEVICE = "device"
    const val OFF = "off"
  }
}

/** The Duke's state, as the core takes it (NativeCoreActivity.nativeSetPad). */
class PadOut {
  var buttons = 0
  val analog = IntArray(8)    /* A, B, X, Y, black, white, left trigger, right trigger: 0-255 */
  var lx = 0
  var ly = 0
  var rx = 0
  var ry = 0

  fun packedAnalog(): Long {
    var v = 0L
    for (i in 0 until 8) v = v or ((analog[i].coerceIn(0, 255).toLong()) shl (8 * i))
    return v
  }

  fun active(input: XInput): Boolean = when (input) {
    XInput.A -> analog[0] > 0
    XInput.B -> analog[1] > 0
    XInput.X -> analog[2] > 0
    XInput.Y -> analog[3] > 0
    XInput.BLACK -> analog[4] > 0
    XInput.WHITE -> analog[5] > 0
    XInput.LT -> analog[6] > 0
    XInput.RT -> analog[7] > 0
    XInput.LS_X -> lx != 0
    XInput.LS_Y -> ly != 0
    XInput.RS_X -> rx != 0
    XInput.RS_Y -> ry != 0
    else -> buttons and (DIGITAL[input] ?: 0) != 0
  }

  companion object {
    /* NC_PAD_* (native/dev/usb.h) */
    val DIGITAL = mapOf(
      XInput.DPAD_UP to 0x01, XInput.DPAD_DOWN to 0x02, XInput.DPAD_LEFT to 0x04, XInput.DPAD_RIGHT to 0x08,
      XInput.START to 0x10, XInput.BACK to 0x20, XInput.LTHUMB to 0x40, XInput.RTHUMB to 0x80,
    )
    val ANALOG = listOf(XInput.A, XInput.B, XInput.X, XInput.Y, XInput.BLACK, XInput.WHITE, XInput.LT, XInput.RT)
  }
}

/** One controller's live state (keys down, axes) and its Duke through a profile. */
class PadState {
  val keys = HashSet<Int>()
  val axes = FloatArray(AXES)

  /** A key down or up: the state changed (a repeat does not). */
  fun onKey(code: Int, down: Boolean): Boolean = if (down) keys.add(code) else keys.remove(code)

  /** Every axis as it is now. */
  inline fun onMotion(axis: (Int) -> Float) {
    for (a in axes.indices) axes[a] = axis(a)
  }

  private fun value(b: Binding): Float = when (b) {
    is Binding.Key -> if (b.code in keys) 1f else 0f
    is Binding.Axis -> if (b.axis in axes.indices) axes[b.axis] * b.dir else 0f
  }

  fun compute(p: PadProfile, out: PadOut = PadOut()): PadOut {
    out.buttons = 0
    out.analog.fill(0)
    for (input in XInput.entries) {
      val list = p.bind[input] ?: continue
      if (input.stick) {
        var v = 0f
        for (b in list) {
          val x = value(b)
          if (kotlin.math.abs(x) > kotlin.math.abs(v)) v = x
        }
        val dz = if (input == XInput.LS_X || input == XInput.LS_Y) p.deadzoneL else p.deadzoneR
        val m = kotlin.math.abs(v)
        v = if (m <= dz) 0f else kotlin.math.sign(v) * (m - dz) / (1f - dz)
        val s = (v.coerceIn(-1f, 1f) * 32767f).toInt()
        when (input) {
          XInput.LS_X -> out.lx = s
          XInput.LS_Y -> out.ly = s
          XInput.RS_X -> out.rx = s
          else -> out.ry = s
        }
        continue
      }
      var v = 0f
      for (b in list) v = maxOf(v, value(b))
      val bit = PadOut.DIGITAL[input]
      if (bit != null) {
        if (v >= p.threshold) out.buttons = out.buttons or bit
      } else {
        val i = PadOut.ANALOG.indexOf(input)
        /* a key fully pressed; an axis bound to a face button, its pressure */
        out.analog[i] = maxOf(out.analog[i], (v.coerceIn(0f, 1f) * 255f).toInt())
      }
    }
    return out
  }

  companion object {
    /** Android's axes (AXIS_GENERIC_16 is the last); SDL's are fewer. */
    const val AXES = 48
  }
}

object Controllers {
  const val PLAYERS = 4
  private const val FILE = "controllers.json"

  /** The whole configuration, as stored. */
  data class Config(
    val slots: List<PlayerSlot> = List(PLAYERS) { PlayerSlot() },
    val profiles: Map<String, PadProfile> = emptyMap(),
    val names: Map<String, String> = emptyMap(),
  ) {
    /** A controller's mapping: its own, else its model's, else the defaults. */
    fun profileFor(d: PadDevice): PadProfile =
      profiles[d.unitKey] ?: profiles[d.modelKey] ?: d.defaults()

    /** Whether the controller has a mapping of its own, apart from its model's. */
    fun hasUnitProfile(d: PadDevice) = profiles.containsKey(d.unitKey)

    /**
     * The players with a controller plugged in (bit n: player n + 1): player
     * 1's always (the on-screen controls play as it), the others' while a
     * connected controller plays as them (assign), as on the console, where
     * a port with no one at it has nothing plugged in.
     */
    fun padMask(devices: List<PadDevice>): Int {
      var m = 1
      for (p in assign(devices).values) m = m or (1 shl p)
      return m
    }

    /**
     * Which controller plays as which player: chosen controllers first, then
     * the AUTO players take the remaining ones: the device's own controls the
     * first of them, a controller the system numbered that player, the rest in
     * device order (Linux's game program does the same: native/app/pad_slots.h;
     * Android has neither of the two). device id -> player.
     */
    fun assign(devices: List<PadDevice>): Map<Int, Int> {
      val out = mutableMapOf<Int, Int>()
      val free = devices.toMutableList()
      for ((p, s) in slots.withIndex()) {
        if (s.mode != PlayerSlot.DEVICE) continue
        val d = free.firstOrNull { it.unitKey == s.key } ?: continue
        out[d.id] = p
        free.remove(d)
      }
      val open = slots.indices.filter { slots[it].mode == PlayerSlot.AUTO }.toMutableList()
      fun give(d: PadDevice, player: Int?) {
        if (player == null || !open.remove(player)) return
        out[d.id] = player
        free.remove(d)
      }
      for (d in free.filter { it.builtin }) give(d, open.firstOrNull())
      for (d in free.toList()) give(d, d.player)
      for (d in free.toList()) give(d, open.firstOrNull())
      return out
    }

    fun toJson(): JSONObject = JSONObject().apply {
      put("slots", JSONArray(slots.map {
        JSONObject().put("mode", it.mode).put("key", it.key).put("name", it.name)
      }))
      put("profiles", JSONObject().apply { for ((k, v) in profiles) put(k, v.toJson()) })
      put("names", JSONObject().apply { for ((k, v) in names) put(k, v) })
    }
  }

  fun load(platform: AppPlatform): Config {
    val f = File(platform.filesDir, FILE)
    if (!f.exists()) return Config()
    return try {
      val o = JSONObject(f.readText())
      val sa = o.optJSONArray("slots")
      val slots = List(PLAYERS) { i ->
        val s = sa?.optJSONObject(i)
        if (s == null) PlayerSlot() else PlayerSlot(s.optString("mode", PlayerSlot.AUTO), s.optString("key"), s.optString("name"))
      }
      val po = o.optJSONObject("profiles") ?: JSONObject()
      val profiles = po.keys().asSequence().associateWith { PadProfile.fromJson(po.getJSONObject(it)) }
      val no = o.optJSONObject("names") ?: JSONObject()
      val names = no.keys().asSequence().associateWith { no.getString(it) }
      Config(slots, profiles, names)
    } catch (_: Exception) {
      Config()
    }
  }

  fun save(platform: AppPlatform, c: Config) {
    val f = File(platform.filesDir, FILE)
    val tmp = File(platform.filesDir, "$FILE.tmp")
    tmp.writeText(c.toJson().toString())
    tmp.renameTo(f)
  }
}
