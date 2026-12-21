plugins {
    id("fennec.android.compose")
}

android {
    namespace = "com.fennectools.feature.clipboard"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:clipboard"))
    implementation(project(":core:designsystem"))

    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.foundation)
    implementation(libs.androidx.compose.ui)

    // 纯 JVM 单测：ClipboardHistoryOps（插入去重/裁剪，无 Android 依赖）
    testImplementation(libs.junit)
    testImplementation(libs.org.json)

    // Compose UI 测试（0.30.0：列表渲染/点击回调/空态/caps 灰显/清空确认）
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}