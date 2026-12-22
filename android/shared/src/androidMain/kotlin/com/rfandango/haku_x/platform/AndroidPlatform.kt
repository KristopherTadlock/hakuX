package com.rfandango.haku_x.platform

import android.annotation.SuppressLint
import android.app.Application
import android.content.Context
import android.content.pm.ApplicationInfo
import android.text.format.DateFormat
import android.text.format.DateUtils
import android.text.format.Formatter
import com.rfandango.haku_x.data.ApkUpdater
import com.rfandango.haku_x.data.Logs
import com.rfandango.haku_x.data.Network
import com.rfandango.haku_x.data.UpdateInstaller
import com.rfandango.haku_x.res.TextIds
import java.io.File
import java.io.InputStream
import java.util.Date
import java.util.Locale
import java.util.TimeZone

/** The shared app's platform on Android (one a process). */
val Context.platform: AppPlatform get() = AndroidPlatform.of(this)

class AndroidPlatform private constructor(
  /** The application's context: what is Android's alone goes on from here. */
  val context: Context,
) : AppPlatform {
  override val filesDir: File get() = context.filesDir
  override val cacheDir: File get() = context.cacheDir
  override val externalDir: File? get() = context.getExternalFilesDir(null)

  override fun prefs(name: String): KeyValueStore =
    AndroidKeyValueStore(context.getSharedPreferences(name, Context.MODE_PRIVATE))

  override val mainProcess: Boolean get() = Application.getProcessName() == context.packageName

  override val build: BuildInfo by lazy {
    val info = context.packageManager.getPackageInfo(context.packageName, 0)
    BuildInfo(
      version = info.versionName.orEmpty(),
      debug = context.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE != 0,
      stamp = info.lastUpdateTime.toString(),
      system = "Android",
    )
  }

  override val assets = object : BundledAssets {
    override fun list(path: String): List<String> = context.assets.list(path).orEmpty().toList()
    override fun open(path: String): InputStream = context.assets.open(path)
  }

  override val storage: GamesStorage = AndroidStorage(context)

  override val providedGamesFolders: List<String> get() = emptyList()

  override val device = object : DeviceInfo {
    override val language: String get() = Locale.getDefault().language
    override val timeZoneOffset get() = TimeZone.getDefault().getOffset(System.currentTimeMillis()) / 60_000
    override fun broadcastAddress() = Network.broadcastAddress(context)
  }

  override val pads: PadDevices = AndroidPads(context)

  override fun getString(id: Int, vararg args: Any): String =
    if (args.isEmpty()) context.getString(TextIds.strings[id]) else context.getString(TextIds.strings[id], *args)

  override fun getQuantityString(id: Int, count: Int, vararg args: Any): String =
    context.resources.getQuantityString(TextIds.plurals[id], count, *args)

  override val formats = object : Formats {
    override fun size(bytes: Long): String = Formatter.formatShortFileSize(context, bytes)
    override fun day(ms: Long): String = DateFormat.getMediumDateFormat(context).format(Date(ms))
    override fun dayAndTime(ms: Long, year: Boolean): String = DateUtils.formatDateTime(
      context, ms,
      DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_TIME or (if (year) DateUtils.FORMAT_SHOW_YEAR else 0),
    )
  }

  override val updater: UpdateInstaller = ApkUpdater(context)
  override val logs = object : LogExport {
    override fun export(folder: String) = Logs.export(context, folder)
  }

  companion object {
    @SuppressLint("StaticFieldLeak") // the application's
    @Volatile private var instance: AndroidPlatform? = null

    fun of(context: Context): AndroidPlatform = instance ?: synchronized(this) {
      instance ?: AndroidPlatform(context.applicationContext).also { instance = it }
    }
  }
}
