package com.rfandango.haku_x.platform

import com.rfandango.haku_x.data.Pixels
import java.io.OutputStream

/** The image as a PNG. */
expect fun writePng(image: Pixels, out: OutputStream)
