plugins {
    id("fennec.android.compose")
}

// 0.40.0 消息中心 UI：会话列表 + 聊天/文件 tab + 输入/附件选择。
android {
    namespace = "com.fennectools.feature.messages"
}

dependencies {
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.activity.compose)
    implementation(project(":core:designsystem"))
    implementation(project(":core:protocol"))
    implementation(project(":core:message"))
    // 0.51.0：ChatController 归位到 core-chat（Room 仓库 + 附件引擎）
    implementation(project(":core:chat"))
    implementation(project(":core:storage"))
    implementation(project(":core:attachments"))
    implementation(libs.androidx.annotation)

    // 0.46.0 时间线纯函数单测（日期/分组/未读分隔，无 Android 依赖）
    testImplementation(libs.junit)

    // 0.46.0 消息页 Compose UI 回归（会话/未读分隔/文件 Tab/空态）
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}