package com.rfandango.haku_x.platform

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class FileKeyValueStoreTest {
  @get:Rule val dir = TemporaryFolder()
  private fun store() = FileKeyValueStore(dir.root, "x1box_prefs")

  @Test fun everyTypeBackAfterARestart() {
    store().edit {
      putString("text", "a <b> & \"c\"\nsecond line\tü €")
      putBoolean("yes", true)
      putInt("int", -3)
      putLong("long", 1L shl 40)
      putFloat("float", 0.1f)
      putStringSet("set", setOf("one", "two & three"))
      putString("gone", "x")
    }
    store().edit { remove("gone") }
    val s = store()
    assertEquals("a <b> & \"c\"\nsecond line\tü €", s.getString("text", null))
    assertEquals(true, s.getBoolean("yes", false))
    assertEquals(-3, s.getInt("int", 0))
    assertEquals(1L shl 40, s.getLong("long", 0))
    assertEquals(0.1f, s.getFloat("float", 0f))
    assertEquals(setOf("one", "two & three"), s.getStringSet("set", null))
    assertFalse(s.contains("gone"))
    // as Android's: a value of another type is an error, not a default
    assertThrows(ClassCastException::class.java) { s.getInt("long", 0) }
    assertEquals(listOf("x1box_prefs.xml"), dir.root.list()!!.toList())
  }

  @Test fun androidsOwnFile() {
    File(dir.root, "x1box_prefs.xml").writeText(
      """
        <?xml version='1.0' encoding='utf-8' standalone='yes' ?>
        <map>
            <string name="gamesFolders">/a&#10;/b &amp; c</string>
            <boolean name="setup_complete" value="true" />
            <int name="render_scale" value="2" />
            <string name="empty"></string>
        </map>
      """.trimIndent(),
    )
    val s = store()
    assertEquals("/a\n/b & c", s.getString("gamesFolders", null))
    assertEquals(true, s.getBoolean("setup_complete", false))
    assertEquals(2, s.getInt("render_scale", 1))
    assertEquals("", s.getString("empty", null))
  }

  @Test fun damagedFileIsSetAside() {
    File(dir.root, "x1box_prefs.xml").writeText("<map><int name=")
    store().edit { putInt("a", 1) }
    assertEquals(1, store().getInt("a", 0))
    assertTrue(File(dir.root, "x1box_prefs.xml.damaged").isFile)
  }
}
