// Top-level build file.
plugins {
  id("com.android.application") version "8.13.2" apply false
  id("com.android.library") version "8.13.2" apply false
  id("org.jetbrains.kotlin.android") version "2.2.21" apply false
  id("org.jetbrains.kotlin.multiplatform") version "2.2.21" apply false
  id("org.jetbrains.kotlin.jvm") version "2.2.21" apply false
  id("org.jetbrains.kotlin.plugin.compose") version "2.2.21" apply false
  // 1.8.2 is Jetpack Compose 1.8.2 and Material 3 1.3.2 on Android, what the
  // app's BOM (2025.06.00) has: sharing the screens moves no version there.
  id("org.jetbrains.compose") version "1.8.2" apply false
}
