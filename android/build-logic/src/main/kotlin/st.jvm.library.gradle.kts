import org.jetbrains.kotlin.gradle.dsl.KotlinJvmProjectExtension

// S0：纯 Kotlin JVM 模块基线（JDK 17 + JUnit Platform）。
plugins {
    id("org.jetbrains.kotlin.jvm")
}

extensions.configure<KotlinJvmProjectExtension> {
    jvmToolchain(17)
}

tasks.withType<Test>().configureEach {
    useJUnitPlatform()
}