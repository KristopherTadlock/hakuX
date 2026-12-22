package com.rfandango.haku_x.platform

import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/** file, whole or not at all: written beside itself and renamed into place. sync: on the disk when this returns. */
internal fun writeWhole(file: File, bytes: ByteArray, sync: Boolean = false) {
  file.parentFile?.mkdirs()
  val tmp = File(file.parentFile, "${file.name}.tmp")
  FileOutputStream(tmp).use {
    it.write(bytes)
    if (sync) it.fd.sync()
  }
  Files.move(tmp.toPath(), file.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
}

/**
 * A KeyValueStore in <name>.xml, as SharedPreferences keeps it. Read once; each edit writes the file
 * before it returns, so nothing is lost when the app ends to start a game. One process has it at a time
 * (docs/linux/design/01-run-contract.md).
 */
internal class FileKeyValueStore(dir: File, private val name: String) : KeyValueStore {
  private val file = File(dir, "$name.xml")

  private val map: MutableMap<String, Any> by lazy {
    try {
      if (file.isFile) SharedPrefsXml.parse(file.readText()).toMutableMap() else mutableMapOf()
    } catch (e: Exception) {
      // kept, to look at; the settings start over
      Log.w(TAG, "$name.xml can't be read: ${e.message}")
      runCatching { file.renameTo(File(dir, "$name.xml.damaged")) }
      mutableMapOf()
    }
  }

  private inline fun <reified T> get(key: String, default: T): T {
    val v = synchronized(this) { map[key] } ?: return default
    return v as? T ?: throw ClassCastException("$name: $key is a ${v.javaClass.simpleName}")
  }

  override fun getString(key: String, default: String?): String? = get(key, default)
  override fun getBoolean(key: String, default: Boolean): Boolean = get(key, default)
  override fun getInt(key: String, default: Int): Int = get(key, default)
  override fun getLong(key: String, default: Long): Long = get(key, default)
  override fun getFloat(key: String, default: Float): Float = get(key, default)
  override fun getStringSet(key: String, default: Set<String>?): Set<String>? = get<Set<String>?>(key, default)
  override fun contains(key: String): Boolean = synchronized(this) { key in map }
  override fun all(): Map<String, Any?> = synchronized(this) { LinkedHashMap(map) }
  override fun edit(): KeyValueStore.Editor = Editor()

  private inner class Editor : KeyValueStore.Editor {
    /** null: removed. */
    private val changes = LinkedHashMap<String, Any?>()
    private var clear = false

    private fun put(key: String, value: Any?) = apply { changes[key] = value }

    override fun putString(key: String, value: String?) = put(key, value)
    override fun putBoolean(key: String, value: Boolean) = put(key, value)
    override fun putInt(key: String, value: Int) = put(key, value)
    override fun putLong(key: String, value: Long) = put(key, value)
    override fun putFloat(key: String, value: Float) = put(key, value)
    override fun putStringSet(key: String, value: Set<String>?) = put(key, value?.toSet())
    override fun remove(key: String) = put(key, null)
    override fun clear() = apply { clear = true }
    override fun apply() { write(sync = false) }
    override fun commit() = write(sync = true)

    private fun write(sync: Boolean): Boolean = synchronized(this@FileKeyValueStore) {
      if (clear) map.clear()
      for ((k, v) in changes) if (v == null) map.remove(k) else map[k] = v
      try {
        writeWhole(file, SharedPrefsXml.write(map).toByteArray(), sync)
        true
      } catch (e: IOException) {
        Log.w(TAG, "$name.xml can't be written: ${e.message}")
        false
      }
    }
  }

  private companion object {
    const val TAG = "hakuX-prefs"
  }
}
