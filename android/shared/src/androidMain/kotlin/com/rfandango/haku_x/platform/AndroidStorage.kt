package com.rfandango.haku_x.platform

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import android.provider.OpenableColumns
import androidx.documentfile.provider.DocumentFile
import com.rfandango.haku_x.shared.R
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.channels.FileChannel

/** The user's files through the Storage Access Framework: the games folders' tree URIs and the documents in them. */
internal class AndroidStorage(private val context: Context) : GamesStorage {
  private val resolver get() = context.contentResolver

  override fun persistPermission(uri: String, write: Boolean) {
    var flags = Intent.FLAG_GRANT_READ_URI_PERMISSION
    if (write) {
      flags = flags or Intent.FLAG_GRANT_WRITE_URI_PERMISSION
    }
    try {
      resolver.takePersistableUriPermission(Uri.parse(uri), flags)
    } catch (_: SecurityException) {
    }
  }

  override fun releasePermission(uri: String) {
    try {
      resolver.releasePersistableUriPermission(
        Uri.parse(uri),
        Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
      )
    } catch (_: SecurityException) {
    }
  }

  override fun hasReadPermission(uri: String): Boolean {
    val u = Uri.parse(uri)
    return resolver.persistedUriPermissions.any { it.uri == u && it.isReadPermission }
  }

  /** A folder the app may still read, and that still exists. */
  override fun isFolderReady(uri: String?): Boolean {
    if (uri == null || !hasReadPermission(uri)) {
      return false
    }
    val root = DocumentFile.fromTreeUri(context, Uri.parse(uri)) ?: return false
    return root.exists() && root.isDirectory
  }

  override fun folderLabel(uri: String): String {
    val name = DocumentFile.fromTreeUri(context, Uri.parse(uri))?.name
    return if (!name.isNullOrBlank()) name else uri
  }

  /**
   * "Internal storage › ROMs/xbox" (the external storage provider's tree
   * IDs are volume:path; another provider's folder shows its own label).
   */
  override fun folderPlace(uri: String): String {
    val u = Uri.parse(uri)
    val id = try {
      DocumentsContract.getTreeDocumentId(u)
    } catch (_: IllegalArgumentException) {
      return folderLabel(uri)
    }
    if (u.authority != EXTERNAL_STORAGE_AUTHORITY || ':' !in id) {
      return folderLabel(uri)
    }
    val volume = id.substringBefore(':')
    val where = context.getString(
      if (volume == "primary") R.string.storage_internal else R.string.storage_removable,
    )
    return "$where › ${id.substringAfter(':')}"
  }

  override fun rootId(folder: String): String? {
    val u = Uri.parse(folder)
    return try {
      if (DocumentsContract.isDocumentUri(context, u)) DocumentsContract.getDocumentId(u) else DocumentsContract.getTreeDocumentId(u)
    } catch (_: IllegalArgumentException) {
      null
    }
  }

  /**
   * One query a folder for its children's IDs, names, types and sizes (DocumentFile asked the
   * provider again for each child's name, type, type and size: 38 games took the Odin 270 ms).
   */
  override fun list(folder: String, id: String): List<FolderEntry> {
    val out = ArrayList<FolderEntry>()
    val children = DocumentsContract.buildChildDocumentsUriUsingTree(Uri.parse(folder), id)
    resolver.query(children, CHILD_COLUMNS, null, null, null)?.use { c ->
      while (c.moveToNext()) {
        val childId = c.getString(0) ?: continue
        val name = c.getString(1) ?: continue
        val mime = c.getString(2)
        if (mime.isNullOrEmpty()) continue
        out += FolderEntry(childId, name, mime == Document.MIME_TYPE_DIR, if (c.isNull(3)) 0L else c.getLong(3))
      }
    }
    return out
  }

  /** The URIs are DocumentFile's. */
  override fun uriOf(folder: String, id: String): String =
    DocumentsContract.buildDocumentUriUsingTree(Uri.parse(folder), id).toString()

  override fun uriOf(file: File): String = Uri.fromFile(file).toString()

  override fun documentId(uri: String): String =
    try {
      DocumentsContract.getDocumentId(Uri.parse(uri))
    } catch (_: IllegalArgumentException) {
      uri
    }

  override fun parentOf(folder: String, relativePath: String): WritableFolder? {
    var dir = DocumentFile.fromTreeUri(context, Uri.parse(folder)) ?: return null
    for (segment in relativePath.split('/').dropLast(1)) {
      dir = dir.findFile(segment)?.takeIf { it.isDirectory } ?: return null
    }
    return DocumentFolder(dir)
  }

  override fun size(uri: String): Long = runCatching {
    resolver.query(Uri.parse(uri), arrayOf(OpenableColumns.SIZE), null, null, null)?.use { c ->
      if (c.moveToFirst()) c.getLong(0) else 0L
    }
  }.getOrNull() ?: 0L

  override fun length(uri: String): Long =
    runCatching { resolver.openAssetFileDescriptor(Uri.parse(uri), "r")!!.use { it.length } }.getOrDefault(-1L)

  override fun <T> read(uri: String, use: (FileChannel) -> T): T =
    (resolver.openFileDescriptor(Uri.parse(uri), "r") ?: throw IOException("Can't read $uri")).use { pfd ->
      FileInputStream(pfd.fileDescriptor).use { use(it.channel) }
    }

  override fun input(uri: String): InputStream =
    resolver.openInputStream(Uri.parse(uri)) ?: throw IOException("Can't read $uri")

  override fun output(uri: String): OutputStream =
    resolver.openOutputStream(Uri.parse(uri), "wt") ?: throw IOException("Can't write $uri")

  private inner class DocumentFolder(private val dir: DocumentFile) : WritableFolder {
    override fun has(name: String) = dir.findFile(name) != null

    override fun create(mime: String, name: String): NewFile? = dir.createFile(mime, name)?.let(::NewDocument)

    override fun moveInto(subfolder: String, uri: String): Boolean {
      val to = dir.findFile(subfolder)?.takeIf { it.isDirectory } ?: dir.createDirectory(subfolder)
      return to != null && DocumentsContract.moveDocument(resolver, Uri.parse(uri), dir.uri, to.uri) != null
    }
  }

  private inner class NewDocument(private val doc: DocumentFile) : NewFile {
    override val uri get() = doc.uri.toString()
    override val name get() = doc.name.orEmpty()
    override val length get() = doc.length()

    override fun <T> write(use: (FileChannel) -> T): T =
      (resolver.openFileDescriptor(doc.uri, "w") ?: throw IOException("Can't write $name")).use { pfd ->
        FileOutputStream(pfd.fileDescriptor).use { use(it.channel) }
      }

    override fun delete() {
      doc.delete()
    }
  }

  private companion object {
    const val EXTERNAL_STORAGE_AUTHORITY = "com.android.externalstorage.documents"
    val CHILD_COLUMNS = arrayOf(
      Document.COLUMN_DOCUMENT_ID,
      Document.COLUMN_DISPLAY_NAME,
      Document.COLUMN_MIME_TYPE,
      Document.COLUMN_SIZE,
    )
  }
}
