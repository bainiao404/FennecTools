package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.net.Uri
import android.os.SystemClock
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.ResourceItem
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 触发音效播放器 instrumented 测试（0.15.0）：真实 SoundPool 加载路径。
 *
 * - 内置音效列表（res/raw 4 款）与导入/删除/重名避让/超限拒绝（filesDir/sounds/）
 * - play 的静默兜底路径（null/未知标识/未加载）——声音本身不可断言，只验证零异常
 * - 导入用 Uri.fromFile（同进程本地文件，无需 FileProvider/SAF）；真机 SAF picker 路径由 E2E 人工复核
 */
@RunWith(AndroidJUnit4::class)
class SoundEffectPlayerTest {

    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context get() = instrumentation.targetContext

    /** 主线程执行并取值（mutableStateOf 读写与 UI 重组同线程约束）。 */
    private fun <T> onMain(block: () -> T): T {
        var result: Any? = null
        instrumentation.runOnMainSync { result = block() ?: NULL_SENTINEL }
        return if (result === NULL_SENTINEL) null as T else result as T
    }

    private val NULL_SENTINEL = Any()

    private val BUILTIN_IDS = listOf("builtin:ding", "builtin:click", "builtin:tone", "builtin:pop")

    private fun newPlayer(): SoundEffectPlayer = onMain { SoundEffectPlayer(context) }

    private fun soundDir(): File = File(context.filesDir, "sounds")

    private fun soundsOf(player: SoundEffectPlayer): List<ResourceItem> = onMain { player.sounds }

    /** 轮询等待 [soundId] 完成 SoundPool 异步解码（OnLoadComplete；超时报错，抓漏 load 回归）。 */
    private fun awaitReady(player: SoundEffectPlayer, soundId: String, timeoutMs: Long = 5000) {
        val deadline = SystemClock.elapsedRealtime() + timeoutMs
        while (SystemClock.elapsedRealtime() < deadline) {
            if (onMain { player.isLoaded(soundId) }) return
            SystemClock.sleep(50)
        }
        error("音效未在 ${timeoutMs}ms 内完成解码加载: $soundId")
    }

    /** 写最小合法 wav（16bit mono 静音）：供导入与真实解码。 */
    private fun writeWav(dir: File, name: String, sizeBytes: Int = 1024): File {
        dir.mkdirs()
        val f = File(dir, name)
        val data = ByteArray(sizeBytes)
        val hdr = "RIFF".toByteArray() + intLE(36 + data.size) + "WAVE".toByteArray() +
            "fmt ".toByteArray() + intLE(16) + shortLE(1) + shortLE(1) + intLE(44100) +
            intLE(88200) + shortLE(2) + shortLE(16) +
            "data".toByteArray() + intLE(data.size)
        f.writeBytes(hdr + data)
        return f
    }

    private fun intLE(v: Int) = byteArrayOf(
        (v and 0xFF).toByte(), ((v shr 8) and 0xFF).toByte(),
        ((v shr 16) and 0xFF).toByte(), ((v shr 24) and 0xFF).toByte(),
    )

    private fun shortLE(v: Int) = byteArrayOf((v and 0xFF).toByte(), ((v shr 8) and 0xFF).toByte())

    private fun cleanup() {
        soundDir().deleteRecursively()
        File(context.cacheDir, "soundtest").deleteRecursively()
    }

    @Test
    fun init_加载内置音效列表() {
        cleanup()
        val player = newPlayer()
        val builtins = soundsOf(player).filter { it.builtin }
        assertEquals("内置音效 4 款", 4, builtins.size)
        assertEquals(
            listOf("builtin:ding", "builtin:click", "builtin:tone", "builtin:pop"),
            builtins.map { it.id },
        )
        assertTrue("内置在前", soundsOf(player).indexOfFirst { it.builtin } == 0)
    }

    @Test
    fun 内置音效解码完成且播放调度成功() {
        // 0.15.1 回归锚点：内置音效必须在 init 预加载（此前 BUILTINS 漏 load → 全部无声）；
        // play 返回 SoundPool streamId（非 0=调度成功）——声音听感仍由人工复核
        cleanup()
        val player = newPlayer()
        BUILTIN_IDS.forEach { id ->
            awaitReady(player, id)
            assertTrue("内置音效应可调度播放: $id", onMain { player.play(id) })
        }
    }

    @Test
    fun play_组件音量覆盖与超界钳制不崩() {
        // 0.15.4：volumeOverride 生效路径（0=静音仍调度成功、超界钳制后调度成功）
        cleanup()
        val player = newPlayer()
        awaitReady(player, "builtin:ding")
        assertTrue(onMain { player.play("builtin:ding", 0.4f) })
        assertTrue("0 音量=静音但仍应调度", onMain { player.play("builtin:ding", 0f) })
        assertTrue("超界钳制后应调度", onMain { player.play("builtin:ding", 1.5f) })
        assertTrue("负值钳制后应调度", onMain { player.play("builtin:ding", -1f) })
    }

    @Test
    fun play_未知或空标识静默返回false() {
        val player = newPlayer()
        onMain {
            assertFalse(player.play(null as String?))
            assertFalse(player.play("builtin:不存在"))
            assertFalse(player.play("file:不存在.wav"))
            assertFalse(player.play(""))
        }
    }

    @Test
    fun updateVolume_钳制到0到1() {
        // 0.15.3 音量设置：超界钳制（播放音量随 play 声道参数生效，值域由本用例守卫）
        val player = newPlayer()
        onMain { player.updateVolume(1.5f) }
        assertEquals(1f, onMain { player.volume }, 1e-6f)
        onMain { player.updateVolume(-0.2f) }
        assertEquals(0f, onMain { player.volume }, 1e-6f)
        onMain { player.updateVolume(0.5f) }
        assertEquals(0.5f, onMain { player.volume }, 1e-6f)
    }

    @Test
    fun importSound_本地文件复制落盘并进列表() {
        cleanup()
        val player = newPlayer()
        val src = writeWav(File(context.cacheDir, "soundtest"), "试听.wav")
        val newId = onMain { player.importSound(Uri.fromFile(src)) }
        assertNotNull("本地 wav 导入成功", newId)
        assertTrue("返回 file: 前缀标识", newId!!.startsWith("file:"))
        // 落盘 + 列表刷新（自定义组）+ 解码就绪可调度（导入即听可用）
        assertTrue(soundDir().listFiles()!!.isNotEmpty())
        val custom = soundsOf(player).filterNot { it.builtin }
        assertEquals(1, custom.size)
        assertEquals("试听", custom[0].label)
        assertEquals(newId, custom[0].id)
        awaitReady(player, newId)
        assertTrue("导入音效应可调度播放", onMain { player.play(newId) })
    }

    @Test
    fun importSound_重名避让加序号() {
        cleanup()
        val player = newPlayer()
        val src = writeWav(File(context.cacheDir, "soundtest"), "dup.wav")
        val first = onMain { player.importSound(Uri.fromFile(src)) }
        val second = onMain { player.importSound(Uri.fromFile(src)) }
        assertEquals("file:dup.wav", first)
        assertEquals("file:dup(2).wav", second)
        assertEquals(2, soundsOf(player).count { !it.builtin })
    }

    @Test
    fun importSound_超过2MB拒绝且无半成品() {
        cleanup()
        val player = newPlayer()
        val src = writeWav(File(context.cacheDir, "soundtest"), "big.wav", sizeBytes = 3 * 1024 * 1024)
        val result = onMain { player.importSound(Uri.fromFile(src)) }
        assertNull("超限导入失败", result)
        assertEquals("无半成品落盘", 0, soundDir().listFiles()?.size ?: 0)
    }

    @Test
    fun deleteSound_删除自定义并退出列表_内置拒绝() {
        cleanup()
        val player = newPlayer()
        val src = writeWav(File(context.cacheDir, "soundtest"), "gone.wav")
        val id = onMain { player.importSound(Uri.fromFile(src)) }!!
        val removed = onMain { player.deleteSound(id) }
        assertTrue(removed)
        assertTrue("文件已删", soundDir().listFiles().isNullOrEmpty())
        assertEquals("列表回落内置", 4, soundsOf(player).size)
        assertFalse("内置音效不可删", onMain { player.deleteSound("builtin:ding") })
    }

    @Test
    fun 目录直拷文件重启后扫描加载进列表() {
        // run-as 直拷 filesDir/sounds/ 的 E2E 注入路径（MIUI SAF picker 不响应 adb 注入）
        cleanup()
        writeWav(soundDir(), "copied.wav")
        val player = newPlayer()
        val custom = soundsOf(player).filterNot { it.builtin }
        assertEquals(1, custom.size)
        assertEquals("file:copied.wav", custom[0].id)
    }
}
