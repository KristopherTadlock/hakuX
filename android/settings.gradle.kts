pluginManagement {
  repositories {
    google()
    mavenCentral()
    gradlePluginPortal()
  }
}
dependencyResolutionManagement {
  repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
  repositories {
    google()
    mavenCentral()
  }
}
rootProject.name = "hakuX"
// -Phakux.linux=true: the Linux app's build, on a machine with no Android SDK.
if (providers.gradleProperty("hakux.linux").orNull != "true") include(":app")
// The screens, view models and data the Android app and the Linux one share.
include(":shared")
// Its window, input and release on Linux.
include(":linuxApp")
