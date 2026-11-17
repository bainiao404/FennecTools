pluginManagement {
    repositories {
        google {
            content {
                includeGroupByRegex("com\\.android.*")
                includeGroupByRegex("com\\.google.*")
                includeGroupByRegex("androidx.*")
            }
        }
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

rootProject.name = "SimpleTouch"

// M3 加入 feature-keyboard（IME + 文本直注）；0.8.0 加入 feature-files（文件互传 UI）
include(":app", ":core:protocol", ":core:bluetooth", ":feature:touchpad", ":feature:hotkeys", ":feature:keyboard", ":feature:files")
