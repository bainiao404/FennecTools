plugins {
    id("fennec.android.compose")
}

// Canvas/widget domain: model, ports, serde, geometry, protocol controllers and
// PNG caches. No Compose Material/design-system dependency: the UI lives in
// :feature:workspace.
android {
    namespace = "com.fennectools.core.workspace"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(libs.androidx.annotation)
    implementation(libs.androidx.compose.runtime)
    implementation(libs.androidx.compose.ui)

    testImplementation(libs.junit)

    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
}