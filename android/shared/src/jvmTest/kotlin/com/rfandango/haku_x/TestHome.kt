package com.rfandango.haku_x

import com.rfandango.haku_x.platform.LinuxPlatform
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.rules.TemporaryFolder

/** A HAKUX_HOME of a test's own, with the repository's mods/, and controllers as sysfs has them. */
class TestHome : TemporaryFolder() {
  val home get() = File(root, "home")
  private val input get() = File(root, "input")

  fun platform(vararg env: Pair<String, String>, debug: Boolean = false) = LinuxPlatform(
    home, assetsDir = REPOSITORY, version = "1.3.0", debug = debug, env = mapOf(*env), inputDir = input, deviceDir = File(root, "dev"),
  )

  /** A controller at event<n>, its key and axis bitmaps an Xbox 360 pad's by default. */
  fun pad(
    n: Int, vendor: String, product: String, name: String, uniq: String = "", phys: String = "",
    key: String = "7cdb000000000000 0 0 0 0", abs: String = "3003f",
  ) {
    val dir = File(input, "event$n/device")
    for ((file, text) in listOf(
      "id/vendor" to vendor, "id/product" to product, "name" to name, "uniq" to uniq, "phys" to phys,
      "capabilities/key" to key, "capabilities/abs" to abs,
    )) File(dir, file).apply { parentFile.mkdirs() }.writeText("$text\n")
  }

  /** An XISO with a default.xbe of this title ID and version, and nothing else. */
  fun disc(path: String, titleId: Int, version: Int, title: String = "Test"): File {
    val b = ByteBuffer.allocate(64 * 2048).order(ByteOrder.LITTLE_ENDIAN)
    val magic = "MICROSOFT*XBOX*MEDIA".toByteArray()
    for ((i, c) in magic.withIndex()) b.put(32 * 2048 + i, c)
    b.putInt(32 * 2048 + 20, 40).putInt(32 * 2048 + 24, 2048)
    val entry = 40 * 2048
    b.putInt(entry + 4, 50).putInt(entry + 8, 0x1000)
    val name = "default.xbe".toByteArray()
    b.put(entry + 13, name.size.toByte())
    for ((i, c) in name.withIndex()) b.put(entry + 14 + i, c)
    val xbe = 50 * 2048
    val base = 0x10000
    val cert = 0x200
    b.putInt(xbe, 0x48454258).putInt(xbe + 0x104, base).putInt(xbe + 0x108, 0x1000).putInt(xbe + 0x118, base + cert)
    b.putInt(xbe + cert + 8, titleId).putInt(xbe + cert + 0xAC, version)
    for ((i, c) in title.withIndex()) b.putChar(xbe + cert + 0x0C + i * 2, c)
    return File(root, path).apply { parentFile.mkdirs() }.also { it.writeBytes(b.array()) }
  }

  private companion object {
    /** Tests run in android/shared. */
    val REPOSITORY: File = File("../..").canonicalFile.also { check(File(it, "mods/README.md").isFile) { "$it isn't the repository" } }
  }
}
