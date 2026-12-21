plugins {
    id("fennec.android.library")
    id("com.google.devtools.ksp")
}

// 0.40.0 消息中心：Room 持久化（schema v1；独立于 :app，便于后续 feature 复用）。
android {
    namespace = "com.fennectools.core.storage"
}

ksp {
    arg("room.schemaLocation", "$projectDir/schemas")
    arg("room.incremental", "true")
}

dependencies {
    implementation(project(":core:message"))
    implementation(libs.androidx.room.runtime)
    implementation(libs.androidx.room.ktx)
    ksp(libs.androidx.room.compiler)

    androidTestImplementation(libs.androidx.test.ext.junit)
    androidTestImplementation(libs.androidx.test.core)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.room.testing)
}