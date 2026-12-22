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
// Linux's app needs no Android SDK: -Phakux.linux=true leaves Android's out
if (providers.gradleProperty("hakux.linux").orNull != "true") include(":app")
include(":linuxApp")
