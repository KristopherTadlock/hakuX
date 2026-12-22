import com.android.build.gradle.LibraryExtension
import javax.xml.parsers.DocumentBuilderFactory
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
import org.w3c.dom.Element

// The app's data, view models and screens, for Android (:app) and Linux.
// jvmCommonMain has nearly all of it (both targets are JVM bytecode, so files,
// channels and org.json are common); androidMain and jvmMain are the thin
// layers under it (docs/linux/design/03-shared-app.md).
plugins {
  id("org.jetbrains.kotlin.multiplatform")
  id("com.android.library") apply false
  id("org.jetbrains.kotlin.plugin.compose")
  id("org.jetbrains.compose")
}

// -Phakux.linux=true (settings.gradle.kts): the JVM target alone, no Android SDK asked for.
val withAndroid = providers.gradleProperty("hakux.linux").orNull != "true"
if (withAndroid) apply(plugin = "com.android.library")

/**
 * The app's texts as Kotlin: R.string and R.plurals (indices, for the shared code), Android's table from
 * them to its resource ids, and Linux's texts themselves. Android's strings.xml is the source of both;
 * linux has the texts that read differently there, and those only it has.
 */
abstract class GenerateStrings : DefaultTask() {
  @get:InputFile @get:PathSensitive(PathSensitivity.NONE)
  abstract val android: RegularFileProperty
  @get:InputFile @get:PathSensitive(PathSensitivity.NONE)
  abstract val linux: RegularFileProperty
  @get:OutputDirectory
  abstract val commonDir: DirectoryProperty
  @get:OutputDirectory
  abstract val androidDir: DirectoryProperty
  @get:OutputDirectory
  abstract val jvmDir: DirectoryProperty

  private class Texts(val strings: Map<String, String>, val plurals: Map<String, Pair<String, String>>)

  private fun read(file: File): Texts {
    val root = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(file).documentElement
    val strings = LinkedHashMap<String, String>()
    val plurals = LinkedHashMap<String, Pair<String, String>>()
    val nodes = root.childNodes
    for (i in 0 until nodes.length) {
      val e = nodes.item(i) as? Element ?: continue
      val name = e.getAttribute("name")
      when (e.tagName) {
        "string" -> strings[name] = unescape(e.textContent)
        "plurals" -> {
          val items = e.getElementsByTagName("item")
          val byQuantity = (0 until items.length).map { items.item(it) as Element }
            .associate { it.getAttribute("quantity") to unescape(it.textContent) }
          require(byQuantity.keys.all { it == "one" || it == "other" }) { "$name: quantities other than one and other" }
          val other = requireNotNull(byQuantity["other"]) { "$name: no other" }
          plurals[name] = (byQuantity["one"] ?: other) to other
        }
        else -> error("${file.name}: <${e.tagName}> isn't handled")
      }
    }
    return Texts(strings, plurals)
  }

  /** A resource's text as Android reads it: white space collapsed, then the backslash escapes. */
  private fun unescape(raw: String): String {
    val s = raw.trim().replace(Regex("\\s+"), " ")
    val out = StringBuilder()
    var i = 0
    while (i < s.length) {
      val c = s[i++]
      if (c == '"') error("a bare quote isn't handled: $s")
      if (c != '\\') {
        out.append(c)
        continue
      }
      when (val x = s[i++]) {
        'n' -> out.append('\n')
        't' -> out.append('\t')
        'u' -> {
          out.append(s.substring(i, i + 4).toInt(16).toChar())
          i += 4
        }
        '\'', '"', '\\', '@', '?' -> out.append(x)
        else -> error("\\$x isn't handled: $s")
      }
    }
    return out.toString()
  }

  private fun literal(s: String) = buildString {
    append('"')
    for (c in s) when {
      c == '\\' || c == '"' || c == '$' -> append('\\').append(c)
      c == '\n' -> append("\\n")
      c.code !in 0x20..0x7E -> append("\\u%04x".format(c.code))
      else -> append(c)
    }
    append('"')
  }

  @TaskAction
  fun generate() {
    val a = read(android.get().asFile)
    val l = read(linux.get().asFile)
    // Android's own words for these, in the device's language
    val system = mapOf("common_ok" to "android.R.string.ok", "common_cancel" to "android.R.string.cancel")
    val strings = (a.strings.keys + l.strings.keys).toList()
    val plurals = (a.plurals.keys + l.plurals.keys).toList()
    val head = "// Made from strings.xml by shared/build.gradle.kts.\npackage $PACKAGE\n\n"

    fun write(dir: DirectoryProperty, name: String, text: String) {
      val folder = File(dir.get().asFile, PACKAGE.replace('.', '/'))
      dir.get().asFile.deleteRecursively()
      folder.mkdirs()
      File(folder, name).writeText(head + text)
    }
    write(commonDir, "R.kt", buildString {
      append("/** The app's texts, named as Android's resources are. */\nobject R {\n  object string {\n")
      strings.forEachIndexed { i, n -> append("    const val $n = $i\n") }
      append("  }\n  object plurals {\n")
      plurals.forEachIndexed { i, n -> append("    const val $n = $i\n") }
      append("  }\n}\n")
    })
    write(androidDir, "TextIds.kt", buildString {
      append("import com.rfandango.haku_x.shared.R as A\n\n")
      append("/** Android's resource of each text (0: Linux's alone). */\ninternal object TextIds {\n  val strings = intArrayOf(\n")
      for (n in strings) append("    ${system[n] ?: if (n in a.strings) "A.string.$n" else "0"},\n")
      append("  )\n  val plurals = intArrayOf(\n")
      for (n in plurals) append("    ${if (n in a.plurals) "A.plurals.$n" else "0"},\n")
      append("  )\n}\n")
    })
    write(jvmDir, "Texts.kt", buildString {
      append("/** The texts themselves, on Linux. */\ninternal object Texts {\n  val strings = arrayOf(\n")
      for (n in strings) append("    ${literal(l.strings[n] ?: a.strings.getValue(n))},\n")
      append("  )\n  /** One, then other. */\n  val plurals = arrayOf(\n")
      for (n in plurals) {
        val (one, other) = l.plurals[n] ?: a.plurals.getValue(n)
        append("    ${literal(one)} to ${literal(other)},\n")
      }
      append("  )\n}\n")
    })
  }

  private companion object {
    const val PACKAGE = "com.rfandango.haku_x.res"
  }
}

val generateStrings = tasks.register<GenerateStrings>("generateStrings") {
  android.set(layout.projectDirectory.file("src/androidMain/res/values/strings.xml"))
  linux.set(layout.projectDirectory.file("src/jvmMain/strings/strings.xml"))
  commonDir.set(layout.buildDirectory.dir("generated/strings/common"))
  androidDir.set(layout.buildDirectory.dir("generated/strings/android"))
  jvmDir.set(layout.buildDirectory.dir("generated/strings/jvm"))
}

kotlin {
  if (withAndroid) androidTarget { compilerOptions { jvmTarget.set(JvmTarget.JVM_21) } }
  jvm { compilerOptions { jvmTarget.set(JvmTarget.JVM_21) } }
  compilerOptions { freeCompilerArgs.add("-Xexpect-actual-classes") }

  // The edges below replace the default hierarchy, which the other source sets still want.
  applyDefaultHierarchyTemplate()

  sourceSets {
    commonMain { kotlin.srcDir(generateStrings.flatMap { it.commonDir }) }

    val jvmCommonMain by creating {
      dependsOn(commonMain.get())
      dependencies {
        api(compose.runtime)
        api(compose.ui)
        api(compose.foundation)
        api(compose.material3)
        api("org.jetbrains.compose.material:material-icons-core:1.7.3")
        api("org.jetbrains.androidx.navigation:navigation-compose:2.9.0-beta03")
        api("org.jetbrains.androidx.lifecycle:lifecycle-viewmodel-compose:2.9.1")
        api("org.jetbrains.androidx.lifecycle:lifecycle-runtime-compose:2.9.1")
        // Android has its own; the JVM target adds the library (below)
        compileOnly("org.json:json:20240303")
      }
    }
    if (withAndroid) getByName("androidMain") {
      dependsOn(jvmCommonMain)
      kotlin.srcDir(generateStrings.flatMap { it.androidDir })
      dependencies {
        implementation("androidx.core:core-ktx:1.15.0")
        implementation("androidx.documentfile:documentfile:1.0.1")
        implementation("androidx.activity:activity-compose:1.10.1")
      }
    }
    jvmMain {
      dependsOn(jvmCommonMain)
      kotlin.srcDir(generateStrings.flatMap { it.jvmDir })
      dependencies {
        implementation("org.json:json:20240303")
      }
    }
    jvmTest.dependencies {
      implementation("junit:junit:4.13.2")
      implementation("org.json:json:20240303")
      implementation(compose.desktop.currentOs)
      @OptIn(org.jetbrains.compose.ExperimentalComposeLibrary::class)
      implementation(compose.desktop.uiTestJUnit4)
      // Dispatchers.Main in a test; the Linux shell brings its own
      implementation("org.jetbrains.kotlinx:kotlinx-coroutines-swing:1.10.2")
    }
  }
}

if (withAndroid) extensions.configure<LibraryExtension> {
  namespace = "com.rfandango.haku_x.shared"
  compileSdk = 36
  buildToolsVersion = "36.1.0"
  defaultConfig { minSdk = 28 }
  compileOptions {
    sourceCompatibility = JavaVersion.VERSION_21
    targetCompatibility = JavaVersion.VERSION_21
  }
}
