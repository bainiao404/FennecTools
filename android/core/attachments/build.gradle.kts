plugins {
    id("fennec.android.library")
}

// 0.40.0 消息中心：通用附件引擎（MSG_FILE_*；聊天附件 + 共享文件夹下载共用）。
android {
    namespace = "com.fennectools.core.attachments"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:message"))
    implementation(libs.androidx.annotation)

    // P0-7 回归：断线后再发送 / 取消接收清理（真机 MediaStore 行为）
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
}