plugins {
    id("fennec.jvm.library")
}

// 纯 Kotlin、零 Android 依赖：链路抽象与 InputChannel 实现（RFCOMM / 局域网 TCP 共用）
dependencies {
    implementation(project(":core:protocol"))
    implementation(libs.kotlinx.coroutines.core)
    testImplementation(kotlin("test"))
}