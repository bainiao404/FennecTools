plugins {
    id("fennec.android.library")
}

android {
    namespace = "com.fennectools.core.bluetooth"
}

dependencies {
    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))
    implementation(libs.kotlinx.coroutines.core)
}