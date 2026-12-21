package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.Context
import android.media.AudioAttributes
import android.media.SoundPool
import android.net.Uri
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.fennectools.core.workspace.ResourceItem

/**
 * 触发音效播放器（0.15.0；0.18.0 文件级共性收敛进 [CustomResourceStore]）：
 * SoundPool 短音效，进程级单例（FennecToolsApp 托管）。
 *
 * - 音效来源：内置 4 个（res/raw 程序生成 wav）+ 自定义导入（filesDir/sounds/，SAF 复制落盘）
 * - 启动即全量预加载（SoundPool 解码异步，OnLoadComplete 后才标记可播），触发路径 play 零解码延迟
 * - play 一律非阻塞静默兜底（标识空/未知/未加载），绝不阻塞发送路径、不抢音频焦点
 *   （总开关在设置页 SettingsStore.soundEnabled，由装配点判断；试听不受开关限制）
 * - 刷新列表时对目录里新出现的文件补 load——支持 run-as 直拷 filesDir/sounds/ 的
 *   E2E 注入路径（MIUI SAF picker 不响应 adb 注入，0.8.0 经验 #28）
 */
class SoundEffectPlayer(context: Context) {

    /** 音效列表（内置在前 + 自定义按文件名序）：导入/删除/重启扫描后自动刷新。 */
    var sounds by mutableStateOf<List<ResourceItem>>(emptyList())
        private set

    /** 音效音量（0..1，0=静音）：设置页「音效音量」经 setVolume 同步，触发与试听同源生效。 */
    var volume by mutableStateOf(1f)
        private set

    private val appContext = context.applicationContext
    private val store = CustomResourceStore(context, SOUND_DIR)
    private val pool = SoundPool.Builder()
        .setMaxStreams(4)
        // USAGE_MEDIA=跟媒体音量流（0.15.1 修正：原 ASSISTANCE_SONIFICATION 路由系统提示音
        // 音量流，平板系统音量静音时全部无声——媒体音量日常 >0 且可被音量键直接调节）
        .setAudioAttributes(
            AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build(),
        )
        .build()

    /** 音效标识 → SoundPool sampleId；反向查 sampleId→标识（数量小，无需倒排索引）。 */
    private val sampleIds = mutableMapOf<String, Int>()
    private val readyIds = mutableSetOf<String>()

    init {
        pool.setOnLoadCompleteListener { _, sampleId, status ->
            // status=0 成功；解码失败静默（该音效永不 ready → play 静默兜底）
            if (status == 0) {
                sampleIds.entries.firstOrNull { it.value == sampleId }?.let { readyIds += it.key }
            }
        }
        // 内置音效预加载（0.15.1 修复：此前仅 refreshSounds 扫描自定义文件，BUILTINS
        // 从未 pool.load → play 在 sampleIds 查无此键静默返回，内置音效全部无声）
        BUILTINS.forEach { b -> loadSample(b.id) { pool.load(appContext, b.resId, 1) } }
        refreshSounds()
    }

    /** 设置音效音量（0..1 钳制；0=静音）。方法名避开属性 setter 的 JVM 签名（setVolume clash）。 */
    fun updateVolume(value: Float) {
        volume = value.coerceIn(0f, 1f)
    }

    /**
     * 播放音效：标识空/未知/未加载完成一律静默返回 false（调用方零判断）。
     * [volumeOverride]=组件音量（0.15.4，null=跟随全局 [volume]，超界钳制）。
     * 返回 [SoundPool.play] 的调度结果（非 0 streamId=播放已启动）——供测试与
     * E2E 断言加载/调度链路（声音本身仍需听感人工复核）。
     */
    fun play(soundId: String?, volumeOverride: Float? = null): Boolean {
        if (soundId == null) return false
        val sampleId = sampleIds[soundId] ?: return false
        if (soundId !in readyIds) return false
        val v = (volumeOverride ?: volume).coerceIn(0f, 1f)
        return runCatching { pool.play(sampleId, v, v, 1, 0, 1f) != 0 }.getOrDefault(false)
    }

    /** 类型化入口（0.18.0）：[ResourceRef] → 字符串标识复用 [play]。 */
    fun play(ref: com.fennectools.core.workspace.ResourceRef?, volumeOverride: Float? = null): Boolean =
        play(ref?.toTag(), volumeOverride)

    /** [soundId] 是否已完成 load+解码（内置/自定义通用；测试与 E2E 探针）。 */
    internal fun isLoaded(soundId: String): Boolean = soundId in readyIds

    /**
     * 导入自定义音效（**同步 IO，调用方须切线程**）：SAF uri 复制进 filesDir/sounds/
     * （消毒/重名避让/2MB 上限，见 [CustomResourceStore]）。成功 load 进 SoundPool
     * 并刷新列表，返回音效标识 `file:<文件名>`；失败返回 null。
     */
    fun importSound(uri: Uri): String? {
        val target = store.importFromUri(uri) ?: return null
        loadSample(fileSoundId(target.name)) { pool.load(target.absolutePath, 1) }
        refreshSounds()
        return fileSoundId(target.name)
    }

    /** 删除自定义音效（内置音效拒绝）：文件 + SoundPool 样本一并释放，列表刷新。 */
    fun deleteSound(soundId: String): Boolean {
        if (!soundId.startsWith(FILE_PREFIX)) return false
        val removed = store.delete(soundId.removePrefix(FILE_PREFIX))
        sampleIds.remove(soundId)?.let { runCatching { pool.unload(it) } }
        readyIds.remove(soundId)
        refreshSounds()
        return removed
    }

    /** 扫描 sounds 目录刷新列表；新出现的文件补 load（支持外部直拷的 E2E 注入路径）。 */
    private fun refreshSounds() {
        val files = store.listFiles()
        files.forEach { f ->
            val id = fileSoundId(f.name)
            if (id !in sampleIds) loadSample(id) { pool.load(f.absolutePath, 1) }
        }
        sounds = BUILTINS.map { ResourceItem(id = it.id, label = it.label, builtin = true) } +
            files.map { ResourceItem(id = fileSoundId(it.name), label = it.nameWithoutExtension, builtin = false) }
    }

    private inline fun loadSample(soundId: String, load: () -> Int) {
        runCatching { sampleIds[soundId] = load() }
    }

    companion object {
        const val BUILTIN_PREFIX = "builtin:"
        const val FILE_PREFIX = "file:"
        const val SOUND_DIR = "sounds"

        /** 内置音效表（res/raw，构建期脚本生成的合成 wav）：id 与组件 sound 标识对应。 */
        private val BUILTINS = listOf(
            Builtin("$BUILTIN_PREFIX" + "ding", "叮", R.raw.snd_ding),
            Builtin("$BUILTIN_PREFIX" + "click", "咔哒", R.raw.snd_click),
            Builtin("$BUILTIN_PREFIX" + "tone", "嘟", R.raw.snd_tone),
            Builtin("$BUILTIN_PREFIX" + "pop", "泡泡", R.raw.snd_pop),
        )

        private data class Builtin(val id: String, val label: String, val resId: Int)

        private fun fileSoundId(name: String) = FILE_PREFIX + name
    }
}
