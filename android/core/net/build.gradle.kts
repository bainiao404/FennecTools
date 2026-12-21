plugins {
    id("fennec.android.library")
}

// 0.37.0 局域网 TCP 客户端（PC = Server / Android = Client）：
// 认证前导 + 帧流；后续 LAN 发现（P4）也在本模块。
android {
    namespace = "com.fennectools.core.net"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))

    // 认证向量/loopback JVM 单测
    testImplementation(libs.junit)
    testImplementation(libs.org.json)

    // 0.37.0 P2 跨端 E2E：真机 LanClient ↔ PC lan_probe（adb reverse）
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
}