package com.rfandango.haku_x.ui.platform

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rfandango.haku_x.platform.AppPlatform
import com.rfandango.haku_x.res.R
import com.rfandango.haku_x.res.stringResource
import com.rfandango.haku_x.ui.common.AppDialog
import com.rfandango.haku_x.ui.common.ConfirmDialog
import com.rfandango.haku_x.ui.common.rememberFocusOnShow
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** What the file browser is asked for. */
internal sealed interface Browse {
  /** A folder, from the one given. */
  class Folder(val start: String?) : Browse
  /** A file with the extension given (null: any). */
  class OpenFile(val extension: String?) : Browse
  /** A folder to put a new file of this name in. */
  class Save(val name: String) : Browse
}

/** A folder's folders, then its files, by name; null when it can't be read. Hidden ones are left out. */
internal class Listing(val folders: List<File>, val files: List<File>) {
  companion object {
    fun of(dir: File, extension: String?): Listing? {
      val all = dir.listFiles()?.filter { !it.name.startsWith(".") } ?: return null
      val (folders, files) = all.sortedBy { it.name.lowercase() }.partition { it.isDirectory }
      return Listing(folders, files.filter { it.isFile && (extension == null || it.extension.equals(extension, true)) })
    }

    /** Where to begin: the games folders the system gives, the home folder, the drives, the root. */
    fun places(platform: AppPlatform): List<File> {
      fun inside(path: String) = File(path).listFiles().orEmpty().filter { it.isDirectory && it.canRead() }.sortedBy { it.name }
      val home = File(System.getenv("HOME")?.ifEmpty { null } ?: System.getProperty("user.home"))
      val drives = inside("/run/media").flatMap { inside(it.path) } + inside("/media") + inside("/mnt")
      return (platform.providedGamesFolders.map(::File) + home + drives + File("/"))
        .filter { it.isDirectory }.distinctBy { it.path }
    }

    /** The folder itself or, when it's gone, the nearest one above it. */
    fun nearest(path: String?): File? =
      path?.let { p -> generateSequence(File(p)) { it.parentFile }.firstOrNull { it.isDirectory && it.canRead() } }
  }
}

/** Where a file was last picked or saved, for the next time. */
private var lastFolder: String? = null

/**
 * Linux's folder and file picker, in the app (there is no system one): a list a controller walks, its
 * back button leaving it. onDone gets the path, or null.
 */
@Composable
internal fun FileBrowser(what: Browse, onDone: (String?) -> Unit) {
  val platform = LocalPlatform.current
  // null: the places
  var dir by remember { mutableStateOf(Listing.nearest(if (what is Browse.Folder) what.start else lastFolder)) }
  var replacing by remember { mutableStateOf<File?>(null) }

  fun done(f: File) {
    if (what !is Browse.Folder) lastFolder = dir?.path
    onDone(f.absolutePath)
  }

  AppDialog(
    onDismissRequest = { onDone(null) },
    title = {
      Text(
        when (what) {
          is Browse.Folder -> stringResource(R.string.browse_folder)
          is Browse.OpenFile -> stringResource(R.string.browse_file)
          is Browse.Save -> stringResource(R.string.browse_save, what.name)
        },
      )
    },
    text = {
      Column {
        Text(
          dir?.path ?: stringResource(R.string.browse_places),
          style = MaterialTheme.typography.bodySmall,
          color = MaterialTheme.colorScheme.onSurfaceVariant,
          maxLines = 2,
          overflow = TextOverflow.StartEllipsis,
          modifier = Modifier.padding(bottom = 8.dp),
        )
        // each folder its own list: scrolled to its top, its first row with the focus
        key(dir) {
          Entries(platform, what, dir, onOpen = { dir = it }, onFile = ::done)
        }
      }
    },
    confirmButton = {
      val here = dir
      when (what) {
        is Browse.Folder -> TextButton(onClick = { done(here!!) }, enabled = here != null) {
          Text(stringResource(R.string.browse_use))
        }
        is Browse.Save -> TextButton(
          onClick = {
            val f = File(here, what.name)
            if (f.exists()) replacing = f else done(f)
          },
          enabled = here?.canWrite() == true,
        ) { Text(stringResource(R.string.browse_save_here)) }
        is Browse.OpenFile -> Unit
      }
    },
    dismissButton = { TextButton(onClick = { onDone(null) }) { Text(stringResource(R.string.common_cancel)) } },
  )

  replacing?.let { f ->
    ConfirmDialog(
      title = stringResource(R.string.browse_replace_title),
      text = stringResource(R.string.browse_replace, f.name),
      confirm = stringResource(R.string.browse_replace_go),
      onConfirm = {
        replacing = null
        done(f)
      },
      onDismiss = { replacing = null },
    )
  }
}

@Composable
private fun Entries(platform: AppPlatform, what: Browse, dir: File?, onOpen: (File?) -> Unit, onFile: (File) -> Unit) {
  class Read(val listing: Listing?)
  val read by produceState<Read?>(null) {
    value = withContext(Dispatchers.IO) {
      Read(if (dir == null) Listing(Listing.places(platform), emptyList()) else Listing.of(dir, (what as? Browse.OpenFile)?.extension))
    }
  }
  val now = read ?: return
  val first = rememberFocusOnShow()
  LazyColumn(Modifier.fillMaxWidth().heightIn(max = screenHeight() * 0.5f)) {
    if (dir != null) {
      item {
        Entry(stringResource(R.string.browse_up), folder = true, Modifier.focusRequester(first)) { onOpen(dir.parentFile) }
      }
    }
    val listing = now.listing
    if (listing == null) {
      item { Note(stringResource(R.string.browse_unreadable)) }
    } else {
      items(listing.folders, key = { it.path }) { f ->
        val name = when {
          dir != null -> f.name
          f.path == "/" -> stringResource(R.string.browse_root)
          else -> f.path
        }
        Entry(name, folder = true, if (dir == null && f == listing.folders.first()) Modifier.focusRequester(first) else Modifier) {
          onOpen(f)
        }
      }
      if (what is Browse.OpenFile) {
        items(listing.files, key = { it.path }) { f -> Entry(f.name, folder = false) { onFile(f) } }
        if (dir != null && listing.folders.isEmpty() && listing.files.isEmpty()) {
          item { Note(stringResource(R.string.browse_empty)) }
        }
      }
    }
  }
}

@Composable
private fun Entry(name: String, folder: Boolean, modifier: Modifier = Modifier, onClick: () -> Unit) {
  Row(modifier.fillMaxWidth().clickable(onClick = onClick).padding(horizontal = 8.dp, vertical = 12.dp)) {
    Text(
      if (folder) "$name /" else name,
      style = MaterialTheme.typography.bodyLarge,
      fontWeight = if (folder) FontWeight.Medium else FontWeight.Normal,
      maxLines = 1,
      overflow = TextOverflow.MiddleEllipsis,
    )
  }
}

@Composable
private fun Note(text: String) = Text(
  text,
  style = MaterialTheme.typography.bodyMedium,
  color = MaterialTheme.colorScheme.onSurfaceVariant,
  modifier = Modifier.padding(horizontal = 8.dp, vertical = 12.dp),
)
