package com.simpletouch.feature.workspace

/**
 * 画布资源标识（重构 0.18.0）：`builtin:<名>` / `file:<名>` 字符串协议的类型化封装。
 * 音效/图标/震动三通道共用同一标识语法——内置域查各自内置表（app SoundEffectPlayer/
 * VibrationPlayer 内置段、workspace BuiltinIcons），自定义域为 filesDir 对应子目录文件。
 * 纯 Kotlin 无 Android 依赖，JVM 可测。
 */
sealed interface ResourceRef {

    /** 内置资源：[id]=内置表条目名（不含前缀）。 */
    data class Builtin(val id: String) : ResourceRef

    /** 自定义资源：[name]=对应 filesDir 子目录下的文件名。 */
    data class File(val name: String) : ResourceRef

    /** 序列化为字符串标识（settings.json v4 落盘形态，值域与 v3 的 sound/icon/vibration 同构）。 */
    fun toTag(): String = when (this) {
        is Builtin -> BUILTIN_PREFIX + id
        is File -> FILE_PREFIX + name
    }

    companion object {
        const val BUILTIN_PREFIX = "builtin:"
        const val FILE_PREFIX = "file:"

        /**
         * 解析字符串标识；空/缺段/未知前缀返回 null（旧 v3 的「非法标识播放侧静默兜底」
         * 在 v4 收紧为加载侧丢弃——反正非法标识从不产生效果）。
         */
        fun parse(tag: String?): ResourceRef? {
            if (tag.isNullOrBlank()) return null
            return when {
                tag.startsWith(BUILTIN_PREFIX) ->
                    tag.removePrefix(BUILTIN_PREFIX).takeIf { it.isNotEmpty() }?.let { Builtin(it) }
                tag.startsWith(FILE_PREFIX) ->
                    tag.removePrefix(FILE_PREFIX).takeIf { it.isNotEmpty() }?.let { File(it) }
                else -> null
            }
        }
    }
}

/**
 * 触发反馈配置（重构 0.18.0）：音效与震动两通道的组件级配置值对象——
 * 替代旧 ButtonWidget.sound/soundVolume/vibration/vibrationIntensity 四个平铺字段，
 * 也替代触发路径 `(String?, Float?)` 双参回调的三层重复签名。
 *
 * - [sound]/[vibration] null=该通道静默/不震；gain null=跟随设置页全局（音量/强度）
 * - 只挂载在支持触发沿的组件上（Action 点按 + Knob/Wheel 手势，单事件一次粒度）；
 *   Joystick 按住式无触发沿，类型域天然排除（见 [CanvasWidget.feedbackOrNull]）
 * - 标识无效/文件被删时播放侧静默跳过，不影响组件与触发链路（语义不变）
 */
data class TriggerFeedback(
    val sound: ResourceRef? = null,
    val soundGain: Float? = null,
    val vibration: ResourceRef? = null,
    val vibeGain: Float? = null,
) {
    /** gain 钳制到 0..1（编辑输入与 serde 统一兜底；null=跟随全局原样保留）。 */
    fun normalized(): TriggerFeedback = copy(
        soundGain = soundGain?.coerceIn(0f, 1f),
        vibeGain = vibeGain?.coerceIn(0f, 1f),
    )

    /** 两通道均未配置（静音且不震）。 */
    val isEmpty: Boolean get() = sound == null && vibration == null
}

/**
 * 反馈资源条目（0.18.0 统一）：音效/图标/震动三弹层共用的目录条目——替代
 * SoundItem/IconItem/VibeItem 三个同构兄弟类。id 为字符串标识域（`builtin:<名>`/
 * `file:<名>`，与 app 层播放器/仓库列表键一致）；P4 随 Port 接口类型化。
 */
data class ResourceItem(
    val id: String,
    val label: String,
    val builtin: Boolean,
    /** 仅震动条目携带：自定义模式段序列（编辑器以已有模式为模板预填草稿）。 */
    val segments: List<VibeSegment>? = null,
)
