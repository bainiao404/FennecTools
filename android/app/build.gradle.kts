import java.util.Properties

plugins {
    id("com.android.application")
    kotlin("android")
    kotlin("plugin.compose")
}

// M4 发布签名：keystore/keystore.properties 本地生成（不入库，见 .gitignore）；
// 缺失时回退 debug 签名，保证无 keystore 环境仍可构建 release 包（仅限开发验证）
val keystoreProps = Properties().apply {
    val f = rootProject.file("keystore/keystore.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}

android {
    namespace = "com.simpletouch.app"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.simpletouch.app"
        minSdk = 28
        targetSdk = 35
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        versionCode = 51
        versionName = "0.42.0" // 画布磁贴板：PC 编辑 Win10 式分组磁贴、TILE_* v2.2 全量同步/图标拉取/动作回执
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

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    buildFeatures {
        compose = true
    }
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.documentfile:documentfile:1.0.1")
    implementation("androidx.room:room-runtime:2.6.1")
    implementation("androidx.room:room-ktx:2.6.1")

    implementation(project(":core:protocol"))
    implementation(project(":core:transport"))
    implementation(project(":core:net"))
    implementation(project(":core:bluetooth"))
    // 0.40.0 消息中心：模型/文本服务、Room 存储、附件引擎
    implementation(project(":core:message"))
    implementation(project(":core:storage"))
    implementation(project(":core:attachments"))
    // 0.41.0 文件夹自动同步：三路合并计划器
    implementation(project(":core:sync"))
    // 0.32.0 UI 改版：设计令牌 + MIUI 壳层组件（feature/app → core 单向依赖）
    implementation(project(":core:designsystem"))
    implementation(project(":feature:touchpad"))
    implementation(project(":feature:keyboard"))
    implementation(project(":feature:files"))
    implementation(project(":feature:messages"))
    implementation(project(":feature:sync"))
    implementation(project(":feature:workspace"))
    implementation(project(":feature:audio"))
    implementation(project(":feature:clipboard"))

    // SoundEffectPlayerTest（0.15.0）：真 SoundPool 导入/删除/列表 instrumented 用例
    // （implementation 依赖不进 androidTest classpath，workspace 的 SoundItem 需显式声明；
    //   0.26.0 AudioStreamControllerTest 同理需要 feature:audio 的 AudioUiState/AudioStreamMath）
    androidTestImplementation(project(":feature:workspace"))
    androidTestImplementation(project(":feature:audio"))
    androidTestImplementation("junit:junit:4.13.2")
    androidTestImplementation("androidx.test:runner:1.6.2")
    androidTestImplementation("androidx.test.ext:junit:1.2.1")
    // 0.40.0 ChatController 测试：内存 Room（room-testing 传递 room-runtime）
    androidTestImplementation("androidx.room:room-testing:2.6.1")
}
