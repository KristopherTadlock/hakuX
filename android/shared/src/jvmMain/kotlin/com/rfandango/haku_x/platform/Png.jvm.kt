package com.rfandango.haku_x.platform

import com.rfandango.haku_x.data.Pixels
import java.io.ByteArrayOutputStream
import java.io.DataOutputStream
import java.io.OutputStream
import java.util.zip.CRC32
import java.util.zip.DeflaterOutputStream

/** Written here: Java's own encoder is in java.desktop, which would start its toolkit. */
actual fun writePng(image: Pixels, out: OutputStream) {
  fun chunk(type: String, data: ByteArray) {
    val body = type.toByteArray(Charsets.US_ASCII) + data
    val crc = CRC32().apply { update(body) }.value
    DataOutputStream(out).run {
      writeInt(data.size)
      write(body)
      writeInt(crc.toInt())
      flush()
    }
  }
  out.write(byteArrayOf(0x89.toByte(), 'P'.code.toByte(), 'N'.code.toByte(), 'G'.code.toByte(), 13, 10, 26, 10))
  val head = ByteArrayOutputStream()
  DataOutputStream(head).run {
    writeInt(image.width)
    writeInt(image.height)
    write(byteArrayOf(8, 6, 0, 0, 0)) // 8 bits a channel, RGBA, not interlaced
  }
  chunk("IHDR", head.toByteArray())
  val rows = ByteArrayOutputStream()
  DeflaterOutputStream(rows).use { z ->
    val row = ByteArray(1 + image.width * 4) // the filter first: none
    for (y in 0 until image.height) {
      for (x in 0 until image.width) {
        val p = image.argb[y * image.width + x]
        row[1 + x * 4] = (p shr 16).toByte()
        row[2 + x * 4] = (p shr 8).toByte()
        row[3 + x * 4] = p.toByte()
        row[4 + x * 4] = (p ushr 24).toByte()
      }
      z.write(row)
    }
  }
  chunk("IDAT", rows.toByteArray())
  chunk("IEND", ByteArray(0))
}
