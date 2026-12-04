plugins {
    alias(libs.plugins.android.application) apply false
    alias(libs.plugins.android.library) apply false
    alias(libs.plugins.kotlin.android) apply false
    alias(libs.plugins.kotlin.jvm) apply false
    alias(libs.plugins.kotlin.compose) apply false
    // 0.40.0 消息中心：Room + KSP（版本与 Kotlin 2.0.21 对齐）
    alias(libs.plugins.ksp) apply false
    // S0：detekt 静态检查（baseline 冻结存量，只拦新增）
    alias(libs.plugins.detekt)
}

detekt {
    buildUponDefaultConfig = false
    parallel = true
    config.setFrom(files("config/detekt/detekt.yml"))
    baseline = file("config/detekt/baseline.xml")
    source.setFrom(
        fileTree("app/src") { include("**/*.kt") },
        fileTree("core") { include("**/*.kt") },
        fileTree("feature") { include("**/*.kt") },
        fileTree("build-logic/src") { include("**/*.kt") },
    )
}

// S0：编译工具链固定 JDK 17。Gradle 守护进程本身的 JDK 由
// gradle/gradle-daemon-jvm.properties 约束（updateDaemonJvm 生成）。
subprojects {
    plugins.withId("org.jetbrains.kotlin.android") {
        extensions.configure<org.jetbrains.kotlin.gradle.dsl.KotlinAndroidProjectExtension> {
            jvmToolchain(17)
        }
    }
    plugins.withId("org.jetbrains.kotlin.jvm") {
        extensions.configure<org.jetbrains.kotlin.gradle.dsl.KotlinJvmProjectExtension> {
            jvmToolchain(17)
        }
    }
}
