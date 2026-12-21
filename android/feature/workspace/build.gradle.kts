plugins {
    id("fennec.android.compose")
}

android {
    namespace = "com.fennectools.feature.workspace"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:workspace"))
    implementation(project(":core:designsystem"))

    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.ui.text)
    // SchemeLibrary 状态机（0.18.0）：mutableStateOf 需要 runtime（SchemeLibraryTest JVM 可跑）
    implementation(libs.androidx.compose.runtime)

    // 音效弹层 SAF 导入 launcher（OpenDocument）需要 activity-compose（0.15.0；files 模块先例）
    implementation(libs.androidx.activity.compose)

    // 纯 JVM 单测：模型钳制/出厂方案/孤儿过滤（无 Android 依赖）
    testImplementation(libs.junit)

    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    // 0.34.0 浅色画布回归：注入真实触摸板面（仅测试依赖，生产模块仍不依赖 feature-touchpad）
    androidTestImplementation(project(":feature:touchpad"))
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}