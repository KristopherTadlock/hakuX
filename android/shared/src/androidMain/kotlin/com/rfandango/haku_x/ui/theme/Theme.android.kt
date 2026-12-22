package com.rfandango.haku_x.ui.theme

import android.content.Context
import android.content.res.Configuration
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.platform.platform

/** Dark, as a view-based screen starts (the game's activity: its menus): the setting, read now. */
fun AppTheme.isDark(context: Context) = isDark(
  AppPrefs(context.platform).theme,
  (context.resources.configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES,
)
