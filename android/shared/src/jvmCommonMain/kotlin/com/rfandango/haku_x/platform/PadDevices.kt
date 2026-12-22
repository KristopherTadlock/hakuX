package com.rfandango.haku_x.platform

import com.rfandango.haku_x.data.Binding
import com.rfandango.haku_x.data.PadProfile

/** A connected controller. */
interface PadDevice {
  /** The system's number for it while it's connected. */
  val id: Int
  /** Its name; "" when it has none. */
  val name: String
  /** Its model (its mapping's key by default): "m:<vendor>:<product>:<name>". */
  val modelKey: String
  /** This one of its model, as far as the system tells them apart: "u:...". */
  val unitKey: String
  /** The device's own controls: player 1 before any other. */
  val builtin: Boolean get() = false
  /** The player (0 and up) the system made it, or null. */
  val player: Int? get() = null

  /** Its mapping when none is saved. */
  fun defaults(): PadProfile
}

/** The controllers, and the numbers their keys and axes have on this system. */
interface PadDevices {
  /** Those connected, in the order they play. */
  fun connected(): List<PadDevice>

  /** A binding as the settings show it. */
  fun label(b: Binding): String

  /** Tells of each controller that comes or goes, until the function it returns is called. */
  fun listen(onChange: () -> Unit): () -> Unit

  /** The mapping of a controller that isn't there (any more). */
  fun defaults(): PadProfile
}
