plugins {
    id("fennec.android.compose")
}

// 0.32.0 UI 改版：设计令牌唯一来源 + MIUI 壳层组件（开发期设计文档 _dev/docs/ui-miui-plan.md，未入库）
// 依赖方向严格单向：feature/app → core:designsystem，本模块不得反向依赖任何 feature/app。
android {
    namespace = "com.fennectools.core.designsystem"
}

dependencies {
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.foundation)
    implementation(libs.androidx.compose.ui)

    // 0.32.0 P6：主题模式纯逻辑（fromKey/resolveDark）JVM 单测
    testImplementation(libs.junit)
}