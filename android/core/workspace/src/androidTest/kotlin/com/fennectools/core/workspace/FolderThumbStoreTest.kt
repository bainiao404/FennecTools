package com.fennectools.core.workspace

import android.graphics.Bitmap
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.FolderThumbStore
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
 * 文件夹缩略图仓库 androidTest（0.36.0）：落盘解码/缓存命中/REQ 去重/直拷注入/零 id 与超限丢弃。
 * 模式同 TaskbarIconStoreTest。
 */
@RunWith(AndroidJUnit4::class)
class FolderThumbStoreTest {

    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private val requested = CopyOnWriteArrayList<String>()

    private val dir: File get() = File(context.filesDir, FolderThumbStore.THUMB_DIR)

    private fun newStore() = FolderThumbStore(context, onMissing = { requested.add(it) })

    @Before
    fun cleanup() {
        dir.deleteRecursively()
    }

    private fun makePng(size: Int = 32): ByteArray {
        val bmp = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        bmp.eraseColor(0xFF447755.toInt())
        val out = ByteArrayOutputStream()
        bmp.compress(Bitmap.CompressFormat.PNG, 100, out)
        bmp.recycle()
        return out.toByteArray()
    }

    private fun awaitRevision(store: FolderThumbStore, initial: Int, timeoutMs: Long = 5000) {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (store.revision == initial && System.currentTimeMillis() < deadline) {
            Thread.sleep(50)
        }
        assertTrue("revision 应在超时前自增（$initial → ${store.revision}）", store.revision > initial)
    }

    private fun thumbId(seed: String) = seed.repeat(32).take(32)

    @Test
    fun 到货_落盘解码缓存命中且不再请求() {
        val store = newStore()
        val id = thumbId("a")
        store.onThumbReceived(id, makePng())
        awaitRevision(store, store.revision)
        assertTrue("PNG 应落盘", File(dir, "$id.png").exists())
        val before = requested.size
        assertNotNull("缓存命中返回位图", store.resolveThumb(id))
        assertEquals("缓存命中不再发 REQ", before, requested.size)
    }

    @Test
    fun miss_触发REQ且5s重试窗内去重() {
        val store = newStore()
        val id = thumbId("b")
        assertNull("miss 返回 null=类型图标占位", store.resolveThumb(id))
        assertEquals(listOf(id), requested.toList())
        store.resolveThumb(id)
        assertEquals("重试窗内去重", 1, requested.size)
    }

    @Test
    fun 零thumbId与超限PNG_不请求不落盘() {
        val store = newStore()
        assertNull("全 0 thumbId=无缩略图", store.resolveThumb("0".repeat(32)))
        assertEquals(0, requested.size)
        val id = thumbId("c")
        store.onThumbReceived(id, ByteArray(600 * 1024))
        Thread.sleep(200)
        assertTrue("超限数据不落盘", !File(dir, "$id.png").exists())
    }

    @Test
    fun 直拷注入refresh后可解析() {
        val store = newStore()
        val id = thumbId("d")
        dir.mkdirs()
        File(dir, "$id.png").writeBytes(makePng())
        store.refresh()
        awaitRevision(store, store.revision)
        assertNotNull("refresh 扫描补解码后应命中", store.resolveThumb(id))
        assertEquals("直拷已有缩略图不应发 REQ", 0, requested.size)
    }
}