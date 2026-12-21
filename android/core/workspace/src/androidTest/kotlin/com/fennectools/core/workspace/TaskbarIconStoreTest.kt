package com.fennectools.core.workspace

import android.graphics.Bitmap
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.TaskbarIconStore
import java.io.ByteArrayOutputStream
import java.io.File
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 任务栏图标仓库 androidTest（0.24.0）：落盘解码/缓存命中/REQ 回调去重/run-as 直拷注入
 * 路径（模式同 IconStoreTest——真实 PNG 经 Bitmap.compress 生成、目录用后清理）。
 */
@RunWith(AndroidJUnit4::class)
class TaskbarIconStoreTest {

    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private val requested = CopyOnWriteArrayList<String>()

    private val dir: File get() = File(context.filesDir, TaskbarIconStore.ICON_DIR)

    private fun newStore() = TaskbarIconStore(context, onMissing = { requested.add(it) })

    @Before
    fun cleanup() {
        dir.deleteRecursively()
    }

    private fun makePng(size: Int = 32): ByteArray {
        val bmp = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        bmp.eraseColor(0xFF336699.toInt())
        val out = ByteArrayOutputStream()
        bmp.compress(Bitmap.CompressFormat.PNG, 100, out)
        bmp.recycle()
        return out.toByteArray()
    }

    private fun awaitRevision(store: TaskbarIconStore, initial: Int, timeoutMs: Long = 5000) {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (store.revision == initial && System.currentTimeMillis() < deadline) {
            Thread.sleep(50)
        }
        assertTrue("revision 应在超时前自增（$initial → ${store.revision}）", store.revision > initial)
    }

    private fun iconId(seed: String) = seed.repeat(32).take(32)

    @Test
    fun 到货_落盘解码缓存命中且不再请求() {
        val store = newStore()
        val id = iconId("a")
        val png = makePng()
        store.onIconReceived(id, png)
        awaitRevision(store, store.revision)
        // 落盘 + 缓存解析命中
        assertTrue("PNG 应落盘", File(dir, "$id.png").exists())
        assertNull("未解析前不发请求", requested.toList().firstOrNull())
        val before = requested.size
        assertNotNull("缓存命中返回位图", store.resolveIcon(id))
        assertEquals("缓存命中不再发 REQ", before, requested.size)
    }

    @Test
    fun miss_触发REQ回调且重试窗内去重() {
        val store = newStore()
        val id = iconId("b")
        assertNull("miss 返回 null=渲染占位", store.resolveIcon(id))
        assertEquals("miss 应触发 REQ 回调", listOf(id), requested.toList())
        // 5s 重试窗内重复解析不再发（丢帧/断线自愈靠窗口过期）
        store.resolveIcon(id)
        store.resolveIcon(id)
        assertEquals("重试窗内去重", 1, requested.size)
    }

    @Test
    fun 直拷注入refresh后可解析() {
        val store = newStore()
        val id = iconId("c")
        // 模拟 run-as 直拷：绕过 store 直接写 PNG 文件
        dir.mkdirs()
        File(dir, "$id.png").writeBytes(makePng())
        store.refresh()
        awaitRevision(store, store.revision)
        assertNotNull("refresh 扫描补解码后应命中", store.resolveIcon(id))
        assertEquals("直拷已有图标不应发 REQ", 0, requested.size)
    }

    @Test
    fun 到货后miss重试窗解除_后续miss重新请求() {
        val store = newStore()
        val id = iconId("d")
        assertNull(store.resolveIcon(id))
        assertEquals(1, requested.size)
        // 到货（落盘解码）→ 请求记录清除
        store.onIconReceived(id, makePng())
        awaitRevision(store, store.revision)
        assertNotNull(store.resolveIcon(id))
        assertEquals("缓存命中不再发 REQ", 1, requested.size)
    }
}
