package com.rfandango.haku_x.platform

/**
 * One named store of settings, as SharedPreferences keeps it (Android's is just that; Linux's a file
 * of the same name, keys and types). From Joey64 (GPL-3.0-or-later), KeyValueStore.kt.
 *
 * putString(key, null) removes; a get of another type than the stored one throws; contains() tells a
 * value never set from a default. apply() is in memory at once, commit() on disk when it returns.
 */
interface KeyValueStore {
  fun getString(key: String, default: String?): String?
  fun getBoolean(key: String, default: Boolean): Boolean
  fun getInt(key: String, default: Int): Int
  fun getLong(key: String, default: Long): Long
  fun getFloat(key: String, default: Float): Float
  fun getStringSet(key: String, default: Set<String>?): Set<String>?
  fun contains(key: String): Boolean
  fun all(): Map<String, Any?>
  fun edit(): Editor

  interface Editor {
    fun putString(key: String, value: String?): Editor
    fun putBoolean(key: String, value: Boolean): Editor
    fun putInt(key: String, value: Int): Editor
    fun putLong(key: String, value: Long): Editor
    fun putFloat(key: String, value: Float): Editor
    fun putStringSet(key: String, value: Set<String>?): Editor
    fun remove(key: String): Editor
    fun clear(): Editor
    fun apply()
    fun commit(): Boolean
  }
}

/** The edits in one batch, as androidx.core's SharedPreferences.edit does it. */
inline fun KeyValueStore.edit(commit: Boolean = false, action: KeyValueStore.Editor.() -> Unit) {
  val e = edit()
  e.action()
  if (commit) e.commit() else e.apply()
}
