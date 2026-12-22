package com.rfandango.haku_x.run

import com.rfandango.haku_x.data.Controllers
import com.rfandango.haku_x.data.ModChoices
import com.rfandango.haku_x.data.PlayerSlot
import com.rfandango.haku_x.platform.AppPlatform
import com.rfandango.haku_x.platform.Log
import java.io.File

/**
 * What the game program's menu changed (the changes file of docs/linux/design/01-run-contract.md): the
 * cheats' switches and the players' controllers, taken into the app's own files at its next start,
 * before anything reads those. On Android the game's process writes them itself.
 */
object MenuChanges {
  private const val TAG = "hakuX-app"

  /** file: the changes, gone after; game: the file with the game key its cheats are of. */
  fun takeIn(platform: AppPlatform, file: File, game: File) {
    if (!file.isFile) return
    val cheats = LinkedHashMap<String, Boolean>()
    val players = LinkedHashMap<Int, PlayerSlot>()
    for (line in file.readText().lines()) {
      val f = line.split('\t')
      when (f[0]) {
        "cheat" -> if (f.size >= 3) cheats[f.drop(2).joinToString("\t")] = f[1] == "1"
        "player" -> player(f)?.let { (p, slot) -> players[p] = slot }
      }
    }
    val key = game.takeIf { it.isFile }?.readText()?.trim().orEmpty()
    if (cheats.isNotEmpty() && key.isNotEmpty()) {
      val choices = ModChoices(platform, key)
      for ((name, on) in cheats) if (choices.cheat(name) != on) choices.setCheat(name, on)
    }
    if (players.isNotEmpty()) {
      val config = Controllers.load(platform)
      val slots = config.slots.mapIndexed { p, s -> players[p] ?: s }
      if (slots != config.slots) Controllers.save(platform, config.copy(slots = slots))
    }
    Log.i(TAG, "the game's menu changed ${cheats.size} cheats and ${players.size} players")
    file.delete()
  }

  private fun player(f: List<String>): Pair<Int, PlayerSlot>? {
    val p = f.getOrNull(1)?.toIntOrNull()?.minus(1)?.takeIf { it in 0 until Controllers.PLAYERS } ?: return null
    return when (f.getOrNull(2)) {
      PlayerSlot.AUTO -> p to PlayerSlot()
      PlayerSlot.OFF -> p to PlayerSlot(PlayerSlot.OFF)
      PlayerSlot.DEVICE -> f.getOrNull(3)?.takeIf { it.isNotEmpty() }
        ?.let { p to PlayerSlot(PlayerSlot.DEVICE, it, f.getOrNull(4).orEmpty()) }
      else -> null
    }
  }
}
