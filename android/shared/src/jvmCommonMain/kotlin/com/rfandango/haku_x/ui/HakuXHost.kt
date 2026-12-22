package com.rfandango.haku_x.ui

import androidx.compose.runtime.Composable
import com.rfandango.haku_x.data.Game
import com.rfandango.haku_x.data.SaveStateStore

/**
 * What the app's screens ask of the program that shows them: Android's LauncherActivity starts
 * NativeCoreActivity, Linux's shell ends so that the game program can start (linux/LinuxApp).
 */
interface HakuXHost {
  /** A game of the library. */
  fun launchGame(game: Game)
  /** The same, right into one of its savestates (the library's Load state). */
  fun launchState(game: Game, states: SaveStateStore, slot: Int)
  /** The dashboard (installed on C:), with no disc. */
  fun launchDashboard()
  /** A disc image that isn't a library game (Insignia's Setup Assistant); GamesStorage's string. */
  fun launchSetup(disc: String)
  /** The screens only this host has; null: none, and nothing leads to them. */
  val extras: HostScreens? get() = null
}

/** Android's own screens: the on-screen controls' editor and the custom GPU drivers. */
interface HostScreens {
  @Composable fun ControlsEditor(onClose: () -> Unit)
  @Composable fun GpuDriver(onBack: () -> Unit)
  /** Other GPU drivers can be loaded here. */
  val customDrivers: Boolean
  /** The driver in use, for the settings' item. */
  fun driverLabel(): String
  /** The custom driver installed, or null: the system's. Blocking. */
  fun driverName(): String?
  /** Turnip is worth recommending on this device. Blocking. */
  fun turnipRecommended(): Boolean
}
