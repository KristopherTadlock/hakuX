package com.rfandango.haku_x.platform

import android.content.SharedPreferences

/** SharedPreferences as a KeyValueStore. From Joey64 (GPL-3.0-or-later), AndroidKeyValueStore.kt. */
internal class AndroidKeyValueStore(private val prefs: SharedPreferences) : KeyValueStore {
  override fun getString(key: String, default: String?): String? = prefs.getString(key, default)
  override fun getBoolean(key: String, default: Boolean) = prefs.getBoolean(key, default)
  override fun getInt(key: String, default: Int) = prefs.getInt(key, default)
  override fun getLong(key: String, default: Long) = prefs.getLong(key, default)
  override fun getFloat(key: String, default: Float) = prefs.getFloat(key, default)
  override fun getStringSet(key: String, default: Set<String>?): Set<String>? = prefs.getStringSet(key, default)
  override fun contains(key: String) = prefs.contains(key)
  override fun all(): Map<String, Any?> = prefs.all
  override fun edit(): KeyValueStore.Editor = Editor(prefs.edit())

  private class Editor(private val e: SharedPreferences.Editor) : KeyValueStore.Editor {
    override fun putString(key: String, value: String?) = also { e.putString(key, value) }
    override fun putBoolean(key: String, value: Boolean) = also { e.putBoolean(key, value) }
    override fun putInt(key: String, value: Int) = also { e.putInt(key, value) }
    override fun putLong(key: String, value: Long) = also { e.putLong(key, value) }
    override fun putFloat(key: String, value: Float) = also { e.putFloat(key, value) }
    override fun putStringSet(key: String, value: Set<String>?) = also { e.putStringSet(key, value) }
    override fun remove(key: String) = also { e.remove(key) }
    override fun clear() = also { e.clear() }
    override fun apply() = e.apply()
    override fun commit() = e.commit()
  }
}
