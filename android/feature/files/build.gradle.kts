plugins {
    id("st.android.compose")
}

android {
    namespace = "com.simpletouch.feature.files"
}

dependencies {
    implementation(project(":core:protocol"))
    // S3：FileTransferController 归位（共享附件引擎）
    implementation(project(":core:attachments"))
    implementation(libs.androidx.compose.runtime)
}