package com.simpletouch.app

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.simpletouch.feature.workspace.TileBoardView
import com.simpletouch.feature.workspace.TileView
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import com.simpletouch.protocol.TileDocumentCodec
import java.io.ByteArrayOutputStream
import java.util.concurrent.Executors

/**
 * 磁贴板控制器（0.42.0）：TILE_SYNC 分片重组 → 后台文档解析 → 主线程整体替换板快照；
 * 点按结果 [StMessage.TileResult] 转 UI 提示。PC 是唯一布局源，手机不持久化。
 *
 * - 分片缓冲仅在链路读线程访问（同 TaskbarIconStore 注释约定）；新 revision 到达丢弃旧半包
 * - 解析在单线程 executor（64KB 文档不在读线程分配/校验）；结果回主线程
 * - 断线/切换链路清空 boards/buffer（组件显示「未连接」）
 */
class TileBoardController(
    private val log: (String) -> Unit,
) {
    /** 当前全量板快照（TILE_SYNC 整体替换；未同步时为空）。 */
    val boards = mutableStateListOf<TileBoardView>()

    var defaultBoardId by mutableStateOf<String?>(null)
        private set

    /** 已连接但文档尚未到达/正在解析。 */
    var syncing by mutableStateOf(false)
        private set

    /** 当前文档 revision（用于诊断/0.43 状态帧对齐）。 */
    var revision by mutableIntStateOf(0)
        private set

    /** 动作结果回调（app 装配层 Toast；仅非 OK 提示）。 */
    var onResult: ((boardId: String, tileId: Int, result: Int) -> Unit)? = null

    private val mainHandler = Handler(Looper.getMainLooper())
    private val io = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "simpletouch-tile-parse").apply { isDaemon = true }
    }

    // 以下缓冲仅链路读线程访问
    private var syncRevision = 0
    private var syncTotal = 0
    private var syncBuffer: ByteArrayOutputStream? = null

    fun onConnected() {
        clearSyncBuffer()
        mainHandler.post {
            syncing = true
        }
    }

    fun onDisconnected() {
        clearSyncBuffer()
        mainHandler.post {
            boards.clear()
            defaultBoardId = null
            revision = 0
            syncing = false
        }
    }

    /** TILE_SYNC 分片（链路读线程）：按 revision/total/offset 累积，FIN 后整包解析。 */
    fun handleSync(message: StMessage.TileSync) {
        if (message.revision != syncRevision || message.total != syncTotal || message.offset == 0) {
            if (message.offset != 0) {
                log("TILE_SYNC 分片起点异常 offset=${message.offset}，丢弃")
                return
            }
            syncRevision = message.revision
            syncTotal = message.total
            syncBuffer = ByteArrayOutputStream(message.total)
        }
        val buffer = syncBuffer ?: return
        if (message.offset != buffer.size()) {
            log("TILE_SYNC 分片偏移不连续 offset=${message.offset}/${buffer.size()}，丢弃整包")
            clearSyncBuffer()
            return
        }
        buffer.write(message.data)
        if (!message.fin) return
        if (buffer.size() != syncTotal) {
            log("TILE_SYNC 文档不完整 ${buffer.size()}/$syncTotal，丢弃")
            clearSyncBuffer()
            return
        }
        val bytes = buffer.toByteArray()
        val revision = syncRevision
        clearSyncBuffer()
        io.execute {
            val parsed = runCatching { TileDocumentCodec.parse(bytes) }
            mainHandler.post {
                parsed.onSuccess { document ->
                    boards.clear()
                    document.boards.forEach { board ->
                        boards.add(
                            TileBoardView(
                                id = board.id,
                                name = board.name,
                                columns = board.columns,
                                tiles = board.tiles.map { tile ->
                                    TileView(
                                        id = tile.id,
                                        row = tile.row,
                                        col = tile.col,
                                        spanW = tile.spanW,
                                        spanH = tile.spanH,
                                        colorArgb = tile.colorArgb,
                                        iconId = tile.iconId,
                                        label = tile.label,
                                        liveKind = tile.liveKind,
                                        liveStyle = tile.liveStyle,
                                        liveFlags = tile.liveFlags,
                                        liveAux = tile.liveAux,
                                    )
                                },
                            )
                        )
                    }
                    defaultBoardId = document.defaultBoardId
                    this@TileBoardController.revision = revision
                    syncing = false
                    log("TILE_SYNC rev=$revision boards=${boards.size} tiles=${boards.sumOf { it.tileCount }}")
                }.onFailure { error ->
                    syncing = false
                    log("TILE_SYNC 解析失败: ${error.message}")
                }
            }
        }
    }

    /** TILE_RESULT（链路读线程）：转主线程 UI 提示。 */
    fun handleResult(message: StMessage.TileResult) {
        mainHandler.post {
            log(
                "TILE_RESULT board=${message.boardId.take(8)}… tile=${message.tileId} " +
                    "result=${message.result}"
            )
            onResult?.invoke(message.boardId, message.tileId, message.result)
        }
    }

    private fun clearSyncBuffer() {
        syncRevision = 0
        syncTotal = 0
        syncBuffer = null
    }

    companion object {
        /** TILE_RESULT 结果码 → 用户提示（OK 不提示）。 */
        fun resultText(result: Int): String? = when (result) {
            ProtocolConsts.Tile.Result.OK -> null
            ProtocolConsts.Tile.Result.NOT_FOUND -> "磁贴已不存在（PC 端布局已更新）"
            ProtocolConsts.Tile.Result.DENIED -> "PC 不允许该操作"
            ProtocolConsts.Tile.Result.FAILED -> "磁贴动作执行失败"
            ProtocolConsts.Tile.Result.BUSY -> "PC 忙，请稍后再试"
            else -> "磁贴动作失败（$result）"
        }
    }
}