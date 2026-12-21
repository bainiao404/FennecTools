plugins {
    id("fennec.android.compose")
}

// Audio mirror / microphone pipeline and pure math. Compose UI stays in
// :feature:audio; controllers expose runtime state, not Material widgets.
android {
    namespace = "com.fennectools.core.audio"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(libs.androidx.compose.runtime)

    testImplementation(libs.junit)

    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
}