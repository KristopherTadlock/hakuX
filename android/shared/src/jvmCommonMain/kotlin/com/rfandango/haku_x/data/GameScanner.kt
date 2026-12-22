package com.rfandango.haku_x.data

import com.rfandango.haku_x.platform.AppPlatform
import java.util.ArrayDeque
import java.util.Locale

/**
 * A game image; title is the file's name until its disc's own title is read
 * (DiscInfoCache). relativePath is within folder, the games folder it was
 * found in.
 */
data class Game(
  val title: String,
  val uri: String,
  val relativePath: String,
  val sizeBytes: Long,
  val folder: String,
)

/** The games in a folder (and its subfolders): a listing, no image is opened. */
object GameScanner {
  private val gameExts = setOf("iso", "xiso", "cso", "cci")

  /**
   * Every folder's games, by title. A file two folders reach (one inside the
   * other) is listed once: its document is the same, its URIs (one per
   * folder) are not. Blocking.
   */
  fun scan(platform: AppPlatform, folders: List<String>): List<Game> {
    val seen = HashSet<String>()
    return folders.flatMap { scan(platform, it) }
      .filter { seen.add(platform.storage.documentId(it.uri)) }
      .sortedBy { it.title.lowercase(Locale.ROOT) }
  }

  /** Blocking (the folders are listed): call off the main thread. */
  fun scan(platform: AppPlatform, folder: String): List<Game> {
    val storage = platform.storage
    val stack = ArrayDeque<Pair<String, String>>()
    stack.add((storage.rootId(folder) ?: return emptyList()) to "")

    val games = ArrayList<Game>()
    while (stack.isNotEmpty()) {
      val (id, prefix) = stack.removeLast()
      val entries = try {
        storage.list(folder, id)
      } catch (_: Exception) {
        continue // a folder that can't be listed now (its card out) is left out
      }
      for (e in entries) {
        if (e.isDirectory) {
          // Converted dumps wait in their own folder, out of the library.
          if (!e.name.equals(XisoConverter.ORIGINALS_FOLDER, ignoreCase = true)) {
            stack.add(e.id to "$prefix${e.name}/")
          }
        } else if (isSupported(e.name)) {
          games += Game(
            title = toTitle(e.name),
            uri = storage.uriOf(folder, e.id),
            relativePath = prefix + e.name,
            sizeBytes = e.size,
            folder = folder,
          )
        }
      }
    }

    // A raw .iso with a converted .xiso.iso beside it is shown once.
    val paths = games.mapTo(HashSet()) { it.relativePath.lowercase(Locale.ROOT) }
    games.removeAll { game ->
      val lower = game.relativePath.lowercase(Locale.ROOT)
      lower.endsWith(".iso") && !lower.endsWith(".xiso.iso") &&
        paths.contains(lower.substringBeforeLast(".iso") + ".xiso.iso")
    }
    games.sortBy { it.title.lowercase(Locale.ROOT) }
    return games
  }

  private fun isSupported(name: String): Boolean {
    val lower = name.lowercase(Locale.ROOT)
    if (lower.endsWith(".xiso.iso")) {
      return true
    }
    val ext = lower.substringAfterLast('.', "")
    return ext.isNotEmpty() && ext in gameExts
  }

  /** A game's title from its file's name (toTitle); brackets kept when asked. */
  fun fileTitle(relativePath: String, brackets: Boolean = false): String =
    toTitle(relativePath.substringAfterLast('/'), brackets)

  /**
   * A file's name as a title: the extension dropped, and anything in
   * brackets too ("(USA, Japan) (En,Ja)", "[!]"), unless that leaves nothing.
   */
  private fun toTitle(fileName: String, brackets: Boolean = false): String {
    val lower = fileName.lowercase(Locale.ROOT)
    val name = when {
      lower.endsWith(".xiso.iso") -> fileName.dropLast(".xiso.iso".length)
      fileName.contains('.') -> fileName.substringBeforeLast('.')
      else -> fileName
    }.trim()
    if (brackets) return name
    return name.replace(BRACKETED, " ").replace(SPACES, " ").trim().ifEmpty { name }
  }

  // Every bracket escaped: Android's ICU regex rejects a bare '}' (and ']').
  private val BRACKETED = Regex("""\([^\)]*\)|\[[^\]]*\]|\{[^\}]*\}""")
  private val SPACES = Regex("""\s+""")
}
