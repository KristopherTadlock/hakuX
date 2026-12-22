package com.rfandango.haku_x.platform

/**
 * SharedPreferences' file format, so a store copied from Android reads here and the other way round.
 * From Joey64 (GPL-3.0-or-later), JvmActuals.kt.
 */
internal object SharedPrefsXml {
  fun write(map: Map<String, Any?>): String {
    val sb = StringBuilder("<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n")
    for ((k, v) in map) {
      val name = escape(k)
      when (v) {
        is String -> sb.append("    <string name=\"$name\">${escape(v)}</string>\n")
        is Boolean -> sb.append("    <boolean name=\"$name\" value=\"$v\" />\n")
        is Int -> sb.append("    <int name=\"$name\" value=\"$v\" />\n")
        is Long -> sb.append("    <long name=\"$name\" value=\"$v\" />\n")
        is Float -> sb.append("    <float name=\"$name\" value=\"$v\" />\n")
        is Set<*> -> {
          sb.append("    <set name=\"$name\">\n")
          for (e in v) sb.append("        <string>${escape(e.toString())}</string>\n")
          sb.append("    </set>\n")
        }
        else -> throw IllegalArgumentException("$k: unsupported type")
      }
    }
    return sb.append("</map>\n").toString()
  }

  /** Strict: throws on anything but that format. */
  fun parse(text: String): Map<String, Any> {
    val out = LinkedHashMap<String, Any>()
    var i = 0
    fun skipSpace() { while (i < text.length && text[i].isWhitespace()) i++ }
    /** The tag at i ("string name=..."), i after it. */
    fun tag(): String {
      skipSpace()
      require(i < text.length && text[i] == '<') { "a tag expected at $i" }
      val end = text.indexOf('>', i)
      require(end > i) { "a tag open at $i" }
      return text.substring(i + 1, end).also { i = end + 1 }
    }
    /** The text up to </string>, i after it. */
    fun string(): String {
      val end = text.indexOf("</string>", i)
      require(end >= 0) { "a string open at $i" }
      return unescape(text.substring(i, end)).also { i = end + "</string>".length }
    }
    var t = tag()
    if (t.startsWith("?xml")) t = tag()
    require(t == "map" || t == "map /") { "<map> expected" }
    if (t == "map /") return out
    while (true) {
      t = tag()
      if (t == "/map") return out
      val name = requireNotNull(attribute(t, "name")) { "<$t> has no name" }
      val value = attribute(t, "value")
      when (t.substringBefore(' ')) {
        "null" -> Unit
        "string" -> out[name] = if (t.endsWith("/")) "" else string()
        "boolean" -> out[name] = requireNotNull(value?.toBooleanStrictOrNull()) { name }
        "int" -> out[name] = requireNotNull(value?.toIntOrNull()) { name }
        "long" -> out[name] = requireNotNull(value?.toLongOrNull()) { name }
        "float" -> out[name] = requireNotNull(value?.toFloatOrNull()) { name }
        "set" -> {
          val set = LinkedHashSet<String>()
          while (!t.endsWith("/")) {
            val e = tag()
            if (e == "/set") break
            set += when (e) {
              "string" -> string()
              "string /" -> ""
              else -> throw IllegalArgumentException("<$e> in a set")
            }
          }
          out[name] = set
        }
        else -> throw IllegalArgumentException("unknown <$t>")
      }
    }
  }

  private fun attribute(tag: String, name: String): String? =
    Regex("""\s$name="([^"]*)"""").find(tag)?.let { unescape(it.groupValues[1]) }

  private fun escape(s: String) = buildString {
    for (c in s) when (c) {
      '&' -> append("&amp;")
      '<' -> append("&lt;")
      '>' -> append("&gt;")
      '"' -> append("&quot;")
      '\'' -> append("&apos;")
      else -> if (c < ' ') append("&#${c.code};") else append(c)
    }
  }

  private fun unescape(s: String): String {
    if ('&' !in s) return s
    return Regex("&([^;]*);").replace(s) { m ->
      when (val e = m.groupValues[1]) {
        "amp" -> "&"
        "lt" -> "<"
        "gt" -> ">"
        "quot" -> "\""
        "apos" -> "'"
        else -> {
          require(e.startsWith("#")) { "unknown entity &$e;" }
          String(Character.toChars(if (e.startsWith("#x")) e.drop(2).toInt(16) else e.drop(1).toInt()))
        }
      }
    }
  }
}
