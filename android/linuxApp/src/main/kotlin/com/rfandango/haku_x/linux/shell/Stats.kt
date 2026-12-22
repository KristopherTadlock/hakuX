package com.rfandango.haku_x.linux.shell

import java.io.File

/** Start time, frames and memory, for a script's "report" (Script.kt). */
internal class Stats {
  var frames = 0
    private set
  private var firstFrameMs = 0L
  private val drawNs = ArrayList<Long>()

  fun frame(ns: Long) {
    if (frames++ == 0) firstFrameMs = System.currentTimeMillis()
    if (drawNs.size < 100_000) drawNs += ns
  }

  /** A "name value" a line. */
  fun write(file: File) {
    val started = ProcessHandle.current().info().startInstant().map { it.toEpochMilli() }.orElse(0)
    val memory = File("/proc/self/smaps_rollup").takeIf(File::canRead)?.readLines().orEmpty()
      .associate { it.substringBefore(':') to it.substringAfter(':').trim().substringBefore(' ') }
    val runtime = Runtime.getRuntime()
    val sorted = drawNs.sorted()
    file.absoluteFile.parentFile.mkdirs()
    file.writeText(
      """
      first_frame_ms ${firstFrameMs - started}
      frames $frames
      frame_draw_median_us ${sorted.getOrElse(sorted.size / 2) { 0 } / 1000}
      frame_draw_p95_us ${sorted.getOrElse(sorted.size * 95 / 100) { 0 } / 1000}
      rss_kb ${memory["Rss"]}
      pss_kb ${memory["Pss"]}
      anonymous_kb ${memory["Anonymous"]}
      heap_used_kb ${(runtime.totalMemory() - runtime.freeMemory()) / 1024}
      """.trimIndent() + "\n",
    )
  }
}
