package com.rfandango.haku_x.data

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInstaller
import android.content.pm.PackageManager
import android.os.Build
import android.util.Log
import android.widget.Toast
import androidx.core.content.IntentCompat
import com.rfandango.haku_x.platform.platform
import com.rfandango.haku_x.shared.R
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext

/**
 * A newer hakuX (Updates) as an APK: downloaded into the cache, checked to be this app signed as this
 * app, and handed to the system installer, which asks the user (UpdateInstallReceiver).
 */
internal class ApkUpdater(private val context: Context) : UpdateInstaller {
  override fun announce(release: Updates.Release) =
    Toast.makeText(context, context.getString(R.string.update_toast, release.version), Toast.LENGTH_LONG).show()

  /**
   * The release's APK, downloaded into the cache (progress: bytes so far, the total or 0), and
   * checked: this app's package, signed as this app is (a release build; a debug build's key is
   * not the release's). Cancelled with its coroutine.
   */
  override suspend fun download(release: Updates.Release, progress: (Long, Long) -> Unit): File =
    withContext(Dispatchers.IO) {
      val dir = File(context.cacheDir, "updates").apply { deleteRecursively(); mkdirs() }
      val apk = File(dir, "hakuX-${release.version}.apk")
      val part = File(dir, apk.name + ".part")
      val conn = Updates.open(context.platform, release.apkUrl)
      try {
        if (conn.responseCode != HttpURLConnection.HTTP_OK) throw IOException("the download answered ${conn.responseCode}")
        val total = conn.contentLengthLong.takeIf { it > 0 } ?: release.apkSize
        var done = 0L
        conn.inputStream.use { input ->
          part.outputStream().use { out ->
            val buf = ByteArray(1 shl 16)
            while (true) {
              currentCoroutineContext().ensureActive()
              val n = input.read(buf)
              if (n < 0) break
              out.write(buf, 0, n)
              done += n
              progress(done, total)
            }
          }
        }
        if (total > 0 && done != total) throw IOException("the download stopped at $done of $total bytes")
      } finally {
        conn.disconnect()
      }
      if (!part.renameTo(apk)) throw IOException("can't keep the download")
      verify(context, apk)
      apk
    }

  /** The APK is hakuX, and (a release build) signed with this app's key. */
  private fun verify(context: Context, apk: File) {
    val pm = context.packageManager
    val flags = if (Build.VERSION.SDK_INT >= 28) PackageManager.GET_SIGNING_CERTIFICATES else 0
    val info = pm.getPackageArchiveInfo(apk.path, flags) ?: throw IOException("the download isn't an app")
    if (info.packageName != RELEASE_PACKAGE) throw IOException("the download is ${info.packageName}, not hakuX")
    if (context.packageName == RELEASE_PACKAGE) {
      val ours = pm.getPackageInfo(context.packageName, PackageManager.GET_SIGNING_CERTIFICATES)
        .signingInfo?.apkContentsSigners.orEmpty().map { it.toCharsString() }.toSet()
      val theirs = info.signingInfo?.apkContentsSigners.orEmpty().map { it.toCharsString() }.toSet()
      if (ours.isEmpty() || ours != theirs) throw IOException("the download isn't signed as this app")
    }
  }

  /**
   * The APK to the system installer (a PackageInstaller session): it asks the user, then replaces
   * this app (UpdateInstallReceiver takes its answers).
   */
  override suspend fun install(apk: File) = withContext(Dispatchers.IO) {
    val installer = context.packageManager.packageInstaller
    val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
    params.setAppPackageName(RELEASE_PACKAGE)
    params.setSize(apk.length())
    val id = installer.createSession(params)
    installer.openSession(id).use { session ->
      session.openWrite("hakuX.apk", 0, apk.length()).use { out ->
        apk.inputStream().use { it.copyTo(out, 1 shl 16) }
        session.fsync(out)
      }
      val flags = PendingIntent.FLAG_UPDATE_CURRENT or
        (if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0)
      val status = PendingIntent.getBroadcast(
        context, id, Intent(context, UpdateInstallReceiver::class.java).setPackage(context.packageName), flags,
      )
      session.commit(status.intentSender)
    }
  }

  private companion object {
    /** The release builds' application id (a debug build's has ".debug"): what the APK must be. */
    const val RELEASE_PACKAGE = "com.rfandango.haku_x"
  }
}

/**
 * The system installer's answers about an update (ApkUpdater.install): its confirmation to show (the
 * user's), or why it failed. On success this app is replaced, its process gone.
 */
class UpdateInstallReceiver : BroadcastReceiver() {
  override fun onReceive(context: Context, intent: Intent) {
    val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)
    when (status) {
      PackageInstaller.STATUS_PENDING_USER_ACTION -> {
        IntentCompat.getParcelableExtra(intent, Intent.EXTRA_INTENT, Intent::class.java)?.let {
          context.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        }
      }
      PackageInstaller.STATUS_SUCCESS -> Log.i("hakuX-update", "installed")
      PackageInstaller.STATUS_FAILURE_ABORTED -> Log.i("hakuX-update", "install cancelled")
      else -> {
        val why = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE) ?: "status $status"
        Log.w("hakuX-update", "install failed: $why")
        Toast.makeText(context, context.getString(R.string.update_install_failed, why), Toast.LENGTH_LONG).show()
      }
    }
  }
}
