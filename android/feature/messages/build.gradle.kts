plugins {
    id("com.android.library")
    kotlin("android")
    kotlin("plugin.compose")
}

// 0.40.0 消息中心 UI：会话列表 + 聊天/文件 tab + 输入/附件选择。
android {
    namespace = "com.simpletouch.feature.messages"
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
    buildFeatures {
        compose = true
    }
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation(project(":core:designsystem"))
    implementation(project(":core:message"))
}