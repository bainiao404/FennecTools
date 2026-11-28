plugins {
    id("com.android.library")
    kotlin("android")
}

// 0.40.0 消息中心：通用附件引擎（MSG_FILE_*；聊天附件 + 共享文件夹下载共用）。
android {
    namespace = "com.simpletouch.attachments"
    compileSdk = 35

    defaultConfig {
        minSdk = 28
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
    implementation(project(":core:message"))
    implementation("androidx.annotation:annotation:1.9.1")
}