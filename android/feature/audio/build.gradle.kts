plugins {
    id("fennec.android.compose")
}

android {
    namespace = "com.fennectools.feature.audio"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:audio"))
    implementation(project(":core:designsystem"))

    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.foundation)
    implementation(libs.androidx.compose.ui)

    // 纯 JVM 单测：AudioStreamMath 缓冲/预滚计算 + MicStreamMath ASC/电平（无 Android 依赖）
    testImplementation(libs.junit)

    // Compose UI 测试（0.33.0：音频页麦克风区块 caps/权限/ACTIVE 统计）
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}