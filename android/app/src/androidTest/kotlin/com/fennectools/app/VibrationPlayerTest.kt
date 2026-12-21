package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.ResourceItem
import com.fennectools.core.workspace.VibeSegment
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 触发震动播放器 instrumented 测试（0.17.0）：真实 Vibrator 路径。
 *
 * - 内置模式列表（6 款）与保存/删除/重名避让/越界拒绝（filesDir/vibes/）
 * - play 按 hasVibrator 分支断言（无振动器设备恒 false，任何设备可跑）——触感本身
 *   不可断言，只验证零异常与调度分支；真机手感由 E2E 人工复核
 * - 畸形模式文件跳过不崩（重启扫描健壮性）
 */
@RunWith(AndroidJUnit4::class)
class VibrationPlayerTest {

    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context get() = instrumentation.targetContext

    /** 主线程执行并取值（mutableStateOf 读写与 UI 重组同线程约束）。 */
    private fun <T> onMain(block: () -> T): T {
        var result: Any? = null
        instrumentation.runOnMainSync { result = block() ?: NULL_SENTINEL }
        return if (result === NULL_SENTINEL) null as T else result as T
    }

    private val NULL_SENTINEL = Any()

    private val BUILTIN_IDS = listOf(
        "builtin:tick", "builtin:click", "builtin:heavy",
        "builtin:double", "builtin:triple", "builtin:long",
    )

    private fun newPlayer(): VibrationPlayer = onMain { VibrationPlayer(context) }

    private fun vibeDir(): File = File(context.filesDir, "vibes")

    private fun patternsOf(player: VibrationPlayer): List<ResourceItem> = onMain { player.patterns }

    /** 当前设备是否有振动器硬件（决定 play 正路径断言的期望值；与播放器同一 Vibrator 获取路径）。 */
    private fun hasVibrator(): Boolean {
        val v = if (android.os.Build.VERSION.SDK_INT >= 31) {
            (context.getSystemService(android.os.VibratorManager::class.java))?.defaultVibrator
        } else {
            @Suppress("DEPRECATION")
            context.getSystemService(android.os.Vibrator::class.java)
        }
        return v?.hasVibrator() == true
    }

    private fun cleanup() {
        vibeDir().deleteRecursively()
    }

    @Test
    fun init_加载内置模式列表() {
        cleanup()
        val player = newPlayer()
        val builtins = patternsOf(player).filter { it.builtin }
        assertEquals("内置模式 6 款", 6, builtins.size)
        assertEquals(BUILTIN_IDS, builtins.map { it.id })
        assertTrue("内置条目不外露段序列（编辑内置=新建自定义草稿）", builtins.all { it.segments == null })
        assertTrue("内置在前", patternsOf(player).indexOfFirst { it.builtin } == 0)
    }

    @Test
    fun play_内置模式按设备能力分支断言() {
        cleanup()
        val player = newPlayer()
        val has = hasVibrator()
        BUILTIN_IDS.forEach { id ->
            assertEquals(
                "有振动器应调度成功/无振动器静默 false: $id",
                has,
                onMain { player.play(id) },
            )
        }
    }

    @Test
    fun play_未知或空标识静默返回false() {
        val player = newPlayer()
        onMain {
            assertFalse(player.play(null as String?))
            assertFalse(player.play(""))
            assertFalse(player.play("builtin:不存在"))
            assertFalse(player.play("file:不存在.json"))
            assertFalse(player.play("unknown:tick"))
        }
    }

    @Test
    fun play_强度0恒不震_组件强度覆盖生效() {
        cleanup()
        val player = newPlayer()
        onMain { player.updateIntensity(0f) }
        assertEquals("强度 0=不震（无论有无振动器）", false, onMain { player.play("builtin:click") })
        onMain { player.updateIntensity(0.5f) }
        assertEquals(hasVibrator(), onMain { player.play("builtin:click") })
        // 组件级覆盖：0=该次不震（覆盖全局 0.5）；超界钳制后按有振动器分支
        assertEquals(false, onMain { player.play("builtin:click", 0f) })
        assertEquals(hasVibrator(), onMain { player.play("builtin:click", 1.5f) })
    }

    @Test
    fun updateIntensity_钳制到0到1() {
        val player = newPlayer()
        onMain { player.updateIntensity(1.5f) }
        assertEquals(1f, onMain { player.intensity }, 1e-6f)
        onMain { player.updateIntensity(-0.2f) }
        assertEquals(0f, onMain { player.intensity }, 1e-6f)
        onMain { player.updateIntensity(0.6f) }
        assertEquals(0.6f, onMain { player.intensity }, 1e-6f)
    }

    @Test
    fun playSegments_草稿试震与空段拒绝() {
        val player = newPlayer()
        val has = hasVibrator()
        assertEquals(has, onMain { player.playSegments(listOf(VibeSegment(50, 128), VibeSegment(50, 0)), 1f) })
        assertEquals("空段=无波形", false, onMain { player.playSegments(emptyList(), 1f) })
        assertEquals("强度 0=不震", false, onMain { player.playSegments(listOf(VibeSegment(50, 128)), 0f) })
    }

    @Test
    fun saveCustom_落盘进列表_标识可播放() {
        cleanup()
        val player = newPlayer()
        val segs = listOf(VibeSegment(30, 200), VibeSegment(50, 0), VibeSegment(30, 255))
        val id = onMain { player.saveCustomPattern("我的震动", segs) }
        assertNotNull("合法模式应保存成功", id)
        assertEquals("file:我的震动", id)
        assertTrue("落盘 vibes 目录", vibeDir().listFiles()!!.isNotEmpty())
        val custom = patternsOf(player).filterNot { it.builtin }
        assertEquals(1, custom.size)
        assertEquals("我的震动", custom[0].label)
        assertEquals("自定义条目带段序列（编辑器预填）", segs, custom[0].segments)
        assertEquals("自定义模式应可播放（有振动器）", hasVibrator(), onMain { player.play(id) })
    }

    @Test
    fun saveCustom_重名避让加序号_每次保存新文件不覆盖() {
        cleanup()
        val player = newPlayer()
        val segs = listOf(VibeSegment(50, 128))
        val first = onMain { player.saveCustomPattern("dup", segs) }
        val second = onMain { player.saveCustomPattern("dup", segs) }
        assertEquals("file:dup", first)
        assertEquals("file:dup(2)", second)
        assertEquals(2, patternsOf(player).count { !it.builtin })
        assertTrue("两文件都在", vibeDir().listFiles()!!.size == 2)
    }

    @Test
    fun saveCustom_文件名消毒() {
        cleanup()
        val player = newPlayer()
        val id = onMain { player.saveCustomPattern("a/b:c", listOf(VibeSegment(50, 128))) }
        assertEquals("file:a_b_c", id)
    }

    @Test
    fun saveCustom_越界拒绝且无半成品() {
        cleanup()
        val player = newPlayer()
        val seg = listOf(VibeSegment(50, 128))
        assertNull("空名称拒绝", onMain { player.saveCustomPattern("   ", seg) })
        assertNull("空段拒绝", onMain { player.saveCustomPattern("空段", emptyList()) })
        assertNull(
            "段数超上限（12）拒绝",
            onMain { player.saveCustomPattern("太多段", List(VibeSegment.MAX_SEGMENTS + 1) { VibeSegment(10, 128) }) },
        )
        assertNull(
            "总时长超上限（3000ms）拒绝",
            onMain { player.saveCustomPattern("太长", List(4) { VibeSegment(1000, 128) }) },
        )
        assertEquals("拒绝路径无半成品落盘", 0, vibeDir().listFiles()?.size ?: 0)
    }

    @Test
    fun deleteCustom_删除并退出列表_内置拒绝() {
        cleanup()
        val player = newPlayer()
        val id = onMain { player.saveCustomPattern("gone", listOf(VibeSegment(50, 128))) }!!
        assertTrue(onMain { player.deleteCustomPattern(id) })
        assertTrue("文件已删", vibeDir().listFiles().isNullOrEmpty())
        assertEquals("列表回落内置", 6, patternsOf(player).size)
        assertFalse("内置模式不可删", onMain { player.deleteCustomPattern("builtin:tick") })
    }

    @Test
    fun 畸形模式文件跳过不崩_重启扫描() {
        // run-as 直拷 filesDir/vibes/ 的 E2E 注入路径 + 畸形数据健壮性
        cleanup()
        vibeDir().mkdirs()
        File(vibeDir(), "bad.json").writeText("{not json")
        File(vibeDir(), "empty.json").writeText("""{"v":1,"segments":[]}""")
        File(vibeDir(), "toolong.json").writeText(
            """{"v":1,"segments":[{"ms":2000,"amp":128},{"ms":2000,"amp":128},{"ms":2000,"amp":128}]}""",
        )
        File(vibeDir(), "ok.json").writeText("""{"v":1,"segments":[{"ms":40,"amp":200},{"ms":60,"amp":0}]}""")
        val player = newPlayer()
        val customs = patternsOf(player).filterNot { it.builtin }
        assertEquals("仅合法文件进列表", 1, customs.size)
        assertEquals("file:ok", customs[0].id)
        assertEquals(listOf(VibeSegment(40, 200), VibeSegment(60, 0)), customs[0].segments)
    }
}
