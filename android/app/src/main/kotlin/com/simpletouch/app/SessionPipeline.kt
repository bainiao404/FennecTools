package com.simpletouch.app

import android.os.Handler
import com.simpletouch.feature.audio.AudioStreamController
import com.simpletouch.feature.audio.MicStreamController
import com.simpletouch.feature.clipboard.ClipboardController
import com.simpletouch.feature.files.FileTransferController
import com.simpletouch.feature.messages.ChatController
import com.simpletouch.feature.workspace.FolderController
import com.simpletouch.feature.workspace.TileBoardController
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import com.simpletouch.transport.LinkConnection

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
        com.simpletouch.protocol.ProtocolConsts.Taskbar.MAX_ICON_BYTES,
    )
    private val tileIconAssembler = MultipartAssembler(
        com.simpletouch.protocol.ProtocolConsts.Tile.MAX_ICON_BYTES,
    )
    private val folderThumbAssembler = MultipartAssembler(
        com.simpletouch.protocol.ProtocolConsts.Folder.THUMB_MAX_BYTES,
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
                router.on(StMessage.TileSync::class) { _, m -> tile.handleSync(m as StMessage.TileSync) }
                router.on(StMessage.TileResult::class) { _, m -> tile.handleResult(m as StMessage.TileResult) }
                router.on(StMessage.TileIcon::class) { _, m -> handleTileIcon(m as StMessage.TileIcon) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { folder.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    StMessage.FolderSync::class, StMessage.FolderList::class,
                    StMessage.FolderResult::class, StMessage.FolderPreview::class,
                ) { _, m -> folder.handleFrame(m) }
                router.on(StMessage.FolderThumb::class) { _, m ->
                    handleFolderThumb(m as StMessage.FolderThumb)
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
                    StMessage.SyncBeginAck::class, StMessage.SyncManifest::class,
                    StMessage.SyncHash::class, StMessage.SyncOpResult::class,
                    StMessage.SyncPullBegin::class, StMessage.SyncFileAccept::class,
                    StMessage.SyncFileData::class, StMessage.SyncFileResult::class,
                    StMessage.SyncEnd::class, StMessage.SyncCancel::class,
                    StMessage.SyncChanged::class,
                ) { _, m -> sync.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { clipboard.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    StMessage.ClipboardTableSnapshot::class,
                    StMessage.ClipboardTableDelta::class,
                    StMessage.ClipboardTableItemRequest::class,
                    StMessage.ClipboardTableItem::class,
                    StMessage.ClipboardTableItemAck::class,
                    StMessage.ClipboardTableOp::class,
                    StMessage.ClipboardTableResult::class,
                    StMessage.ClipboardPasteByEntry::class,
                    StMessage.ClipboardPasteResult::class,
                    StMessage.ClipboardApplyEntry::class,
                    StMessage.ClipboardApplyResult::class,
                    StMessage.ClipboardApplyContent::class,
                    StMessage.ClipboardContentResult::class,
                    StMessage.ClipboardTableImport::class,
                    StMessage.ClipboardTableImportResult::class,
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
                    StMessage.MsgText::class, StMessage.MsgDelivered::class,
                    StMessage.MsgTyping::class,
                ) { _, m -> chat.handleFrame(m) }
                router.on(
                    StMessage.MsgFileOffer::class, StMessage.MsgFileAccept::class,
                    StMessage.MsgFileData::class, StMessage.MsgFileCancel::class,
                    StMessage.MsgFileResult::class,
                ) { _, m -> chat.attachments.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { audio.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(
                    StMessage.AudioCfg::class, StMessage.AudioData::class,
                    StMessage.AudioStop::class,
                ) { _, m -> audio.handleFrame(m) }
            }
        },
        object : SessionParticipant {
            override fun onSessionDown(reason: SessionCloseReason) { mic.onDisconnected() }

            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(StMessage.MicStat::class, StMessage.MicStop::class) { _, m ->
                    mic.handleFrame(m)
                }
            }
        },
        object : SessionParticipant {
            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(StMessage.Hello::class) { link, m -> handleHello(link, m as StMessage.Hello) }
                router.on(StMessage.Ready::class) { _, _ -> port.writeLog("PC READY（注入器就绪）") }
                router.on(StMessage.Ping::class) { link, m -> handlePing(link, m as StMessage.Ping) }
                router.on(StMessage.Bye::class) { _, m ->
                    port.writeLog("PC 优雅断开 (reason=${(m as StMessage.Bye).reason})")
                }
                router.on(StMessage.LanInfo::class) { _, m ->
                    port.dispatchLanInfo(m as StMessage.LanInfo)
                }
            }
        },
        object : SessionParticipant {
            override fun registerRoutes(router: SessionFrameRouter) {
                router.on(StMessage.TaskbarSync::class) { _, m ->
                    handleTaskbarSync(m as StMessage.TaskbarSync)
                }
                router.on(StMessage.TaskbarIcon::class) { _, m ->
                    handleTaskbarIcon(m as StMessage.TaskbarIcon)
                }
            }
        },
    )

    private val router = SessionFrameRouter()

    init {
        participants.forEach { it.registerRoutes(router) }
    }

    fun dispatch(link: LinkConnection, message: StMessage) {
        router.dispatch(link, message)
    }

    /** 会话结束统一广播：每个域自己收尾，调用方不再维护清理清单。 */
    fun onSessionDown(reason: SessionCloseReason) {
        for (participant in participants) {
            runCatching { participant.onSessionDown(reason) }
                .onFailure { port.writeLog("会话收尾失败（${reason.userMessage}）: ${it.message}") }
        }
    }

    private fun handleHello(link: LinkConnection, message: StMessage.Hello) {
        port.writeLog(
            "HELLO: ${message.name} ver=${message.version} caps=0x${Integer.toHexString(message.caps)}",
        )
        if (message.version != ProtocolConsts.PROTOCOL_VERSION) {
            port.writeLog("协议版本不匹配（对端 v${message.version}，本端 v${ProtocolConsts.PROTOCOL_VERSION}）")
            runCatching { link.send(StMessage.Bye(ProtocolConsts.ByeReason.VERSION_MISMATCH)) }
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

    private fun handlePing(link: LinkConnection, message: StMessage.Ping) {
        // 协议 §5：PING 自动回显 PONG（PC 端以此测 RTT/局域网心跳）
        try {
            link.send(StMessage.Pong(message.timestamp))
        } catch (e: Exception) {
            port.writeLog("回 PONG 失败: ${e.message}")
        }
    }

    private fun handleTaskbarSync(message: StMessage.TaskbarSync) {
        mainHandler.post {
            port.applyTaskbarItems(message.items)
            port.writeLog("TASKBAR_SYNC count=${message.items.size}")
        }
    }

    private fun handleTaskbarIcon(message: StMessage.TaskbarIcon) {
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

    private fun handleTileIcon(message: StMessage.TileIcon) {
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

    private fun handleFolderThumb(message: StMessage.FolderThumb) {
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
    fun applyTaskbarItems(items: List<StMessage.TaskbarApp>)
    fun dispatchLanInfo(message: StMessage.LanInfo)
    fun dispatchTaskbarIcon(iconId: String, png: ByteArray)
    fun dispatchTileIcon(iconId: String, png: ByteArray)
    fun dispatchTileIconError(iconId: String)
    fun dispatchFolderThumb(thumbId: String, png: ByteArray)
    fun notifyTileSessionReset()
}