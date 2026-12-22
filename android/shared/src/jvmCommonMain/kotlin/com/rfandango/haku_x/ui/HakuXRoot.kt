package com.rfandango.haku_x.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import com.rfandango.haku_x.platform.AppPlatform
import com.rfandango.haku_x.ui.platform.LocalPlatform

/**
 * The whole app, in a HakuXTheme the host has set (AppTheme.load before it). Its host gives what
 * LauncherActivity and LinuxApp do: a lifecycle and a view model store owner, and start, made once.
 */
@Composable
fun HakuXRoot(platform: AppPlatform, host: HakuXHost, start: AppStart) {
  CompositionLocalProvider(LocalPlatform provides platform) {
    HakuXApp(host, needsMigration = start.needsMigration, needsSetup = !start.folderReady, openInsignia = start.openInsignia)
  }
}
