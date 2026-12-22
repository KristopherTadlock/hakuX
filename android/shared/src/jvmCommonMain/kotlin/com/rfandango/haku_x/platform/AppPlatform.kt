package com.rfandango.haku_x.platform

import com.rfandango.haku_x.data.UpdateInstaller
import java.io.File
import java.io.InputStream
import java.io.OutputStream
import java.nio.channels.FileChannel

/**
 * What the shared app needs of the system it runs on: Android's is made from a Context
 * (AndroidPlatform), Linux's from HAKUX_HOME (LinuxPlatform). Nothing here needs the screens, so a
 * game's arguments can be made without them (run/PrepareRun).
 *
 * A game, a folder or a file the user picked is named by a string: Android's a content URI, Linux's an
 * absolute path. The stored settings hold these strings as they are.
 */
interface AppPlatform {
  /** The app's files (native/hdd, native/states, controllers.json, ...). */
  val filesDir: File
  val cacheDir: File
  /** Where the xemu-based release kept its files as well (Android's external files folder), or null. */
  val externalDir: File?

  /** The store of this name; the same file each time. */
  fun prefs(name: String): KeyValueStore

  /** This process shows the app's screens (Android runs a game in another one, with its own cached stores). */
  val mainProcess: Boolean

  val build: BuildInfo
  val assets: BundledAssets
  val storage: GamesStorage
  /** Games folders the system gives the app, listed after the user's own and never stored; Android has none. */
  val providedGamesFolders: List<String>
  val device: DeviceInfo
  val pads: PadDevices

  /** A text of the app's (res/R), with its arguments filled in. */
  fun getString(id: Int, vararg args: Any): String
  /** The same of the texts that count something. */
  fun getQuantityString(id: Int, count: Int, vararg args: Any): String

  /** Sizes and dates as this system writes them. */
  val formats: Formats

  /** Gets and installs a newer release; null where the system that has the app does that (Linux). */
  val updater: UpdateInstaller?
  /** The app's own logs; null where the session keeps them (Linux). */
  val logs: LogExport?
}

interface Formats {
  /** "1.20 GB". */
  fun size(bytes: Long): String
  /** A day: "Jan 2, 2003". */
  fun day(ms: Long): String
  /** A day and time, the year too (always, or when it isn't this one). */
  fun dayAndTime(ms: Long, year: Boolean = false): String
}

interface LogExport {
  /** One ZIP of the logs into the picked folder: its name, or null when it couldn't. Blocking. */
  fun export(folder: String): String?
}

/** The app's version and kind. */
class BuildInfo(
  /** "1.3.0". */
  val version: String,
  val debug: Boolean,
  /** Changes whenever the app is installed anew: what was unpacked from its assets is unpacked again. */
  val stamp: String,
  /** "Android" or "Linux", for the User-Agent of its downloads. */
  val system: String,
) {
  val userAgent get() = "hakuX/$version ($system)"
}

/** The files packed with the app (mods/). */
interface BundledAssets {
  /** The names in a folder; none for a file or nothing there. */
  fun list(path: String): List<String>
  /** Throws IOException when there is no such file. */
  fun open(path: String): InputStream
}

/** The device, as the console's settings follow it. */
interface DeviceInfo {
  /** ISO 639 code. */
  val language: String
  /** Minutes east of UTC now. */
  val timeZoneOffset: Int
  /** The local network's broadcast address and prefix ("a.b.c.d/bits"), or null. */
  fun broadcastAddress(): String?
}

/** A file or folder in a games folder. */
class FolderEntry(val id: String, val name: String, val isDirectory: Boolean, val size: Long)

/** A new file in a folder. */
interface NewFile {
  val uri: String
  /** As it was made: the provider may have changed the name asked for. */
  val name: String
  val length: Long
  fun <T> write(use: (FileChannel) -> T): T
  fun delete()
}

/** A folder that can be written to. */
interface WritableFolder {
  fun has(name: String): Boolean
  /** null: it can't be made. */
  fun create(mime: String, name: String): NewFile?
  /** A file of this folder into its subfolder (made when missing); false: it stayed where it was. */
  fun moveInto(subfolder: String, uri: String): Boolean
}

/** The user's files: the games folders and what's in them, and the files and folders picked. */
interface GamesStorage {
  /** The access just given to a picked file or folder, kept for the next starts. */
  fun persistPermission(uri: String, write: Boolean = true)
  fun releasePermission(uri: String)
  fun hasReadPermission(uri: String): Boolean
  /** A folder the app may read, and that exists. */
  fun isFolderReady(uri: String?): Boolean
  /** The folder's name. */
  fun folderLabel(uri: String): String
  /** Where it is, for telling two of the same name apart. */
  fun folderPlace(uri: String): String

  /** The folder's own id for list, or null when it isn't one. */
  fun rootId(folder: String): String?
  /** What the folder id holds, folder being the games folder it was reached from. Blocking; throws when it can't be read. */
  fun list(folder: String, id: String): List<FolderEntry>
  fun uriOf(folder: String, id: String): String
  /** The same for one file reached through two folders. */
  fun documentId(uri: String): String
  /** The folder a file of a games folder is in (relativePath: the file's, within it). */
  fun parentOf(folder: String, relativePath: String): WritableFolder?

  /** A file's size; 0 when it isn't known. */
  fun size(uri: String): Long
  /** The bytes input will give; -1 when that isn't known. */
  fun length(uri: String): Long
  /** Random access to a file; throws IOException when it can't be opened. */
  fun <T> read(uri: String, use: (FileChannel) -> T): T
  fun input(uri: String): InputStream
  /** Written from its start, what it held dropped. */
  fun output(uri: String): OutputStream
  /** A file of the app's own, as one the user could have picked. */
  fun uriOf(file: File): String
}
