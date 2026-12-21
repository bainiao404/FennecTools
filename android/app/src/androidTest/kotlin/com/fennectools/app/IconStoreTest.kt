package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.graphics.Bitmap
import android.graphics.Color
import android.net.Uri
import android.os.SystemClock
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.BuiltinIcons
import com.fennectools.core.workspace.ResourceItem
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 自定义图标仓库 instrumented 测试（0.16.0）：真实 BitmapFactory 解码路径。
 *
 * - 内置图标列表（workspace BuiltinIcons 14 款）与导入/删除/重名避让/超限拒绝/非图片拒绝
 *   （filesDir/icons/）
 * - resolveIcon 纯缓存查询语义（未就绪/非 file 域回 null，渲染侧回退文字标签）
 * - 导入用 Uri.fromFile（同进程本地文件，无需 FileProvider/SAF）；真机 SAF picker 路径由
 *   E2E 人工复核；测试 PNG 用 Bitmap.compress 现场生成（比手写字节头可靠）
 */
@RunWith(AndroidJUnit4::class)
class IconStoreTest {

    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context get() = instrumentation.targetContext

    /** 主线程执行并取值（mutableStateOf 读写与 UI 重组同线程约束，同 SoundEffectPlayerTest）。 */
    private fun <T> onMain(block: () -> T): T {
        var result: Any? = null
        instrumentation.runOnMainSync { result = block() ?: NULL_SENTINEL }
        return if (result === NULL_SENTINEL) null as T else result as T
    }

    private val NULL_SENTINEL = Any()

    private fun newStore(): IconStore = onMain { IconStore(context) }

    private fun iconDir(): File = File(context.filesDir, "icons")

    private fun iconsOf(store: IconStore): List<ResourceItem> = onMain { store.icons }

    /** 轮询等待图标列表就绪（init 预解码在后台单线程执行；超时报错抓接线回归）。 */
    private fun awaitIcons(store: IconStore, timeoutMs: Long = 5000) {
        val deadline = SystemClock.elapsedRealtime() + timeoutMs
        while (SystemClock.elapsedRealtime() < deadline) {
            if (iconsOf(store).isNotEmpty()) return
            SystemClock.sleep(50)
        }
        error("图标列表未在 ${timeoutMs}ms 内就绪（init 后台扫描未完成？）")
    }

    /** 写真 PNG（纯色 64×64）：供导入与真实解码。 */
    private fun writePng(dir: File, name: String): File {
        dir.mkdirs()
        val f = File(dir, name)
        val bmp = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888)
        bmp.eraseColor(Color.RED)
        f.outputStream().use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }
        bmp.recycle()
        return f
    }

    private fun writeJunk(dir: File, name: String, sizeBytes: Int = 512): File {
        dir.mkdirs()
        val f = File(dir, name)
        f.writeBytes(ByteArray(sizeBytes) { (it % 251).toByte() })
        return f
    }

    private fun cleanup() {
        iconDir().deleteRecursively()
        File(context.cacheDir, "icontest").deleteRecursively()
    }

    @Test
    fun init_加载内置图标列表() {
        cleanup()
        val store = newStore()
        awaitIcons(store)
        val builtins = iconsOf(store).filter { it.builtin }
        assertEquals("内置图标 14 款", BuiltinIcons.IDS.size, builtins.size)
        assertEquals(BuiltinIcons.IDS, builtins.map { it.id })
        assertEquals("内置在前", 0, iconsOf(store).indexOfFirst { it.builtin })
    }

    @Test
    fun importIcon_png落盘进列表且resolve出位图() {
        cleanup()
        val store = newStore()
        awaitIcons(store)
        val src = writePng(File(context.cacheDir, "icontest"), "我的图标.png")
        val newId = onMain { store.importIcon(Uri.fromFile(src)) }
        assertNotNull("PNG 导入成功", newId)
        assertEquals("file:我的图标.png", newId)
        // 落盘 + 列表刷新（自定义组）+ 缓存可解析
        assertTrue(iconDir().listFiles()!!.isNotEmpty())
        val custom = iconsOf(store).filterNot { it.builtin }
        assertEquals(1, custom.size)
        assertEquals("我的图标", custom[0].label)
        val bitmap = onMain { store.resolveIcon(newId) }
        assertNotNull("导入图标应可解析出位图", bitmap)
        assertSame("二次解析命中缓存（同实例）", bitmap, onMain { store.resolveIcon(newId) })
    }

    @Test
    fun importIcon_重名避让加序号() {
        cleanup()
        val store = newStore()
        awaitIcons(store)
        val src = writePng(File(context.cacheDir, "icontest"), "dup.png")
        assertEquals("file:dup.png", onMain { store.importIcon(Uri.fromFile(src)) })
        assertEquals("file:dup(2).png", onMain { store.importIcon(Uri.fromFile(src)) })
        assertEquals(2, iconsOf(store).count { !it.builtin })
    }

    @Test
    fun importIcon_非图片字节拒绝且无半成品() {
        cleanup()
        val store = newStore()
        awaitIcons(store)
        val src = writeJunk(File(context.cacheDir, "icontest"), "junk.png")
        assertNull("非图片导入应失败", onMain { store.importIcon(Uri.fromFile(src)) })
        assertEquals("无半成品落盘", 0, iconDir().listFiles()?.size ?: 0)
    }

    @Test
    fun importIcon_超过2MB拒绝且无半成品() {
        cleanup()
        val store = newStore()
        awaitIcons(store)
        // 尺寸校验在解码校验之前：垃圾字节超过上限即拒绝（无需构造真大图）
        val src = writeJunk(File(context.cacheDir, "icontest"), "big.png", sizeBytes = 3 * 1024 * 1024)
        assertNull("超限导入失败", onMain { store.importIcon(Uri.fromFile(src)) })
        assertEquals("无半成品落盘", 0, iconDir().listFiles()?.size ?: 0)
    }

    @Test
    fun deleteIcon_删除自定义并退出列表_内置拒绝() {
        cleanup()
        val store = newStore()
        awaitIcons(store)
        val src = writePng(File(context.cacheDir, "icontest"), "gone.png")
        val id = onMain { store.importIcon(Uri.fromFile(src)) }!!
        assertTrue(onMain { store.deleteIcon(id) })
        assertTrue("文件已删", iconDir().listFiles().isNullOrEmpty())
        assertNull("缓存已逐出", onMain { store.resolveIcon(id) })
        assertEquals("列表回落内置", BuiltinIcons.IDS.size, iconsOf(store).size)
        assertFalse("内置图标不可删", onMain { store.deleteIcon("builtin:star") })
    }

    @Test
    fun 目录直拷文件重启后扫描解码进列表() {
        // run-as 直拷 filesDir/icons/ 的 E2E 注入路径（MIUI SAF picker 不响应 adb 注入）
        cleanup()
        writePng(iconDir(), "copied.png")
        val store = newStore()
        awaitIcons(store)
        val custom = iconsOf(store).filterNot { it.builtin }
        assertEquals(1, custom.size)
        assertEquals("file:copied.png", custom[0].id)
        assertNotNull("直拷文件应被预解码", onMain { store.resolveIcon("file:copied.png") })
    }

    @Test
    fun resolveIcon_容错非file域与未知文件() {
        val store = newStore()
        awaitIcons(store)
        onMain {
            assertNull(store.resolveIcon(null))
            assertNull(store.resolveIcon("builtin:star"))
            assertNull(store.resolveIcon("file:不存在.png"))
            assertNull(store.resolveIcon(""))
        }
    }
}
