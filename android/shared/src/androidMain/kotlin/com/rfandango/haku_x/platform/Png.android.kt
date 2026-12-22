package com.rfandango.haku_x.platform

import android.graphics.Bitmap
import com.rfandango.haku_x.data.Pixels
import java.io.OutputStream

actual fun writePng(image: Pixels, out: OutputStream) {
  Bitmap.createBitmap(image.argb, image.width, image.height, Bitmap.Config.ARGB_8888)
    .compress(Bitmap.CompressFormat.PNG, 100, out)
}
