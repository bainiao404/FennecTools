plugins {
    kotlin("jvm")
}

// 纯 Kotlin、零 Android 依赖：链路抽象与 InputChannel 实现（RFCOMM / 局域网 TCP 共用）
kotlin {
    jvmToolchain(17)
}

dependencies {
    implementation(project(":core:protocol"))
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-core:1.9.0")
    testImplementation(kotlin("test"))
}

tasks.withType<Test>().configureEach {
    useJUnitPlatform()
}
