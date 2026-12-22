package com.rfandango.haku_x.platform

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.channels.FileChannel
import java.nio.file.Files
import java.nio.file.StandardOpenOption

/** The user's files on Linux: absolute paths, and no permissions beyond the files' own. */
internal class FileStorage : GamesStorage {
  override fun persistPermission(uri: String, write: Boolean) = Unit
  override fun releasePermission(uri: String) = Unit
  /** One that's away (its drive out) may be read once it's back: it stays in the settings. */
  override fun hasReadPermission(uri: String) = File(uri).let { !it.exists() || it.canRead() }
  override fun isFolderReady(uri: String?) = uri != null && File(uri).let { it.isDirectory && it.canRead() }
  override fun folderLabel(uri: String) = File(uri).name.ifEmpty { uri }
  override fun folderPlace(uri: String) = uri

  override fun rootId(folder: String): String? = folder.takeIf { File(it).isDirectory }

  override fun list(folder: String, id: String): List<FolderEntry> {
    val dir = File(id)
    val files = dir.listFiles() ?: throw IOException("Can't read $id")
    return files.filter { !it.name.startsWith(".") && !leadsBack(it, dir) }
      .map { FolderEntry(it.path, it.name, it.isDirectory, if (it.isFile) it.length() else 0L) }
  }

  /** A link to a folder this one is in: following it would never end. */
  private fun leadsBack(f: File, dir: File) =
    Files.isSymbolicLink(f.toPath()) && f.isDirectory && dir.canonicalFile.startsWith(f.canonicalFile)

  override fun uriOf(folder: String, id: String) = id
  override fun uriOf(file: File): String = file.absolutePath
  override fun documentId(uri: String): String = runCatching { File(uri).canonicalPath }.getOrDefault(uri)

  override fun parentOf(folder: String, relativePath: String): WritableFolder? =
    File(folder, relativePath).parentFile?.takeIf { it.isDirectory }?.let(::Folder)

  override fun size(uri: String) = File(uri).length()
  override fun length(uri: String) = File(uri).takeIf { it.isFile }?.length() ?: -1L
  override fun <T> read(uri: String, use: (FileChannel) -> T): T =
    FileChannel.open(File(uri).toPath(), StandardOpenOption.READ).use(use)
  override fun input(uri: String): InputStream = File(uri).inputStream()
  override fun output(uri: String): OutputStream = File(uri).outputStream()

  private class Folder(private val dir: File) : WritableFolder {
    override fun has(name: String) = File(dir, name).exists()

    override fun create(mime: String, name: String): NewFile? =
      File(dir, name).takeIf { runCatching { it.createNewFile() }.getOrDefault(false) }?.let(::Created)

    override fun moveInto(subfolder: String, uri: String): Boolean {
      val to = File(dir, subfolder)
      if (!to.isDirectory && !to.mkdir()) return false
      val from = File(uri)
      val target = File(to, from.name)
      return !target.exists() && from.renameTo(target)
    }
  }

  private class Created(private val file: File) : NewFile {
    override val uri: String get() = file.absolutePath
    override val name: String get() = file.name
    override val length get() = file.length()
    override fun <T> write(use: (FileChannel) -> T): T =
      FileChannel.open(file.toPath(), StandardOpenOption.WRITE, StandardOpenOption.TRUNCATE_EXISTING).use(use)
    override fun delete() {
      file.delete()
    }
  }
}
