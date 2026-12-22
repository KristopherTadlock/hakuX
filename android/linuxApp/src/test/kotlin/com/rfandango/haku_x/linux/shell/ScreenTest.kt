package com.rfandango.haku_x.linux.shell

import kotlin.test.Test
import kotlin.test.assertEquals

class ScreenTest {
  @Test
  fun theShortSideHas480dpFrom480PixelsUp() {
    assertEquals(1f, Screen.of(640, 480, 0, 60).density)
    assertEquals(1f, Screen.of(480, 320, 0, 60).density)
    assertEquals(1.5f, Screen.of(1280, 720, 0, 60).density)
  }

  @Test
  fun aPortraitPanelTheAppTurnsHasALandscapePicture() {
    val s = Screen.of(720, 1280, 90, 60)
    assertEquals(1280 to 720, s.width to s.height)
    assertEquals(1.5f, s.density)
  }

  @Test
  fun anUnknownRefreshRateIsSixty() = assertEquals(60, Screen.of(640, 480, 0, 0).hz)
}
