plugins {
    kotlin("jvm")
}

// 0.41.0 文件夹自动同步：纯 Kotlin 计划器（三路合并、冲突裁决、删除传播），
// 零 Android 依赖；SAF/Room/协议编排分别放在 :core:storage 与 :app。
kotlin {
    jvmToolchain(17)
}

dependencies {
    testImplementation(kotlin("test"))
}

tasks.withType<Test>().configureEach {
    useJUnitPlatform()
}
