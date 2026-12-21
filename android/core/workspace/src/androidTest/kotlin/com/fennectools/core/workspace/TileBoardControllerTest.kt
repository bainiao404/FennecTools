package com.fennectools.core.workspace

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.workspace.TileBoardController
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.protocol.Tile
import com.fennectools.core.protocol.TileBoard
import com.fennectools.core.protocol.TileDocument
import com.fennectools.core.protocol.TileDocumentCodec
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 磁贴板控制器 androidTest（0.42.0）：TILE_SYNC 分片重组/整包解析/新 revision 替换/
 * 畸形文档保留旧快照/断线清理/TILE_RESULT 回执文本。
 */
@RunWith(AndroidJUnit4::class)
class TileBoardControllerTest {

    private val boardA = "00112233445566778899aabbccddeeff"
    private val boardB = "ffeeddccbbaa99887766554433221100"
    private val logs = CopyOnWriteArrayList<String>()

    private fun controller() = TileBoardController { logs.add(it) }

    private fun document(boards: List<TileBoard>, defaultId: String? = boardA): ByteArray =
        TileDocumentCodec.encode(TileDocument(defaultId, boards))

    private fun board(id: String, name: String, columnCount: Int = 4) = TileBoard(
        id = id,
        name = name,
        columns = columnCount,
        tiles = listOf(
            Tile(1, 0, 0, 2, 1, 0xFF0078D4.toInt(), label = "记事本"),
            Tile(2, 0, 2, 1, 2, 0xFF8764B8.toInt(), label = "资源管理器"),
            Tile(3, 1, 0, 1, 1, 0xFFFF9F0A.toInt(), label = "计算器"),
        ),
    )

    private fun sendFragments(controller: TileBoardController, revision: Int, bytes: ByteArray,
                              chunk: Int = 7) {
        var offset = 0
        while (offset < bytes.size) {
            val end = minOf(offset + chunk, bytes.size)
            controller.handleSync(
                FtMessage.TileSync(
                    revision = revision,
                    total = bytes.size,
                    offset = offset,
                    fin = end >= bytes.size,
                    data = bytes.copyOfRange(offset, end),
                ),
            )
            offset = end
        }
    }

    private fun await(timeoutMs: Long = 5000, condition: () -> Boolean) {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (!condition() && System.currentTimeMillis() < deadline) {
            InstrumentationRegistry.getInstrumentation().waitForIdleSync()
            Thread.sleep(30)
        }
        assertTrue("条件应在超时前满足（boards=${controllerRef!!.boards.size}）", condition())
    }

    private var controllerRef: TileBoardController? = null

    @Test
    fun 分片重组_整包解析替换快照并清syncing() {
        val controller = controller().also { controllerRef = it }
        controller.onConnected()
        val bytes = document(listOf(board(boardA, "工作"), board(boardB, "娱乐", 3)))
        sendFragments(controller, revision = 3, bytes = bytes)
        await {
            controller.boards.size == 2 && controller.revision == 3
        }
        assertFalse(controller.syncing)
        assertEquals(boardA, controller.defaultBoardId)
        assertEquals("工作", controller.boards[0].name)
        assertEquals(3, controller.boards[0].tileCount)
        assertEquals(3, controller.boards[1].columns)
        assertTrue(logs.any { it.contains("boards=2") && it.contains("tiles=6") })
    }

    @Test
    fun 新revision替换而畸形文档保留旧快照() {
        val controller = controller().also { controllerRef = it }
        controller.onConnected()
        sendFragments(controller, revision = 1, bytes = document(listOf(board(boardA, "工作"))))
        await { controller.boards.size == 1 && controller.revision == 1 }

        // 畸文档（截断）：解析失败只记日志，旧快照与 revision 保留
        val broken = document(listOf(board(boardB, "娱乐"), board(boardA, "工作"))).copyOf(10)
        sendFragments(controller, revision = 2, bytes = broken)
        await { !controller.syncing }
        Thread.sleep(100)
        assertEquals(1, controller.boards.size)
        assertEquals("工作", controller.boards[0].name)
        assertEquals(1, controller.revision)
        assertTrue("应记录解析失败: $logs", logs.any { it.contains("解析失败") })

        // 合法新 revision 整体替换
        sendFragments(controller, revision = 3, bytes = document(listOf(board(boardB, "娱乐", 3))))
        await { controller.boards.size == 1 && controller.revision == 3 }
        assertEquals("娱乐", controller.boards[0].name)
    }

    @Test
    fun 偏移不连续丢弃整包且保留旧快照() {
        val controller = controller().also { controllerRef = it }
        controller.onConnected()
        sendFragments(controller, revision = 1, bytes = document(listOf(board(boardA, "工作"))))
        await { controller.boards.size == 1 }
        val bytes = document(listOf(board(boardB, "娱乐")))
        controller.handleSync(FtMessage.TileSync(1, bytes.size, 0, false, bytes.copyOfRange(0, 5)))
        controller.handleSync(FtMessage.TileSync(2, bytes.size, 9, false, bytes.copyOfRange(9, 14)))
        assertTrue(logs.any { it.contains("分片起点异常") || it.contains("偏移不连续") })
        // 后续合法分片从 offset 0 重新开始仍可解析
        sendFragments(controller, revision = 2, bytes = bytes)
        await { controller.revision == 2 }
        assertEquals("娱乐", controller.boards[0].name)
    }

    @Test
    fun 断线清空快照与默认板() {
        val controller = controller().also { controllerRef = it }
        controller.onConnected()
        sendFragments(controller, revision = 1, bytes = document(listOf(board(boardA, "工作"))))
        await { controller.boards.size == 1 }
        controller.onDisconnected()
        await { controller.boards.isEmpty() && !controller.syncing }
        assertNull(controller.defaultBoardId)
        assertEquals(0, controller.revision)
    }

    @Test
    fun 结果码映射为提示文本() {
        assertNull(TileBoardController.resultText(0))
        assertTrue(TileBoardController.resultText(1)!!.contains("不存在"))
        assertTrue(TileBoardController.resultText(2)!!.contains("不允许"))
        assertTrue(TileBoardController.resultText(3)!!.contains("失败"))
        assertTrue(TileBoardController.resultText(4)!!.contains("忙"))
    }
}