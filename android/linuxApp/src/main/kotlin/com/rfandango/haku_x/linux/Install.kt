package com.rfandango.haku_x.linux

import com.rfandango.haku_x.platform.LinuxPlatform
import java.io.File

/** The release's folder, as bin/hakux found it. Loads nothing of Compose. */
internal object Install {
  val share = File(System.getProperty("hakux.install"), "share/hakux")

  fun platform(): LinuxPlatform {
    val version = File(share, "VERSION").readLines().first { it.startsWith("version: ") }.substringAfter(": ")
    return LinuxPlatform(LinuxPlatform.home(System.getenv()), share, version)
  }
}
