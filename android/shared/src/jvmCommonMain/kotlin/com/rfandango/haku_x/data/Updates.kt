package com.rfandango.haku_x.data

import com.rfandango.haku_x.platform.AppPlatform
import com.rfandango.haku_x.platform.Log
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.atomic.AtomicBoolean

/**
 * hakuX's releases on GitHub (rfandango/hakuX): the latest one, when it is newer than this app, with
 * its notes and its APK. A check runs once as the app's screens start, and on demand in the settings;
 * the platform's updater then gets and installs it. A platform without one (AppPlatform.updater) doesn't
 * check either: Linux's app comes with the system that has it.
 */
object Updates {
  private const val TAG = "hakuX-update"
  private const val REPO = "rfandango/hakuX"
  private const val TIMEOUT_MS = 15_000

  class Release(
    /** "1.1.0" (the tag without its "v"). */
    val version: String,
    val title: String,
    /** The release notes, Markdown. */
    val notes: String,
    val apkUrl: String,
    val apkSize: Long,
  )

  private val _available = MutableStateFlow<Release?>(null)

  /** The newer release a check found (the library's update button), or null. */
  val available: StateFlow<Release?> = _available

  private val startChecked = AtomicBoolean(false)

  /**
   * The version this app is: its versionName. Debug builds take the one in files/debug_update_version
   * instead, when there is one (to try the update path against an older version).
   */
  fun installedVersion(platform: AppPlatform): String {
    if (platform.build.debug) {
      runCatching { File(platform.filesDir, "debug_update_version").readText().trim() }.getOrNull()
        ?.takeIf { it.isNotEmpty() }?.let { return it }
    }
    return platform.build.version
  }

  /**
   * The latest release, when newer than this app (null: none newer, or no release with an APK).
   * Network and format failures throw.
   */
  suspend fun check(platform: AppPlatform): Release? = withContext(Dispatchers.IO) {
    val conn = open(platform, "https://api.github.com/repos/$REPO/releases/latest")
    conn.setRequestProperty("Accept", "application/vnd.github+json")
    try {
      when (conn.responseCode) {
        HttpURLConnection.HTTP_OK -> Unit
        HttpURLConnection.HTTP_NOT_FOUND -> return@withContext null    // no release yet
        else -> throw IOException("GitHub answered ${conn.responseCode}")
      }
      val json = JSONObject(conn.inputStream.bufferedReader().use { it.readText() })
      val version = json.getString("tag_name").trim().removePrefix("v").removePrefix("V")
      val assets = json.optJSONArray("assets")
      val apk = (0 until (assets?.length() ?: 0)).map { assets!!.getJSONObject(it) }
        .firstOrNull { it.optString("name").endsWith(".apk", ignoreCase = true) }
      val newer = compareVersions(version, installedVersion(platform)) > 0
      Log.i(TAG, "latest release $version (this app ${installedVersion(platform)}): " +
        if (apk == null) "no APK" else if (newer) "newer" else "not newer")
      if (apk == null || !newer) return@withContext null
      Release(
        version = version,
        title = json.optString("name").ifBlank { "hakuX $version" },
        notes = json.optString("body"),
        apkUrl = apk.getString("browser_download_url"),
        apkSize = apk.optLong("size"),
      )
    } finally {
      conn.disconnect()
    }
  }.also { _available.value = it }

  /**
   * The check as the app's screens start: once a process, quietly (a failure is only logged).
   * Leftover downloads go first. The release found, or null.
   */
  suspend fun checkAtStart(platform: AppPlatform): Release? {
    if (!startChecked.compareAndSet(false, true)) return null
    withContext(Dispatchers.IO) { File(platform.cacheDir, "updates").deleteRecursively() }
    return runCatching { check(platform) }
      .onFailure { Log.w(TAG, "check at start: ${it.message}") }
      .getOrNull()
  }

  /** a < b: negative; numeric parts compared in turn ("1.10" after "1.9"), a missing one as 0. */
  fun compareVersions(a: String, b: String): Int {
    fun parts(v: String) = v.split('.', '-', '+').map { p -> p.takeWhile(Char::isDigit).toIntOrNull() ?: 0 }
    val x = parts(a)
    val y = parts(b)
    for (i in 0 until maxOf(x.size, y.size)) {
      val c = x.getOrElse(i) { 0 }.compareTo(y.getOrElse(i) { 0 })
      if (c != 0) return c
    }
    return 0
  }

  internal fun open(platform: AppPlatform, url: String): HttpURLConnection =
    (URL(url).openConnection() as HttpURLConnection).apply {
      connectTimeout = TIMEOUT_MS
      readTimeout = TIMEOUT_MS
      instanceFollowRedirects = true      // a release asset redirects to GitHub's file host
      setRequestProperty("User-Agent", platform.build.userAgent)
    }
}

/** How this app is replaced by a newer release. */
interface UpdateInstaller {
  /** Tells the user of a release found as the app started, over whatever shows. */
  fun announce(release: Updates.Release)
  /** The release's app, downloaded and checked to be this one (progress: bytes so far, the total or 0). */
  suspend fun download(release: Updates.Release, progress: (Long, Long) -> Unit): File
  /** Asks the user, then replaces this app. */
  suspend fun install(apk: File)
}
