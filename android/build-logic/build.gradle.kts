plugins {
    `kotlin-dsl`
}

// S0：convention plugins 的编译环境固定 JDK 17。
java {
    toolchain {
        languageVersion.set(JavaLanguageVersion.of(17))
    }
}

dependencies {
    implementation("com.android.tools.build:gradle:8.7.3")
    implementation("org.jetbrains.kotlin:kotlin-gradle-plugin:2.0.21")
    // convention 脚本里按 id 应用 Compose 插件时需要它在 classpath 上
    implementation("org.jetbrains.kotlin:compose-compiler-gradle-plugin:2.0.21")
}