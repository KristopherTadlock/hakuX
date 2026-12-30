// hakuX for Linux: the app (Compose on Skia in an SDL2 window), its native
// parts, and the release (docs/linux/design/04-linux-shell.md). For arm64 Linux
// alone, and built on it.
//
//   :linuxApp:test
//   :linuxApp:dist      build/dist/hakux-<version>-linux-aarch64/
//   :linuxApp:tarball   the same with its class archives, as .tar.gz
//
// dist needs what native/ and fetch-deps.sh made: -Phakux.game=<its install
// folder> -Phakux.sdl3=<libSDL3.so.0> -Phakux.deps=<fetch-deps.sh's folder>.
// tarball needs /usr/lib/hakux too, empty and yours (dist/ready_classes.sh).
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
import java.util.zip.ZipFile

plugins {
  id("org.jetbrains.kotlin.jvm")
  id("org.jetbrains.kotlin.plugin.compose")
}

val composeVersion = "1.8.2"   // SceneHost.kt uses its internal scene API: change with care

dependencies {
  implementation(project(":shared"))
  implementation("org.jetbrains.compose.desktop:desktop-jvm-linux-arm64:$composeVersion")
  implementation("org.jetbrains.kotlinx:kotlinx-coroutines-core:1.10.2")
  testImplementation(kotlin("test-junit"))
}

configurations.all {
  // it would be a second Dispatchers.Main (MainThread.kt)
  exclude(group = "org.jetbrains.kotlinx", module = "kotlinx-coroutines-swing")
}

kotlin {
  compilerOptions { jvmTarget.set(JvmTarget.JVM_21) }
}

java {
  sourceCompatibility = JavaVersion.VERSION_21
  targetCompatibility = JavaVersion.VERSION_21
}

val repo = rootDir.parentFile
val javaHome: String = System.getProperty("java.home")

/** Runs a program; its output, or the build fails with it. */
fun output(vararg command: String, dir: File = repo): String {
  val p = ProcessBuilder(*command).directory(dir).redirectErrorStream(true).start()
  val out = p.inputStream.bufferedReader().readText()
  check(p.waitFor() == 0) { "${command.joinToString(" ")}:\n$out" }
  return out
}

/** The app's version, Android's too, and which Linux release of it this is: Linux fixes come between two versions. */
val versionName = Regex("""versionName = "(.+?)"""").find(rootDir.resolve("app/build.gradle.kts").readText())!!.groupValues[1] + "-2"

val nativeBuild = layout.buildDirectory.dir("native")

val buildNative by tasks.registering {
  description = "bin/hakux, libhakuxshell.so and the stand-in libraries"
  inputs.dir("src/main/c")
  outputs.dir(nativeBuild)
  doLast {
    val to = nativeBuild.get().asFile.path
    println(output("cmake", "-S", file("src/main/c").path, "-B", to, "-G", "Ninja", "-DJAVA_HOME=$javaHome"))
    println(output("cmake", "--build", to))
  }
}

val testSupervisor by tasks.registering {
  description = "bin/hakux with stand-in programs"
  dependsOn(buildNative)
  doLast {
    println(output("bash", file("src/test/sh/hakux_test.sh").path, nativeBuild.get().file("out/hakux").asFile.path))
  }
}

val modules = file("runtime-modules.txt").readLines().map { it.substringBefore('#').trim() }.filter(String::isNotEmpty)

fun jars(): List<File> = (tasks.jar.get().outputs.files + configurations.runtimeClasspath.get()).filter { it.extension == "jar" }.sorted()

val checkModules by tasks.registering {
  description = "The jars need no Java module that runtime-modules.txt hasn't"
  dependsOn(tasks.jar, configurations.runtimeClasspath)
  doLast {
    val needed = output(
      "$javaHome/bin/jdeps", "--print-module-deps", "--ignore-missing-deps", "--multi-release", "21",
      *jars().map(File::getPath).toTypedArray(),
    ).trim().lines().last().split(',')
    println("Java modules needed: $needed")
    check(modules.containsAll(needed)) { "not in runtime-modules.txt: ${needed - modules.toSet()}" }
  }
}

fun given(name: String) = file(checkNotNull(findProperty(name)) { "-P$name= is missing (see the top of this file)" })

val distName = "hakux-$versionName-linux-aarch64"
val distDir = layout.buildDirectory.dir("dist/$distName")

val dist by tasks.registering {
  description = "The release's folder"
  dependsOn(buildNative, checkModules)
  outputs.upToDateWhen { false }
  doLast {
    val top = distDir.get().asFile
    top.deleteRecursively()
    fun put(from: File, to: String, run: Boolean = false) {
      check(from.exists()) { "$from is missing" }
      val f = top.resolve(to)
      from.copyRecursively(f)
      if (run) f.setExecutable(true, false)
    }
    val out = nativeBuild.get().dir("out").asFile
    put(out.resolve("hakux"), "bin/hakux", run = true)
    put(given("hakux.game").resolve("lib/hakux-game"), "lib/hakux-game", run = true)
    put(given("hakux.sdl3").canonicalFile, "lib/libSDL3.so.0")
    put(file("dist/hakux.jvmopts"), "lib/hakux.jvmopts")
    put(out.resolve("libhakuxshell.so"), "lib/native/libhakuxshell.so")
    put(out.resolve("stubs"), "lib/native/stubs")
    for (jar in jars()) {
      if ("skiko-awt-runtime" !in jar.name) {
        put(jar, "lib/app/${jar.name}")
      } else {
        // Skia's library as a file, or it would be unpacked into the home
        ZipFile(jar).use { zip ->
          val so = "libskiko-linux-arm64.so"
          val entry = checkNotNull(zip.getEntry(so)) { "no $so in ${jar.name}" }
          zip.getInputStream(entry).use { from -> top.resolve("lib/native/$so").outputStream().use(from::copyTo) }
        }
      }
    }
    output("strip", "--strip-unneeded", *top.resolve("lib").walk().filter { ".so" in it.name }.map(File::getPath).toList().toTypedArray())

    val runtime = top.resolve("runtime")
    // the archive of Java's own classes is what each mode's is built on (hakux.c add_class_archive)
    output(
      "$javaHome/bin/jlink", "--add-modules", modules.joinToString(","), "--strip-debug", "--no-header-files",
      "--no-man-pages", "--compress=zip-6", "--generate-cds-archive", "--output", runtime.path,
    )
    // X11's side of java.desktop and its sound: never loaded, and they need libraries the image hasn't
    for (n in listOf("awt_xawt", "jawt", "splashscreen", "jsound")) runtime.resolve("lib/lib$n.so").delete()
    // for heaps of 32 GB and more
    runtime.resolve("lib/server/classes_nocoops.jsa").delete()

    val share = "share/hakux"
    val font = given("hakux.deps").resolve("roboto")
    put(font.resolve("Roboto.ttf"), "$share/fonts/ui.ttf")

    // every licence as <name>.txt in small letters: the package that installs this asks for some by name
    fun licence(from: File, name: String = from.name) =
      put(from, "$share/licenses/${name.lowercase().removeSuffix(".txt").removeSuffix(".license")}.txt")
    for (l in repo.resolve("licenses").listFiles()!! + file("licenses").listFiles()!!) licence(l)
    licence(repo.resolve("COPYING"), "gpl-3.0")
    licence(repo.resolve("LICENSE"), "hakux")
    licence(font.resolve("OFL.txt"), "roboto")
    licence(runtime.resolve("legal/java.base/LICENSE"), "gpl-2.0-classpath")

    for (m in repo.resolve("mods").listFiles()!!) if (m.isDirectory) put(m, "$share/mods/${m.name}")
    val commit = output("git", "rev-parse", "HEAD").trim()
    val source = findProperty("hakux.source") ?: "https://github.com/rfandango/hakuX"
    top.resolve("$share/VERSION").writeText("version: $versionName\ncommit: $commit\n")
    top.resolve("$share/SOURCE.txt").writeText(
      """
      hakuX for Linux $versionName is free software under the GNU GPL, version 3 or
      later (licenses/hakux.txt). Its source, with the scripts that built this release:

          $source
          commit $commit

      The commit's external/fex names FEX's; tools/native/fetch-deps.sh fetches the
      other parts at the versions used here. Java: ${System.getProperty("java.vendor.version") ?: ""} ${Runtime.version()},
      from ${System.getProperty("java.vendor.url")}
      """.trimIndent() + "\n",
    )
    println(output("python3", file("dist/check_elf.py").path, top.path))
  }
}

/** The release's time, every file's: the commit's. */
fun releaseTime() = output("git", "log", "-1", "--format=%ct").trim()

val readyClasses by tasks.registering {
  description = "The class archives in the release's folder, good for an install in /usr/lib/hakux"
  dependsOn(dist)
  doLast { println(output("bash", file("dist/ready_classes.sh").path, distDir.get().asFile.path, releaseTime(), "/usr/lib/hakux")) }
}

tasks.register("tarball") {
  description = "The release, $distName.tar.gz"
  dependsOn(readyClasses)
  doLast {
    val tar = layout.buildDirectory.file("dist/$distName.tar.gz").get().asFile
    // the same input gives the same file, but for the class archives
    output(
      "tar", "--sort=name", "--owner=0", "--group=0", "--numeric-owner", "--mtime=@${releaseTime()}",
      "-C", distDir.get().asFile.parent, "-I", "gzip -9n", "-cf", tar.path, distName,
    )
    println("$tar: ${tar.length() / 1024} KiB")
  }
}
