plugins {
    id("com.android.library")
    kotlin("android")
    kotlin("plugin.compose")
}

android {
    namespace = "com.simpletouch.feature.workspace"
    compileSdk = 35

    defaultConfig {
        minSdk = 28
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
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
    implementation(project(":core:protocol"))
    implementation(project(":core:designsystem"))

    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.ui:ui-text")
    // SchemeLibrary 状态机（0.18.0）：mutableStateOf 需要 runtime（SchemeLibraryTest JVM 可跑）
    implementation("androidx.compose.runtime:runtime")

    // 音效弹层 SAF 导入 launcher（OpenDocument）需要 activity-compose（0.15.0；files 模块先例）
    implementation("androidx.activity:activity-compose:1.9.3")

    // 纯 JVM 单测：模型钳制/出厂方案/孤儿过滤（无 Android 依赖）
    testImplementation("junit:junit:4.13.2")

    androidTestImplementation(platform("androidx.compose:compose-bom:2024.12.01"))
    androidTestImplementation("androidx.compose.ui:ui-test-junit4")
    // 0.34.0 浅色画布回归：注入真实触摸板面（仅测试依赖，生产模块仍不依赖 feature-touchpad）
    androidTestImplementation(project(":feature:touchpad"))
    androidTestImplementation("junit:junit:4.13.2")
    androidTestImplementation("androidx.test:runner:1.6.2")
    androidTestImplementation("androidx.test.ext:junit:1.2.1")
    debugImplementation("androidx.compose.ui:ui-test-manifest")
}
