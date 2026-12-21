plugins {
    id("fennec.jvm.library")
}

// 纯 Kotlin、零 Android 依赖（方案文档 §5）：与未来 KMP 复用及 PC 端语义保持一致
dependencies {
    testImplementation(kotlin("test"))
    // 仅测试用：解析 docs/protocol/test-vectors.json（双端同源向量）
    testImplementation(libs.org.json)
}