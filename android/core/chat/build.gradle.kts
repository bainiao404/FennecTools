plugins {
    id("fennec.android.compose")
}

// Message-center application layer: ChatController (Room + attachments) and the
// legacy file-transfer adapter. The Compose UI stays in :feature:messages.
android {
    namespace = "com.fennectools.core.chat"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:message"))
    implementation(project(":core:storage"))
    implementation(project(":core:attachments"))
    implementation(libs.androidx.annotation)
    implementation(libs.androidx.compose.runtime)

    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    androidTestImplementation(libs.androidx.room.testing)
}