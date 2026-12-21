package com.fennectools.core.workspace

import android.graphics.Bitmap
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.TileIconStore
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
 * 磁贴图标仓库 androidTest（0.42.0）：落盘解码/缓存命中/REQ 去重/ERROR 抑制/外部直拷刷新。
 * 模式同 FolderThumbStoreTest。
 */
@RunWith(AndroidJUnit4::class)
class TileIconStoreTest {

    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private val requested = CopyOnWriteArrayList<String>()

    private val dir: File get() = File(context.filesDir, TileIconStore.ICON_DIR)

    private fun newStore() = TileIconStore(context, onMissing = { requested.add(it) })

    @Before
    fun cleanup() {
        dir.deleteRecursively()
    }

    private fun makePng(size: Int = 32): ByteArray {
        val bmp = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        bmp.eraseColor(0xFF0078D4.toInt())
        val out = ByteArrayOutputStream()
        bmp.compress(Bitmap.CompressFormat.PNG, 100, out)
        bmp.recycle()
        return out.toByteArray()
    }

    private fun awaitRevision(store: TileIconStore, initial: Int, timeoutMs: Long = 5000) {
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
        store.onIconReceived(id, makePng())
        awaitRevision(store, store.revision)
        assertTrue("PNG 应落盘", File(dir, "$id.png").exists())
        val before = requested.size
        assertNotNull("缓存命中返回位图", store.resolveIcon(id))
        assertEquals("缓存命中不再发 REQ", before, requested.size)
    }

    @Test
    fun miss_触发REQ且5s重试窗内去重() {
        val store = newStore()
        val id = iconId("b")
        assertNull("miss 返回 null=占位", store.resolveIcon(id))
        assertEquals(listOf(id), requested.toList())
        store.resolveIcon(id)
        assertEquals("重试窗内去重", 1, requested.size)
    }

    @Test
    fun ERROR_本会话抑制重试_断线清理后可重试() {
        val store = newStore()
        val id = iconId("c")
        store.onIconError(id)
        assertNull(store.resolveIcon(id))
        assertTrue("ERROR 后不发 REQ", requested.isEmpty())
        store.clearFailures()
        store.resolveIcon(id)
        assertEquals(listOf(id), requested.toList())
    }

    @Test
    fun 外部直拷_刷新后命中() {
        val store = newStore()
        val id = iconId("d")
        dir.mkdirs()
        File(dir, "$id.png").writeBytes(makePng())
        assertNull("未刷新前缓存未解码", store.resolveIcon(id))
        store.refresh()
        awaitRevision(store, store.revision)
        assertNotNull("refresh 后应命中", store.resolveIcon(id))
    }
}