plugins {
    kotlin("jvm")
}

// 纯 Kotlin、零 Android 依赖的消息模型/文本服务（对齐 PC st_domain/messages）。
kotlin {
    jvmToolchain(17)
}

dependencies {
    implementation(project(":core:protocol"))
    testImplementation(kotlin("test"))
}

tasks.withType<Test>().configureEach {
    useJUnitPlatform()
}