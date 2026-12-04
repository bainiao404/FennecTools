plugins {
    id("st.android.compose")
}

android {
    namespace = "com.simpletouch.feature.files"
}

dependencies {
    implementation(project(":core:designsystem"))
    implementation(project(":core:protocol"))
    // S3：FileTransferController 归位（共享附件引擎）
    implementation(project(":core:attachments"))

    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.foundation)
    implementation(libs.androidx.compose.ui)
    // 选文件 launcher（OpenDocument）需要 activity-compose：:feature 系模块首个引入
    implementation(libs.androidx.activity.compose)
}