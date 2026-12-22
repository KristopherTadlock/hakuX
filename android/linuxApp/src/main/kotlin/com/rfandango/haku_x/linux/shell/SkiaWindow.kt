package com.rfandango.haku_x.linux.shell

import androidx.compose.ui.graphics.Canvas
import androidx.compose.ui.graphics.asComposeCanvas
import org.jetbrains.skia.BackendRenderTarget
import org.jetbrains.skia.Bitmap
import org.jetbrains.skia.Color
import org.jetbrains.skia.DirectContext
import org.jetbrains.skia.EncodedImageFormat
import org.jetbrains.skia.Image
import org.jetbrains.skia.Surface
import org.jetbrains.skia.SurfaceColorFormat
import org.jetbrains.skia.SurfaceOrigin
import java.io.File

/**
 * Skia on the window's OpenGL ES context. From Joey64's SkiaTarget
 * (GPL-3.0-or-later); a turned picture is drawn turned, with no copy.
 *
 * Skiko has no way to hand Skia the context's functions: it asks
 * glXGetProcAddress, which is stubs/stub_gl.c's and asks EGL.
 */
internal class SkiaWindow(screen: Screen) {
  private val context = DirectContext.makeGL()
  private var target: BackendRenderTarget? = null
  private var surface: Surface? = null

  var screen = screen
    set(value) {
      field = value
      release()
      attach()
    }

  init {
    attach()
  }

  private fun attach() {
    val t = BackendRenderTarget.makeGL(screen.windowWidth, screen.windowHeight, 0, STENCIL_BITS, 0, GL_RGBA8)
    target = t
    surface = checkNotNull(
      Surface.makeFromBackendRenderTarget(context, t, SurfaceOrigin.BOTTOM_LEFT, SurfaceColorFormat.RGBA_8888, null, null),
    ) { "Skia can't draw to the window" }
  }

  private fun release() {
    surface?.close()
    target?.close()
  }

  /** Draws a frame, not shown yet. */
  fun draw(content: (Canvas) -> Unit) {
    val canvas = surface!!.canvas
    canvas.clear(Color.BLACK)
    canvas.save()
    when (screen.turn) {
      90 -> canvas.translate(0f, screen.windowHeight.toFloat()).rotate(-90f)
      180 -> canvas.translate(screen.windowWidth.toFloat(), screen.windowHeight.toFloat()).rotate(180f)
      270 -> canvas.translate(screen.windowWidth.toFloat(), 0f).rotate(90f)
    }
    content(canvas.asComposeCanvas())
    canvas.restore()
    context.flush()
    context.submit(false)
  }

  /** The frame just drawn, before the swap. */
  fun writePng(file: File) {
    val pixels = Bitmap()
    pixels.allocN32Pixels(screen.windowWidth, screen.windowHeight)
    check(surface!!.readPixels(pixels, 0, 0)) { "the frame can't be read" }
    val png = checkNotNull(Image.makeFromBitmap(pixels).encodeToData(EncodedImageFormat.PNG)) { "no PNG" }
    file.absoluteFile.parentFile.mkdirs()
    file.writeBytes(png.bytes)
  }

  /** Before the window goes. */
  fun close() {
    release()
    context.close()
  }

  private companion object {
    const val GL_RGBA8 = 0x8058
    const val STENCIL_BITS = 8
  }
}
