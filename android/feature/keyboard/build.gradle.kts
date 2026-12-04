plugins {
    id("st.android.compose")
}

android {
    namespace = "com.simpletouch.feature.keyboard"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:designsystem"))

    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.foundation)
    implementation(libs.androidx.compose.ui)
}