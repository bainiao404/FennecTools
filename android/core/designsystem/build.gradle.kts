plugins {
    id("com.android.library")
    kotlin("android")
    kotlin("plugin.compose")
}

// 0.32.0 UI 改版：设计令牌唯一来源 + MIUI 壳层组件（docs/ui-miui-plan.md §4）
// 依赖方向严格单向：feature/app → core:designsystem，本模块不得反向依赖任何 feature/app。
android {
    namespace = "com.simpletouch.designsystem"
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
    implementation("androidx.compose.foundation:foundation")
    implementation("androidx.compose.ui:ui")

    // 0.32.0 P6：主题模式纯逻辑（fromKey/resolveDark）JVM 单测
    testImplementation("junit:junit:4.13.2")
}