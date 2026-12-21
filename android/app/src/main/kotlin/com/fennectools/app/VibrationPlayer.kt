package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.Context
import android.os.Build
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.fennectools.core.workspace.ResourceItem
import com.fennectools.core.workspace.VibeSegment
import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.roundToInt

/**
 * 触发震动播放器（0.17.0；0.18.0 文件级共性收敛进 [CustomResourceStore]）：
 * Vibrator 直驱波形，进程级单例（FennecToolsApp 托管）。
 *
 * - 模式来源：内置 6 个（程序定义 waveform 段表）+ 自定义（filesDir/vibes/ 目录 JSON，
 *   编辑器 VibePickSheet 保存；震动无音频文件可导入，自定义=编排 时长/强度 段序列）
 * - play 一律非阻塞静默兜底（标识空/未知/无振动器硬件/强度 0），绝不阻塞发送路径
 *   （总开关在设置页 SettingsStore.vibrationEnabled，由装配点判断；试震不受开关限制）
 * - 无振动马达设备（如小米平板 5 Pro 实测 hasVibrator()=false，系统 OneShot 历史仅为
 *   请求记录）恒静默 no-op——触发链路零影响，真机触感需有马达的设备人工复核
 * - 强度=振幅缩放（amplitude×intensity 钳 1..255）：无振幅控制硬件系统自动忽略
 *   amplitudes（仅节奏生效），无需播放侧分支；[supportsAmplitudeControl] 供编辑面板提示
 * - 刷新列表时扫描目录新文件——支持 run-as 直拷 filesDir/vibes/ 的 E2E 注入路径
 *   （0.8.0 经验 #28；本功能无 SAF 入口，路径供测试用）
 */
class VibrationPlayer(context: Context) {

    /** 模式列表（内置在前 + 自定义按文件名序）：编辑器保存/删除/重启扫描后自动刷新。 */
    var patterns by mutableStateOf<List<ResourceItem>>(emptyList())
        private set

    /** 震动强度（0..1，0=不震）：设置页「震动强度」经 [updateIntensity] 同步，触发与试震同源生效。 */
    var intensity by mutableStateOf(1f)
        private set

    private val store = CustomResourceStore(context, VIBE_DIR)

    /** Vibrator 实例：API 31+ 走 VibratorManager 默认振动器，低版本走遗留 getSystemService。 */
    private val vibrator: Vibrator? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            appContextOf(context).getSystemService(VibratorManager::class.java)?.defaultVibrator
        } else {
            @Suppress("DEPRECATION")
            appContextOf(context).getSystemService(Vibrator::class.java)
        }

    private fun appContextOf(context: Context) = context.applicationContext

    /** 设备是否支持振幅调节（false=强度仅编辑面板提示「将被忽略」，播放侧无需分支）。 */
    val supportsAmplitudeControl: Boolean
        get() = vibrator?.hasAmplitudeControl() == true

    private val hasVibrator: Boolean
        get() = vibrator?.hasVibrator() == true

    init {
        refresh()
    }

    /** 设置震动强度（0..1 钳制；0=不震）。方法名避开属性 setter 的 JVM 签名（clash）。 */
    fun updateIntensity(value: Float) {
        intensity = value.coerceIn(0f, 1f)
    }

    /**
     * 播放震动模式：标识空/未知/无振动器硬件/强度 0 一律静默返回 false（调用方零判断）。
     * [intensityOverride]=组件强度（0.17.0，null=跟随全局 [intensity]，超界钳制）。
     * 返回是否实际调用 vibrate（供测试断言；触感本身仍需真机人工复核）。
     */
    fun play(id: String?, intensityOverride: Float? = null): Boolean {
        if (id.isNullOrBlank()) return false
        if (!hasVibrator) return false
        val eff = (intensityOverride ?: intensity).coerceIn(0f, 1f)
        if (eff <= 0f) return false
        val segments = when {
            id.startsWith(BUILTIN_PREFIX) -> BUILTINS.firstOrNull { it.id == id }?.segments
            id.startsWith(FILE_PREFIX) -> patterns.firstOrNull { it.id == id }?.segments
            else -> null
        } ?: return false
        return vibrate(segments, eff)
    }

    /** 类型化入口（0.18.0）：[ResourceRef] → 字符串标识复用 [play]。 */
    fun play(ref: com.fennectools.core.workspace.ResourceRef?, intensityOverride: Float? = null): Boolean =
        play(ref?.toTag(), intensityOverride)

    /**
     * 试震编辑器草稿（未保存段序列，VibePickSheet「试震」）：与正式播放同源缩放，
     * 不受总开关限制（开关只管触发路径，试震属用户主动行为）。
     */
    fun playSegments(segments: List<VibeSegment>, intensityValue: Float): Boolean {
        if (!hasVibrator) return false
        return vibrate(segments, intensityValue.coerceIn(0f, 1f))
    }

    private fun vibrate(segments: List<VibeSegment>, eff: Float): Boolean {
        val v = vibrator ?: return false
        val effect = waveform(segments, eff) ?: return false
        return runCatching {
            v.vibrate(effect)
            true
        }.getOrDefault(false)
    }

    /** 段序列 → 波形（强度缩放振幅，0=停顿；-1=不循环）。首位补 0ms off——createWaveform
     *  约定 timings[0] 为起震前等待，直排震动段会被吞成等待期。 */
    private fun waveform(segments: List<VibeSegment>, eff: Float): VibrationEffect? {
        if (segments.isEmpty()) return null
        val timings = mutableListOf(0L)
        val amplitudes = mutableListOf(0)
        segments.forEach { s ->
            val seg = s.normalized()
            timings.add(seg.durationMs.toLong())
            amplitudes.add(
                if (seg.isPause) {
                    0
                } else {
                    (seg.amplitude * eff).roundToInt().coerceIn(1, VibeSegment.AMPLITUDE_MAX)
                },
            )
        }
        return runCatching {
            VibrationEffect.createWaveform(timings.toLongArray(), amplitudes.toIntArray(), -1)
        }.getOrNull()
    }

    /**
     * 保存自定义模式（**同步 IO，调用方须切线程**）：JSON 写入 filesDir/vibes/
     * （消毒/重名避让「名(2).json」——每次保存产生新文件、不覆盖旧文件，旧模式可在
     * 弹层删除；见 [CustomResourceStore]），段数/时长越界拒绝。成功刷新列表并返回
     * 标识 `file:<名>`；失败 null。
     */
    fun saveCustomPattern(rawName: String, segments: List<VibeSegment>): String? {
        val name = CustomResourceStore.sanitizeName(rawName.trim())
        if (name.isEmpty()) return null
        if (segments.isEmpty() || segments.size > VibeSegment.MAX_SEGMENTS) return null
        val norm = segments.map { it.normalized() }
        if (norm.sumOf { it.durationMs } > VibeSegment.MAX_TOTAL_MS) return null
        val target = store.saveFile(name) { f ->
            f.writeText(
                JSONObject().apply {
                    put("v", 1)
                    put(
                        "segments",
                        JSONArray().apply {
                            norm.forEach { s ->
                                put(JSONObject().apply {
                                    put("ms", s.durationMs)
                                    put("amp", s.amplitude)
                                })
                            }
                        },
                    )
                }.toString(),
            )
        } ?: return null
        refresh()
        return fileVibeId(target.name)
    }

    /** 删除自定义模式（内置模式拒绝）：文件删除 + 列表刷新。 */
    fun deleteCustomPattern(id: String): Boolean {
        if (!id.startsWith(FILE_PREFIX)) return false
        val removed = store.delete(id.removePrefix(FILE_PREFIX) + ".json")
        refresh()
        return removed
    }

    /** 扫描 vibes 目录刷新列表；畸形文件跳过不崩（健壮性，非向后兼容）。 */
    private fun refresh() {
        val files = store.listFiles().filter { it.name.endsWith(".json") }
        patterns = BUILTINS.map { ResourceItem(id = it.id, label = it.label, builtin = true) } +
            files.mapNotNull { f ->
                parsePatternFile(f)?.let { segs ->
                    ResourceItem(id = fileVibeId(f.name), label = f.nameWithoutExtension, builtin = false, segments = segs)
                }
            }
    }

    /** 解析单个模式文件：段越界剔除、空/超上限/总时长超限整文件拒绝（返回 null）。 */
    private fun parsePatternFile(file: java.io.File): List<VibeSegment>? = runCatching {
        val obj = JSONObject(file.readText())
        val arr = obj.optJSONArray("segments") ?: throw IllegalArgumentException("缺 segments")
        val segs = (0 until arr.length()).mapNotNull { i ->
            val s = arr.optJSONObject(i) ?: return@mapNotNull null
            val ms = s.optInt("ms", -1)
            val amp = s.optInt("amp", -1)
            if (ms in VibeSegment.DURATION_MIN_MS..VibeSegment.DURATION_MAX_MS &&
                amp in VibeSegment.AMPLITUDE_MIN..VibeSegment.AMPLITUDE_MAX
            ) {
                VibeSegment(ms, amp).normalized()
            } else {
                null
            }
        }
        segs.takeIf {
            it.isNotEmpty() && it.size <= VibeSegment.MAX_SEGMENTS &&
                it.sumOf { s -> s.durationMs } <= VibeSegment.MAX_TOTAL_MS
        }
    }.getOrNull()

    companion object {
        const val BUILTIN_PREFIX = "builtin:"
        const val FILE_PREFIX = "file:"
        const val VIBE_DIR = "vibes"

        /** 内置震动模式表（程序定义段序列）：id 与组件 vibration 标识对应。 */
        private val BUILTINS = listOf(
            Builtin("$BUILTIN_PREFIX" + "tick", "轻点", listOf(VibeSegment(10, 80))),
            Builtin("$BUILTIN_PREFIX" + "click", "咔哒", listOf(VibeSegment(18, 160))),
            Builtin("$BUILTIN_PREFIX" + "heavy", "重击", listOf(VibeSegment(30, 255))),
            Builtin(
                "$BUILTIN_PREFIX" + "double", "双击",
                listOf(VibeSegment(15, 200), VibeSegment(70, 0), VibeSegment(15, 200)),
            ),
            Builtin(
                "$BUILTIN_PREFIX" + "triple", "三连",
                listOf(
                    VibeSegment(12, 180), VibeSegment(45, 0),
                    VibeSegment(12, 180), VibeSegment(45, 0),
                    VibeSegment(12, 180),
                ),
            ),
            Builtin("$BUILTIN_PREFIX" + "long", "长震", listOf(VibeSegment(60, 255))),
        )

        private data class Builtin(val id: String, val label: String, val segments: List<VibeSegment>)

        /** 文件名 → 模式标识（不含扩展名：`file:<名>` ↔ `<名>.json`）。 */
        private fun fileVibeId(fileName: String) = FILE_PREFIX + fileName.removeSuffix(".json")
    }
}
