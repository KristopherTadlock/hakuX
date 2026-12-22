package com.rfandango.haku_x.res

import androidx.compose.runtime.Composable
import com.rfandango.haku_x.ui.platform.LocalPlatform

/** A text of the app's (R.string), with its arguments. */
@Composable
fun stringResource(id: Int, vararg args: Any): String = LocalPlatform.current.getString(id, *args)

/** A text that counts something (R.plurals), with its arguments. */
@Composable
fun pluralStringResource(id: Int, count: Int, vararg args: Any): String =
  LocalPlatform.current.getQuantityString(id, count, *args)
