plugins {
    id("fennec.android.compose")
}

// Folder auto-sync: pure planner (three-way merge/conflicts) plus the Android
// orchestration (SAF tree / Room / protocol). The Compose page stays in
// :feature:sync.
android {
    namespace = "com.fennectools.core.sync"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))
    implementation(project(":core:storage"))
    implementation(libs.androidx.room.runtime)
    implementation(libs.androidx.documentfile)
    implementation(libs.androidx.compose.runtime)

    testImplementation(kotlin("test"))

    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    androidTestImplementation(libs.androidx.room.testing)
}