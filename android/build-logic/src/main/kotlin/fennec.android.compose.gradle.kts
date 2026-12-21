import com.android.build.gradle.LibraryExtension
import org.gradle.api.artifacts.VersionCatalogsExtension

// S0：Compose library（在 fennec.android.library 基础上启用 Compose + BOM）。
plugins {
    id("fennec.android.library")
    id("org.jetbrains.kotlin.plugin.compose")
}

extensions.configure<LibraryExtension> {
    buildFeatures {
        compose = true
    }
}

val catalog = extensions.getByType<VersionCatalogsExtension>().named("libs")
val composeBom = catalog.findLibrary("androidx-compose-bom").get()

dependencies {
    add("implementation", platform(composeBom))
    // 仪器测试不继承 implementation 的 BOM（AGP 配置边界），显式约束。
    add("androidTestImplementation", platform(composeBom))
}