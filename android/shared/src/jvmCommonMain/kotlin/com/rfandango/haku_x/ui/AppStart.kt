package com.rfandango.haku_x.ui

import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.PreviousVersion
import com.rfandango.haku_x.data.hdd.HddStore
import com.rfandango.haku_x.platform.AppPlatform
import java.io.File
import kotlin.concurrent.thread

/**
 * The app's start: what is gone since the last one is forgotten, and which screen comes first. The
 * user's folders the app may no longer read go; the system's own (AppPlatform.providedGamesFolders)
 * count as folders, and are never stored.
 */
class AppStart(platform: AppPlatform) {
  private val prefs = AppPrefs(platform)

  /** There is a games folder: no setup. */
  val folderReady: Boolean
  /** The first start after the update from the xemu-based release: its data comes over first. */
  val needsMigration: Boolean

  init {
    val storage = platform.storage
    val usable = prefs.gamesFolders.filter(storage::hasReadPermission)
    folderReady = usable.isNotEmpty() || platform.providedGamesFolders.isNotEmpty()
    val last = prefs.lastGameUri
    val lastUsable = prefs.lastGamePath?.let { File(it).isFile } == true ||
      (last != null && (storage.hasReadPermission(last) || folderReady))
    prefs.dropStale(lastUsable, usable)
    thread { HddStore(platform).deleteLeftovers() }
    needsMigration = !prefs.previousMigrated && PreviousVersion(platform).find() != null
  }

  /** Insignia's setup started the Setup Assistant or the dashboard, now closed: it opens again. Once. */
  val openInsignia: Boolean by lazy {
    prefs.insigniaWizardResume.also { if (it) prefs.insigniaWizardResume = false }
  }
}
