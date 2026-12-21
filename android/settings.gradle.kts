pluginManagement {
    repositories {
        google {
            content {
                includeGroupByRegex("com\\.android.*")
                includeGroupByRegex("com\\.google.*")
                includeGroupByRegex("androidx.*")
            }
        }
        mavenCentral()
        gradlePluginPortal()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}

// S0：convention plugins（build-logic）作为组合构建引入
includeBuild("build-logic")

rootProject.name = "FennecTools"

// M3 加入 feature-keyboard（IME + 文本直注）；0.8.0 加入 feature-files（文件互传 UI）；
// 0.10.0 加入 feature-workspace（自定义工作台：触摸板+快捷键画布编辑器，方案绑定朝向）；
// 0.26.0 加入 feature-audio（音频镜像 UI：状态卡+开关，播放管线在 :app）；
// 0.30.0 加入 feature-clipboard（剪贴板同步 UI：历史列表，接收/落盘在 :app）；
// 0.32.0 加入 core-designsystem（MIUI 设计令牌 + 壳层组件，feature/app → core 单向依赖）
// 0.37.0 加入 core-transport（链路抽象 LinkConnection/LinkListener/LinkInputChannel，RFCOMM/TCP 共用）
// 0.37.0 加入 core-net（局域网 TCP 客户端/认证；P4 主动发现）
// 0.40.0 加入 core-message（消息模型/文本服务）、core-storage（Room）、core-attachments（附件引擎）
// 0.41.0 加入 core-sync（文件夹自动同步三路合并计划器）与 feature-sync（同步页 UI）
// 0.40.0 加入 feature-messages（消息中心 UI）
// 0.51.0 领域层下沉：core-workspace / core-clipboard / core-chat / core-audio；
//        feature-files 退役（FileTransferController 归 core-chat）。
include(":app", ":core:protocol", ":core:transport", ":core:net", ":core:bluetooth", ":core:designsystem", ":core:message", ":core:storage", ":core:attachments", ":core:sync", ":core:workspace", ":core:clipboard", ":core:chat", ":core:audio", ":feature:sync", ":feature:touchpad", ":feature:keyboard", ":feature:messages", ":feature:workspace", ":feature:audio", ":feature:clipboard")
