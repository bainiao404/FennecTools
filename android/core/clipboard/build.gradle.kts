plugins {
    id("fennec.android.compose")
}

// Clipboard v3 domain: local capture, dual-table sync/store, paste frames and
// thumbnail decoding. The Compose screen stays in :feature:clipboard.
android {
    namespace = "com.fennectools.core.clipboard"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(libs.androidx.compose.runtime)
    implementation(libs.androidx.compose.ui)
    implementation(libs.kotlinx.coroutines.core)

    testImplementation(libs.junit)
    testImplementation(libs.org.json)

    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
}