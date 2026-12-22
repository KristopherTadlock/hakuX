package com.rfandango.haku_x.platform

/** An IPv4 address's network's broadcast address and prefix, "a.b.c.d/bits". */
internal fun broadcastOf(ip: ByteArray, prefix: Int): String {
  val bits = prefix.coerceIn(0, 32)
  val host = if (bits == 32) 0 else (-1 ushr bits)
  val addr = ((ip[0].toInt() and 0xFF) shl 24) or ((ip[1].toInt() and 0xFF) shl 16) or
    ((ip[2].toInt() and 0xFF) shl 8) or (ip[3].toInt() and 0xFF)
  val b = addr or host
  return "${(b ushr 24) and 0xFF}.${(b ushr 16) and 0xFF}.${(b ushr 8) and 0xFF}.${b and 0xFF}/$bits"
}
