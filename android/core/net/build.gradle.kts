plugins {
    id("com.android.library")
    kotlin("android")
}

// 0.37.0 局域网 TCP 客户端（PC = Server / Android = Client）：
// 认证前导 + 帧流；后续 LAN 发现（P4）也在本模块。
android {
    namespace = "com.simpletouch.net"
    compileSdk = 35

    defaultConfig {
        minSdk = 28
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))

    // 认证向量/loopback JVM 单测
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.json:json:20240303")

    // 0.37.0 P2 跨端 E2E：真机 LanClient ↔ PC lan_probe（adb reverse）
    androidTestImplementation("junit:junit:4.13.2")
    androidTestImplementation("androidx.test:runner:1.6.2")
    androidTestImplementation("androidx.test.ext:junit:1.2.1")
}
