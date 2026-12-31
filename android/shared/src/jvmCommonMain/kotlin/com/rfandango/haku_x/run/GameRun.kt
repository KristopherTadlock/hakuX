package com.rfandango.haku_x.run

import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.CheatInfo
import com.rfandango.haku_x.data.GameOverrides
import com.rfandango.haku_x.data.ModCatalog
import com.rfandango.haku_x.data.ModRun
import com.rfandango.haku_x.data.RunSettings
import com.rfandango.haku_x.data.XboxDisc
import com.rfandango.haku_x.platform.AppPlatform
import com.rfandango.haku_x.platform.Log
import java.io.File

/**
 * One start of the core, on Android (NativeCoreActivity) and Linux (PrepareRun): what is in its
 * drive, the game's key, and the arguments it is started with. Both take them from here, so a setting
 * reaches the core on both or on neither. No screens in here: PrepareRun runs without Compose.
 */
class GameRun(
  private val platform: AppPlatform,
  /** GamesStorage's string of the disc image; null: none (the dashboard, or nothing to run). */
  val disc: String?,
  /** The dashboard, C:\xboxdash.xbe, with no disc. */
  val dashboard: Boolean = false,
) {
  /**
   * The game's key for its per-game settings and its savestates (the library's too): the disc opened
   * and its XBE read once.
   */
  val key: String by lazy {
    if (dashboard) return@lazy GameOverrides.gameKey(DASHBOARD_TITLE_ID, 0L, null)
    val (titleId, version) = disc?.let { d -> XboxDisc.open(platform, d) { it.titleId to it.version } } ?: (0L to 0L)
    GameOverrides.gameKey(titleId, version, AppPrefs(platform).currentGamePath)
  }

  /** The run's cheats in the manifest's order (the core's index); empty: none. Set by arguments. */
  @Volatile var cheats: List<CheatInfo> = emptyList()
    private set

  /**
   * The core's arguments. discArg: the disc as the core opens it ("none" for the dashboard); loadState:
   * boot into the savestate at this path; relaunch: boot the XBE of the saved launch data page (a
   * title's XLaunchNewImage); pads: the players with a controller plugged in (Controllers.Config.padMask).
   * Blocking: it may unpack a mod's files.
   */
  fun arguments(discArg: String, loadState: String? = null, relaunch: Boolean = false, pads: Int): List<String> = buildList {
    add(discArg)
    add(hddDir(platform).absolutePath)
    /* the dashboard: C:\xboxdash.xbe with no disc */
    if (dashboard) add("dash")
    if (loadState != null) {
      add("loadstate=$loadState")
    } else if (relaunch) {
      add("relaunch")
    }
    platform.build.version.takeIf { it.isNotEmpty() }?.let { add("version=$it") }
    /* The app's settings, under this game's overrides. */
    val prefs = AppPrefs(platform)
    val settings = RunSettings(platform, disc?.let { GameOverrides(platform, key) })
    /* Every frame presented at once, no vblank wait: on by default. */
    if (settings.uncapped) add("uncap")
    /* The HLE GPU's render scale, 1-4x the title's resolution. */
    add("scale=${settings.renderScale}")
    /* The picture's shape: auto (the game's), 4:3, 16:9 or stretch. */
    add("aspect=${settings.aspectRatio}")
    /* Anti-aliasing: FXAA over each frame, and how a picture smaller than
     * the screen is scaled up (a larger one is averaged down). */
    /* Less to draw, for a device that can't draw it all. */
    if (settings.linesDrawn != 480) add("lines=${settings.linesDrawn}")
    if (settings.cuts.isNotEmpty()) add("cut=" + settings.cuts.joinToString(","))
    add("fxaa=${if (settings.fxaa) 1 else 0}")
    add("upscale=${settings.upscaleFilter}")
    /* The console's video settings (widescreen, 480p/720p/1080i, the cable)
     * and its language. */
    add("video=%x".format(settings.videoFlags()))
    add("avpack=${settings.avPack}")
    add("lang=${settings.xboxLanguage()}")
    /* The console's clock (the device's time, or as set in the settings) and
     * the device's time zone. */
    prefs.clockOffset?.let { add("clock=$it") }
    add("tz=${platform.device.timeZoneOffset}")
    /* Shaders compiled off the render thread (draws needing one skipped
     * meanwhile), and the ones cached built before the game starts. */
    add("asyncpipe=${if (settings.asyncShaders) 1 else 0}")
    add("prebuild=${if (settings.prebuildShaders) 1 else 0}")
    /* Reads take a quarter of the console's drives' time, their thread
     * waiting (the game's other threads run meanwhile, as on the console). */
    add("devtime=${if (settings.consoleTiming) 1 else 0}")
    /* The console's network (native/net): system link with the consoles on
     * this network (on Android their broadcasts reach it under the multicast
     * lock), or through an XLink Kai engine; the Internet through NAT,
     * Insignia's DNS server given by DHCP (Xbox Live); off, no cable. */
    when (prefs.networkMode) {
      AppPrefs.NET_LAN -> {
        add("net=lan")
        platform.device.broadcastAddress()?.let { add("lanbcast=$it") }
        prefs.lanPeers.replace(" ", "").takeIf { it.isNotEmpty() }?.let { add("lanpeers=$it") }
      }
      AppPrefs.NET_KAI -> prefs.kaiEngine.trim().takeIf { it.isNotEmpty() }?.let {
        add("net=kai")
        add("kai=$it")
      }
      AppPrefs.NET_INSIGNIA -> {
        add("net=nat")
        add("dns=${prefs.insigniaDns.trim().ifEmpty { AppPrefs.INSIGNIA_DNS }}")
      }
    }
    /* The game's mods (their files and XBE patches) and cheats (mods/):
     * the manifest the core reads as the disc opens. */
    modsManifest()?.let { add("mods=${it.absolutePath}") }
    /* The players with a controller plugged in at boot: player 1 and those a
     * connected controller plays as. */
    add("pads=%x".format(pads))
  }

  /** The manifest when the disc's title has mods or cheats. */
  private fun modsManifest(): File? {
    if (disc == null || !ModCatalog.has(platform, key)) return null
    return runCatching { ModRun.write(platform, key) }
      .onFailure { Log.e("hakuX-mods", "mods: ${it.message}") }
      .getOrNull()
      ?.let { (file, all) ->
        cheats = all
        file
      }
  }

  companion object {
    /** The dashboard's title ID (xboxdash.xbe's certificate): its settings and savestates' key. */
    private const val DASHBOARD_TITLE_ID = 0xFFFE0000L

    /** The emulated hard disk's folder (the core's <hdd>). */
    fun hddDir(platform: AppPlatform) = File(platform.filesDir, "native/hdd")
  }
}
