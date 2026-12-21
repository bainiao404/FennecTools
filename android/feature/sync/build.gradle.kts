plugins {
    id("fennec.android.compose")
}

// 0.41.0 文件夹自动同步 UI：profile 列表 + 添加流程 + 进度/冲突。
android {
    namespace = "com.fennectools.feature.sync"
}

dependencies {
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.activity.compose)
    implementation(project(":core:designsystem"))
    implementation(project(":core:sync"))

    // 0.41.0 同步页 UI 测试（删除保护确认/阈值 chips）
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}