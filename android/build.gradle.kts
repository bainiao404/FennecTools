plugins {
    id("com.android.application") version "8.7.3" apply false
    id("com.android.library") version "8.7.3" apply false
    kotlin("android") version "2.0.21" apply false
    kotlin("jvm") version "2.0.21" apply false
    kotlin("plugin.compose") version "2.0.21" apply false
    // 0.40.0 消息中心：Room + KSP（版本与 Kotlin 2.0.21 对齐）
    id("com.google.devtools.ksp") version "2.0.21-1.0.28" apply false
}
