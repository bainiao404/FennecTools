package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.os.Handler
import com.fennectools.core.audio.AudioStreamController
import com.fennectools.core.audio.MicStreamController
import com.fennectools.core.clipboard.ClipboardController
import com.fennectools.core.chat.FileTransferController
import com.fennectools.core.chat.ChatController
import com.fennectools.core.workspace.FolderController
import com.fennectools.core.workspace.TileBoardController
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection

/**
 * S3：会话管线（自 SessionController 抽出）。
 *
 * 负责帧路由、Hello/Ping 等会话信号、各业务域的生命周期收尾。
 * 链路仲裁/监听/发送出口仍在 SessionController；本类通过 [SessionPipelinePort] 回写
 * 连接页状态与资源回调，不直接持有 UI 状态。
 */
class SessionPipeline(
    private val chat: ChatController,
    private val fileTransfers: FileTransferController,
    private val audio: AudioStreamController,
    private val mic: MicStreamController,
    private val clipboard: ClipboardController,
    private val folder: FolderController,
    private val sync: SyncController,
    private val tile: TileBoardController,
    private val mainHandler: Handler,
    private val port: SessionPipelinePort,
) {
    private val taskbarIconAssembler = MultipartAssembler(
        com.fennectools.core.protocol.ProtocolConsts.Taskbar.MAX_ICON_BYTES,
    )
    private val tileIconAssembler = MultipartAssembler(
        com.fennectools.core.protocol.ProtocolConsts.Tile.MAX_ICON_BYTES,
    )
    private val folderThumbAssembler = MultipartAssembler(
        com.fennectools.core.protocol.ProtocolConsts.Folder.THUMB_MAX_BYTES,
    )

    private val participants: List<SessionParticipant> = listOf(
        // 分帧缓冲：切换/断线/停止都清空半包，防止跨会话污染
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) {
                taskbarIconAssembler.reset()
                tileIconAssembler.reset()
                folderThumbAssembler.reset()
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) {
                tile.onDisconnected()
                port.notifyTileSessionReset()
            }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(FtMessage.TileSync::class) { _, m -> tile.handleSync(m as FtMessage.TileSync) }
                router.on(FtMessage.TileResult::class) { _, m -> tile.handleResult(m as FtMessage.TileResult) }
                router.on(FtMessage.TileIcon::class) { _, m -> handleTileIcon(m as FtMessage.TileIcon) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { folder.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    FtMessage.FolderSync::class, FtMessage.FolderList::class,
                    FtMessage.FolderResult::class, FtMessage.FolderPreview::class,
                ) { _, m -> folder.handleFrame(m) }
                router.on(FtMessage.FolderThumb::class) { _, m ->
                    handleFolderThumb(m as FtMessage.FolderThumb)
                }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) {
                // 切换链路时不取消同步 worker：PC 会在新链路重发 HELLO，
                // 旧实现的切换清理也刻意不含 sync（避免 clearRuntime 与新会话竞态）。
                if (reason == SessionCloseReason.TRANSPORT_SWITCH) return
                sync.onDisconnected()
            }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    FtMessage.SyncBeginAck::class, FtMessage.SyncManifest::class,
                    FtMessage.SyncHash::class, FtMessage.SyncOpResult::class,
                    FtMessage.SyncPullBegin::class, FtMessage.SyncFileAccept::class,
                    FtMessage.SyncFileData::class, FtMessage.SyncFileResult::class,
                    FtMessage.SyncEnd::class, FtMessage.SyncCancel::class,
                    FtMessage.SyncChanged::class,
                ) { _, m -> sync.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { clipboard.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    FtMessage.ClipboardTableSnapshot::class,
                    FtMessage.ClipboardTableDelta::class,
                    FtMessage.ClipboardTableItemRequest::class,
                    FtMessage.ClipboardTableItem::class,
                    FtMessage.ClipboardTableItemAck::class,
                    FtMessage.ClipboardTableOp::class,
                    FtMessage.ClipboardTableResult::class,
                    FtMessage.ClipboardPasteByEntry::class,
                    FtMessage.ClipboardPasteResult::class,
                    FtMessage.ClipboardApplyEntry::class,
                    FtMessage.ClipboardApplyResult::class,
                    FtMessage.ClipboardApplyContent::class,
                    FtMessage.ClipboardContentResult::class,
                    FtMessage.ClipboardTableImport::class,
                    FtMessage.ClipboardTableImportResult::class,
                ) { _, m -> clipboard.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) {
                fileTransfers.abort(reason.userMessage)
                chat.onDisconnected()
            }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    FtMessage.MsgText::class, FtMessage.MsgDelivered::class,
                    FtMessage.MsgTyping::class,
                ) { _, m -> chat.handleFrame(m) }
                router.on(
                    FtMessage.MsgFileOffer::class, FtMessage.MsgFileAccept::class,
                    FtMessage.MsgFileData::class, FtMessage.MsgFileCancel::class,
                    FtMessage.MsgFileResult::class,
                ) { _, m -> chat.attachments.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { audio.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    FtMessage.AudioCfg::class, FtMessage.AudioData::class,
                    FtMessage.AudioStop::class,
                ) { _, m -> audio.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { mic.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(FtMessage.MicStat::class, FtMessage.MicStop::class) { _, m ->
                    mic.handleFrame(m)
                }
            }
        },
        object : SessionParticipant {
            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(FtMessage.Hello::class) { link, m -> handleHello(link, m as FtMessage.Hello) }
                router.on(FtMessage.Ready::class) { _, _ -> port.writeLog("PC READY（注入器就绪）") }
                router.on(FtMessage.Ping::class) { link, m -> handlePing(link, m as FtMessage.Ping) }
                router.on(FtMessage.Bye::class) { _, m ->
                    port.writeLog("PC 优雅断开 (reason=${(m as FtMessage.Bye).reason})")
                }
                router.on(FtMessage.LanInfo::class) { _, m ->
                    port.dispatchLanInfo(m as FtMessage.LanInfo)
                }
            }
        },
        object : SessionParticipant {
            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(FtMessage.TaskbarSync::class) { _, m ->
                    handleTaskbarSync(m as FtMessage.TaskbarSync)
                }
                router.on(FtMessage.TaskbarIcon::class) { _, m ->
                    handleTaskbarIcon(m as FtMessage.TaskbarIcon)
                }
            }
        },
    )

    private val router = SessionFrameRouter()

    init {
        participants.forEach { it.registerRoutes(router) }
    }

    fun dispatch(link: LinkConnection, message: FtMessage) {
        router.dispatch(link, message)
    }

    /** 会话结束统一广播：每个域自己收尾，调用方不再维护清理清单。 */
    fun onSessionDown(reason: SessionCloseReason) {
        for (participant in participants) {
            runCatching { participant.onSessionDown(reason) }
                .onFailure { port.writeLog("会话收尾失败（${reason.userMessage}）: ${it.message}") }
        }
    }

    private fun handleHello(link: LinkConnection, message: FtMessage.Hello) {
        port.writeLog(
            "HELLO: ${message.name} ver=${message.version} caps=0x${Integer.toHexString(message.caps)}",
        )
        if (message.version != ProtocolConsts.PROTOCOL_VERSION) {
            port.writeLog("协议版本不匹配（对端 v${message.version}，本端 v${ProtocolConsts.PROTOCOL_VERSION}）")
            runCatching { link.send(FtMessage.Bye(ProtocolConsts.ByeReason.VERSION_MISMATCH)) }
            runCatching { link.close() }
            return
        }
        chat.setPeer(peerKeyOf(link), message.name)
        val caps = Capabilities.fromMask(message.caps)
        mainHandler.post { port.applyPeerCaps(caps) }
        clipboard.onSessionAttached(message.caps)
        if (caps.folderSync) sync.onConnected(link.kind)
        if (caps.tiles) tile.onConnected() else tile.onDisconnected()
    }

    private fun handlePing(link: LinkConnection, message: FtMessage.Ping) {
        // 协议 §5：PING 自动回显 PONG（PC 端以此测 RTT/局域网心跳）
        try {
            link.send(FtMessage.Pong(message.timestamp))
        } catch (e: Exception) {
            port.writeLog("回 PONG 失败: ${e.message}")
        }
    }

    private fun handleTaskbarSync(message: FtMessage.TaskbarSync) {
        mainHandler.post {
            port.applyTaskbarItems(message.items)
            port.writeLog("TASKBAR_SYNC count=${message.items.size}")
        }
    }

    private fun handleTaskbarIcon(message: FtMessage.TaskbarIcon) {
        when (val r = taskbarIconAssembler.append(
            message.iconId, message.data, message.fin,
        )) {
            is MultipartAssembler.Result.Complete -> mainHandler.post {
                port.writeLog("TASKBAR_ICON id=${message.iconId.take(8)}… bytes=${r.bytes.size}")
                port.dispatchTaskbarIcon(message.iconId, r.bytes)
            }
            MultipartAssembler.Result.Dropped ->
                port.writeLog("TASKBAR_ICON 超限丢弃 id=${message.iconId.take(8)}…")
            MultipartAssembler.Result.Pending -> Unit
        }
    }

    private fun handleTileIcon(message: FtMessage.TileIcon) {
        if (message.error) {
            tileIconAssembler.remove(message.iconId)
            mainHandler.post {
                port.writeLog("TILE_ICON ERROR id=${message.iconId.take(8)}…")
                port.dispatchTileIconError(message.iconId)
            }
        } else {
            when (val r = tileIconAssembler.append(
                message.iconId, message.data, message.fin, message.total,
            )) {
                is MultipartAssembler.Result.Complete -> mainHandler.post {
                    port.writeLog("TILE_ICON id=${message.iconId.take(8)}… bytes=${r.bytes.size}")
                    port.dispatchTileIcon(message.iconId, r.bytes)
                }
                MultipartAssembler.Result.Dropped ->
                    port.writeLog("TILE_ICON 超限/不完整丢弃 id=${message.iconId.take(8)}…")
                MultipartAssembler.Result.Pending -> Unit
            }
        }
    }

    private fun handleFolderThumb(message: FtMessage.FolderThumb) {
        when (val r = folderThumbAssembler.append(
            message.thumbId, message.data, message.fin,
        )) {
            is MultipartAssembler.Result.Complete -> mainHandler.post {
                port.writeLog("FOLDER_THUMB id=${message.thumbId.take(8)}… bytes=${r.bytes.size}")
                port.dispatchFolderThumb(message.thumbId, r.bytes)
            }
            MultipartAssembler.Result.Dropped ->
                port.writeLog("FOLDER_THUMB 超限丢弃 id=${message.thumbId.take(8)}…")
            MultipartAssembler.Result.Pending -> Unit
        }
    }

    private fun peerKeyOf(link: LinkConnection): String =
        "${link.kind.name.lowercase()}:${link.peerLabel}"
}

/** SessionPipeline 回写宿主的最小端口（连接页状态/资源回调）。 */
interface SessionPipelinePort {
    fun writeLog(message: String)
    fun applyPeerCaps(caps: Capabilities)
    fun applyTaskbarItems(items: List<FtMessage.TaskbarApp>)
    fun dispatchLanInfo(message: FtMessage.LanInfo)
    fun dispatchTaskbarIcon(iconId: String, png: ByteArray)
    fun dispatchTileIcon(iconId: String, png: ByteArray)
    fun dispatchTileIconError(iconId: String)
    fun dispatchFolderThumb(thumbId: String, png: ByteArray)
    fun notifyTileSessionReset()
}