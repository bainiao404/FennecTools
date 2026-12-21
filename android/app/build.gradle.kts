import java.util.Properties

plugins {
    id("fennec.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
}

// Single source of truth shared with the PC build (repository-root VERSION).
val fennecVersion: String = rootProject.file("../VERSION").readText().trim()
val fennecVersionCode: Int = run {
    val parts = fennecVersion.split(".").map { it.toIntOrNull() ?: -1 }
    require(parts.size == 3 && parts.all { it >= 0 }) { "Invalid VERSION: $fennecVersion" }
    parts[0] * 10_000 + parts[1] * 100 + parts[2]
}

// M4 发布签名：keystore/keystore.properties 本地生成（不入库，见 .gitignore）。
// S0：release 只允许用正式签名，缺失时在请求 release 任务阶段直接失败（不再静默回退 debug）。
val keystoreProps = Properties().apply {
    val f = rootProject.file("keystore/keystore.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}
gradle.taskGraph.whenReady {
    val releaseRequested = allTasks.any {
        it.name == "assembleRelease" || it.name == "bundleRelease"
    }
    if (releaseRequested && keystoreProps.isEmpty()) {
        throw GradleException(
            "缺少 android/keystore/keystore.properties，拒绝产出 debug 签名的 release 包",
        )
    }
}

android {
    namespace = "com.fennectools.app"

    defaultConfig {
        applicationId = "com.fennectools.app"
        targetSdk = 35
        versionCode = fennecVersionCode
        versionName = fennecVersion
    }

    signingConfigs {
        if (keystoreProps.isNotEmpty()) {
            create("release") {
                storeFile = rootProject.file(keystoreProps.getProperty("storeFile"))
                storePassword = keystoreProps.getProperty("storePassword")
                keyAlias = keystoreProps.getProperty("keyAlias")
                keyPassword = keystoreProps.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            // M4 发布检查清单：release 包启用 R8 混淆+资源收缩，keep 协议模块（proguard-rules.pro）
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro",
            )
            if (keystoreProps.isNotEmpty()) {
                signingConfig = signingConfigs.getByName("release")
            }
        }
    }

    buildFeatures {
        compose = true
        // P0-6：自动化入口 auto_* 只在 debug 包生效（BuildConfig.DEBUG 门控）
        buildConfig = true
    }
}

// Stable artifact name for releases and E2E scripts.
android {
    applicationVariants.all {
        outputs.all {
            (this as com.android.build.gradle.internal.api.BaseVariantOutputImpl)
                .outputFileName = "FennecTools-$fennecVersion.apk"
        }
    }
}

dependencies {
    implementation(libs.androidx.activity.compose)
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.documentfile)
    implementation(libs.androidx.room.runtime)
    implementation(libs.androidx.room.ktx)

    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))
    implementation(project(":core:net"))
    implementation(project(":core:bluetooth"))
    // 0.40.0 消息中心：模型/文本服务、Room 存储、附件引擎
    implementation(project(":core:message"))
    implementation(project(":core:storage"))
    implementation(project(":core:attachments"))
    // 0.41.0 文件夹自动同步：计划器 + Android 编排
    implementation(project(":core:sync"))
    // 0.51.0 领域层下沉：控制器/模型/存储不再寄居 UI feature
    implementation(project(":core:workspace"))
    implementation(project(":core:clipboard"))
    implementation(project(":core:chat"))
    implementation(project(":core:audio"))
    // 0.32.0 UI 改版：设计令牌 + MIUI 壳层组件（feature/app → core 单向依赖）
    implementation(project(":core:designsystem"))
    implementation(project(":feature:touchpad"))
    implementation(project(":feature:keyboard"))
    implementation(project(":feature:messages"))
    implementation(project(":feature:sync"))
    implementation(project(":feature:workspace"))
    implementation(project(":feature:audio"))
    implementation(project(":feature:clipboard"))

    // App instrumentation tests cover app-owned stores/players; core-domain tests now
// live in the owning core modules. Keep the core modules on the androidTest
// classpath because implementation deps are not guaranteed to be exposed there.
    androidTestImplementation(project(":core:workspace"))
    androidTestImplementation(project(":core:clipboard"))
    androidTestImplementation(project(":core:chat"))
    androidTestImplementation(project(":core:audio"))
    androidTestImplementation(project(":core:sync"))
    // S1：MultipartAssembler 纯逻辑 JVM 测试（app 首个 test 源集）
    testImplementation(libs.junit)
    androidTestImplementation(libs.junit)
    androidTestImplementation(libs.androidx.test.runner)
    androidTestImplementation(libs.androidx.test.ext.junit)
    // 0.40.0 ChatController 测试：内存 Room（room-testing 传递 room-runtime）
    androidTestImplementation(libs.androidx.room.testing)
    // S4：连接页区块 Compose 状态矩阵（Hero/QuickEntries/RunLog）
    androidTestImplementation(platform(libs.androidx.compose.bom))
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}