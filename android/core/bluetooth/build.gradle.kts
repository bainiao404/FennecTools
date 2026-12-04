plugins {
    id("st.android.library")
}

android {
    namespace = "com.simpletouch.bluetooth"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))
    implementation(libs.kotlinx.coroutines.core)
}