package com.simpletouch.app

import android.bluetooth.BluetoothManager
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.bluetooth.RfcommServer
import com.simpletouch.feature.keyboard.KeyboardChannelHolder
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import com.simpletouch.transport.LinkConnection
import com.simpletouch.transport.LinkInputChannel
import com.simpletouch.transport.LinkKind
import com.simpletouch.transport.LinkListener
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * M0 会话控制器：启动 RFCOMM 监听 → 双向 HELLO → 自动回 PONG（PC 端测 RTT）。
 * M4：serverSocket 常驻——会话断开后自动继续监听等 PC 退避重连，仅用户点「停止监听」才关闭。
 * 状态用 Compose State 托管，回调统一经主线程 Handler 切换。
 */
class SessionController(context: Context) {

    val status = mutableStateOf("未启动")
    val listening = mutableStateOf(false)
    val logs = mutableStateListOf<String>()

    /** 已建立会话时可用的事件通道（触摸板等特征层的唯一发送入口）。 */
    val channel = mutableStateOf<LinkInputChannel?>(null)

    /** 当前连接通道（0.37.0 P5：局域网/蓝牙；UI 展示与手动切换）。 */
    val transport = mutableStateOf<LinkKind?>(null)

    /** 本端观察到的会话建立时刻（0.32.0 连接页展示已连接时长；断线/停止清空）。 */
    val connectedAtMs = mutableStateOf<Long?>(null)

    /** 蓝牙优先窗口（0.37.0 P5）：此时间戳前拒绝 PC 的 RFCOMM 接入（局域网优先尝试中）。 */
    @Volatile
    var lanDeferUntil: Long = 0L

    /** 活动链路断开（非用户停止）：LAN 断线触发同方式重试，BT 断线等待 PC。 */
    var onActiveLinkLost: ((LinkKind) -> Unit)? = null

    /** 连接通道变化（null/蓝牙/局域网；LanController 更新 lastTransport/兜底状态）。 */
    var onTransportChanged: ((LinkKind?) -> Unit)? = null

    /** PC 端能力（HELLO.caps）——快捷键面板按此门控；未握手时全 false=按钮禁用。 */
    val peerCaps = mutableStateOf(Capabilities(textInject = false, clipboard = false, macros = false, consumer = false))

    /** PC → 手机方向推送的最新剪贴板内容（0.30.0 起由 [clipboard] 控制器维护；「文本」页仍读这里）。 */
    val latestPcClipboard: String?
        get() = clipboard.latestPcClipboard.value

    /**
     * PC 任务栏快照（0.24.0，TaskbarSync **全量快照语义**整体替换；断线清空=组件渲染「未连接」）。
     * 图标 PNG 经 [onTaskbarIcon] 回调交付 TaskbarIconStore（分帧累积到 FIN）。
     */
    val taskbarItems = mutableStateOf<List<StMessage.TaskbarApp>>(emptyList())

    /** 状态文本变更回调（ConnectionService 刷新通知用；在状态赋值线程触发）。 */
    var onStatusChanged: ((String) -> Unit)? = null

    /** 任务栏图标到货回调（0.24.0，app 装配层接 TaskbarIconStore.onIconReceived）。 */
    var onTaskbarIcon: ((iconId: String, png: ByteArray) -> Unit)? = null

    /** 磁贴图标/图片到货回调（0.42.0，app 装配层接 TileIconStore.onIconReceived）。 */
    var onTileIcon: ((iconId: String, png: ByteArray) -> Unit)? = null

    /** 磁贴图标 ERROR 回执（0.42.0，本会话不再重试该 id）。 */
    var onTileIconError: ((iconId: String) -> Unit)? = null

    /** 链路断开/切换：允许重连后重新拉取此前失败的磁贴图标。 */
    var onTileSessionReset: (() -> Unit)? = null

    /** 文件夹缩略图到货回调（0.36.0，app 装配层接 FolderThumbStore.onThumbReceived）。 */
    var onFolderThumb: ((thumbId: String, png: ByteArray) -> Unit)? = null

    /** 0.37.0 局域网端点信息（PC 在蓝牙会话内下发 LAN_INFO；由 LanController 处理）。 */
    var onLanInfo: ((StMessage.LanInfo) -> Unit)? = null

    private val mainHandler = Handler(Looper.getMainLooper())
    private val timeFormat = SimpleDateFormat("HH:mm:ss", Locale.US)
    private val adapter = (context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter
    private var btServer: RfcommServer? = null

    /** 当前活动链路（0.37.0 P5：蓝牙/局域网共用，单会话不变量）。 */
    @Volatile
    private var activeLink: LinkConnection? = null

    fun hasActiveLink(): Boolean = activeLink != null

    /** 共享链路监听（RFCOMM Server 与 LanClient 共用；[LinkKind] 区分来源）。 */
    val linkListener: LinkListener = object : LinkListener {

        @Synchronized
        override fun onLinkEstablished(link: LinkConnection): Boolean {
            if (link.kind == LinkKind.BLUETOOTH) {
                val now = System.currentTimeMillis()
                if (now < lanDeferUntil) {
                    log("拒绝蓝牙链路：局域网优先窗口剩余 ${lanDeferUntil - now}ms")
                    return false
                }
                if (activeLink != null) {
                    log("拒绝并发链路: ${link.peerLabel}")
                    return false
                }
            }

            val old = activeLink
            if (old != null && old !== link) {
                // 切换会话：旧链路的业务状态立即收尾（音频/麦克风/文件/文件夹/剪贴板）
                taskbarIconBuffers.clear()
                tileIconBuffers.clear()
                tile.onDisconnected()
                onTileSessionReset?.invoke()
                folderThumbBuffers.clear()
                folder.onDisconnected()
                clipboard.onDisconnected()
                fileTransfers.abort("切换连接通道")
                chat.onDisconnected()
                audio.onDisconnected()
                mic.onDisconnected()
                if (old.kind == LinkKind.BLUETOOTH) {
                    log("局域网链路接入，切换蓝牙 → 局域网")
                    // PC 会发 BYE(5)；2s 未关闭则本地兜底关闭（旧 link 关闭不清新会话）
                    mainHandler.postDelayed({
                        if (activeLink !== old) runCatching { old.close() }
                    }, 2_000L)
                } else {
                    log("局域网链路替换旧局域网连接")
                }
            }

            val label = if (link.kind == LinkKind.LAN) "局域网" else "PC"
            log("$label 已连接: ${link.peerLabel}")
            listenRetryAttempt = 0
            activeLink = link
            // 状态行只放设备名（LAN peerLabel 含 ip:port，完整地址留在运行日志）
            setStatus("已连接: ${link.peerLabel.substringBefore(" (")}")
            sendHello(link)
            val ch = LinkInputChannel(
                link,
                Capabilities(textInject = false, clipboard = false, macros = false, consumer = false),
            )
            val now = System.currentTimeMillis()
            mainHandler.post {
                channel.value = ch
                connectedAtMs.value = now
                transport.value = link.kind
                KeyboardChannelHolder.channel = ch
                onTransportChanged?.invoke(link.kind)
            }
            // 新链路接管后再关闭旧链路（避免旧 onLinkClosed 误清状态）
            if (old != null && old !== link && old.kind == LinkKind.LAN) {
                runCatching { old.close() }
            }
            return true
        }

        override fun onFrame(link: LinkConnection, seq: Int, message: StMessage) {
            if (activeLink !== link) {
                if (message is StMessage.Bye && message.reason == ProtocolConsts.ByeReason.TRANSPORT_SWITCH) {
                    log("PC 切换通道（BYE reason=5，旧链路关闭）")
                }
                return
            }
            when (message) {
                is StMessage.Hello -> {
                    log("HELLO: ${message.name} ver=${message.version} caps=0x${Integer.toHexString(message.caps)}")
                    chat.setPeer(peerKeyOf(link), message.name)
                    val caps = Capabilities.fromMask(message.caps)
                    mainHandler.post {
                        peerCaps.value = caps
                        KeyboardChannelHolder.caps = caps
                    }
                    if (caps.folderSync) sync.onConnected(link.kind)
                    if (caps.tiles) tile.onConnected() else tile.onDisconnected()
                }
                is StMessage.Ready -> log("PC READY（注入器就绪）")
                is StMessage.Ping -> {
                    // 协议 §5：PING 自动回显 PONG（PC 端以此测 RTT/局域网心跳）
                    try {
                        link.send(StMessage.Pong(message.timestamp))
                    } catch (e: Exception) {
                        log("回 PONG 失败: ${e.message}")
                    }
                }
                is StMessage.ClipboardSet, is StMessage.ClipboardImage -> clipboard.handleFrame(message)
                is StMessage.MsgText, is StMessage.MsgDelivered, is StMessage.MsgTyping ->
                    chat.handleFrame(message)
                is StMessage.MsgFileOffer, is StMessage.MsgFileAccept, is StMessage.MsgFileData,
                is StMessage.MsgFileCancel, is StMessage.MsgFileResult,
                -> chat.attachments.handleFrame(message)
                is StMessage.AudioCfg, is StMessage.AudioData, is StMessage.AudioStop ->
                    audio.handleFrame(message)
                is StMessage.AudioReq, is StMessage.AudioStat -> Unit // 仅手机→PC 方向
                is StMessage.MicStat, is StMessage.MicStop -> mic.handleFrame(message)
                is StMessage.MicReq, is StMessage.MicCfg, is StMessage.MicData -> Unit // 仅手机→PC 方向
                is StMessage.TaskbarSync -> {
                    mainHandler.post {
                        taskbarItems.value = message.items
                        log("TASKBAR_SYNC count=${message.items.size}")
                    }
                }
                is StMessage.TaskbarIcon -> {
                    val buffer = taskbarIconBuffers.getOrPut(message.iconId) { java.io.ByteArrayOutputStream() }
                    buffer.write(message.data)
                    if (message.fin) {
                        taskbarIconBuffers.remove(message.iconId)
                        val png = buffer.toByteArray()
                        mainHandler.post {
                            log("TASKBAR_ICON id=${message.iconId.take(8)}… bytes=${png.size}")
                            onTaskbarIcon?.invoke(message.iconId, png)
                        }
                    }
                }
                is StMessage.TaskbarAction, is StMessage.TaskbarIconRequest -> Unit // 仅手机→PC 方向
                is StMessage.TileSync -> tile.handleSync(message)
                is StMessage.TileResult -> tile.handleResult(message)
                is StMessage.TileIcon -> {
                    if (message.error) {
                        tileIconBuffers.remove(message.iconId)
                        mainHandler.post {
                            log("TILE_ICON ERROR id=${message.iconId.take(8)}…")
                            onTileIconError?.invoke(message.iconId)
                        }
                    } else {
                        val buffer = tileIconBuffers.getOrPut(message.iconId) {
                            java.io.ByteArrayOutputStream()
                        }
                        if (message.total > ProtocolConsts.Tile.MAX_ICON_BYTES ||
                            buffer.size() + message.data.size > message.total
                        ) {
                            tileIconBuffers.remove(message.iconId)
                            log("TILE_ICON 超限丢弃 id=${message.iconId.take(8)}…")
                        } else {
                            buffer.write(message.data)
                            if (message.fin && buffer.size() == message.total) {
                                tileIconBuffers.remove(message.iconId)
                                val png = buffer.toByteArray()
                                mainHandler.post {
                                    log("TILE_ICON id=${message.iconId.take(8)}… bytes=${png.size}")
                                    onTileIcon?.invoke(message.iconId, png)
                                }
                            }
                        }
                    }
                }
                is StMessage.TileAction, is StMessage.TileIconRequest -> Unit // 仅手机→PC 方向
                is StMessage.FolderSync, is StMessage.FolderList, is StMessage.FolderResult,
                is StMessage.FolderPreview -> folder.handleFrame(message)
                is StMessage.SyncBeginAck, is StMessage.SyncManifest, is StMessage.SyncHash,
                is StMessage.SyncOpResult, is StMessage.SyncPullBegin, is StMessage.SyncFileAccept,
                is StMessage.SyncFileData, is StMessage.SyncFileResult, is StMessage.SyncEnd,
                is StMessage.SyncCancel, is StMessage.SyncChanged -> sync.handleFrame(message)
                is StMessage.SyncBegin, is StMessage.SyncHashRequest, is StMessage.SyncMkdir,
                is StMessage.SyncDelete, is StMessage.SyncPullRequest, is StMessage.SyncPushBegin -> Unit
                is StMessage.FolderThumb -> {
                    val buffer = folderThumbBuffers.getOrPut(message.thumbId) { java.io.ByteArrayOutputStream() }
                    if (buffer.size() + message.data.size > ProtocolConsts.Folder.THUMB_MAX_BYTES) {
                        folderThumbBuffers.remove(message.thumbId)
                        log("FOLDER_THUMB 超限丢弃 id=${message.thumbId.take(8)}…")
                    } else {
                        buffer.write(message.data)
                        if (message.fin) {
                            folderThumbBuffers.remove(message.thumbId)
                            val png = buffer.toByteArray()
                            mainHandler.post {
                                log("FOLDER_THUMB id=${message.thumbId.take(8)}… bytes=${png.size}")
                                onFolderThumb?.invoke(message.thumbId, png)
                            }
                        }
                    }
                }
                is StMessage.FolderListRequest, is StMessage.FolderAction,
                is StMessage.FolderThumbRequest, is StMessage.FolderPreviewRequest -> Unit // 仅手机→PC 方向
                is StMessage.ClipboardImageAck -> Unit // 仅手机→PC 方向（本侧发送）
                is StMessage.ClipboardPaste -> Unit // 仅手机→PC 方向（本侧发送）
                is StMessage.ClipboardPasteAck -> clipboard.handleFrame(message)
                is StMessage.LanInfo -> onLanInfo?.invoke(message)
                is StMessage.LanInfoRequest -> Unit // 仅手机→PC 方向（本侧发送）
                is StMessage.Bye -> log("PC 优雅断开 (reason=${message.reason})")
                is StMessage.Unknown -> Unit
                else -> Unit
            }
        }

        override fun onLinkClosed(link: LinkConnection, error: Exception?) {
            if (activeLink !== link) {
                log("旧链路关闭（已切换）: ${error?.message ?: "对端正常关闭"}")
                return
            }
            log("连接断开: ${error?.message ?: "对端正常关闭"}")
            // 半包残留清理，防止跨会话污染
            taskbarIconBuffers.clear()
                tileIconBuffers.clear()
                tile.onDisconnected()
                onTileSessionReset?.invoke()
            folderThumbBuffers.clear()
            folder.onDisconnected()
            sync.onDisconnected()
            clipboard.onDisconnected()
            fileTransfers.abort("连接断开")
            chat.onDisconnected()
            audio.onDisconnected()
            mic.onDisconnected()
            val kind = link.kind
            mainHandler.post {
                if (activeLink === link) {
                    channel.value?.close()
                    channel.value = null
                    activeLink = null
                    connectedAtMs.value = null
                    transport.value = null
                    KeyboardChannelHolder.channel = null
                    taskbarItems.value = emptyList()
                    onTransportChanged?.invoke(null)
                    if (listening.value) {
                        val suffix = if (kind == LinkKind.LAN) "等待局域网重连…" else "等待 PC 重连…"
                        setStatus("连接断开，$suffix")
                        onActiveLinkLost?.invoke(kind)
                    }
                }
            }
            if (!listening.value) return
        }

        override fun onTransportFailed(kind: LinkKind, error: Exception) {
            log("${kind.name} 监听失败: ${error.message}")
            if (kind != LinkKind.BLUETOOTH) return
            if (!listening.value) {
                setStatus("监听失败")
                btServer = null
                return
            }
            scheduleRelisten()
        }
    }

    /** 0.40.0 消息中心（Repository + 文本服务 + 共享附件引擎）。 */
    val chat = ChatController(
        context.applicationContext,
        send = { message -> fileSend(message) },
        log = { message -> log(message) },
        mainHandler = mainHandler,
    )

    /** 旧文件互传页适配层（共享 chat.attachments，仅映射非聊天事件）。 */
    val fileTransfers = FileTransferController(
        chat.attachments,
        mainHandler,
        log = { message -> log(message) },
    )

    /** 0.26.0 音频镜像控制器（同背压路径；接收在 BT 读线程，播放管线自托管单线程）。 */
    val audio = AudioStreamController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> audioSend(msg) },
    )

    /** 0.33.0 手机麦克风输入控制器（采集/编码/阻塞发送自托管单线程；MIC_STAT/STOP 在 BT 读线程翻转）。 */
    val mic = MicStreamController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> micSend(msg) },
    )

    /** 0.30.0 剪贴板同步控制器（文本+图片；ACK 直走 RfcommServer 阻塞写）。
     *  0.31.0：canPaste 门控 = 链路已建立且 PC 声明 caps.CLIPBOARD_PASTE（仅在主线程调用）。 */
    val clipboard = ClipboardController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> clipboardSend(msg) },
        canPaste = { channel.value != null && peerCaps.value.clipboardPaste },
    )

    /** 0.36.0 PC 共享文件夹控制器（FOLDER_*；目录列表/动作/预览状态，缩略图分帧另存回调）。 */
    val folder = FolderController(
        mainHandler = mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> folderSend(msg) },
    )

    /** 0.42.0 PC 磁贴板控制器（TILE_SYNC/ACTION/RESULT/ICON；内容只读）。 */
    val tile = TileBoardController(log = { msg -> log(msg) })

    /** 0.41.0 文件夹自动同步控制器（SYNC_*；SAF/Room/计划在单线程 worker）。 */
    val sync = SyncController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> syncSend(msg) },
        linkKind = { transport.value },
    )

    /** 监听重试计数（连接成功归零；驱动 2s×n 封顶 15s 的重听退避）。 */
    private var listenRetryAttempt = 0

    /** TASKBAR_ICON 分帧累积缓冲（0.24.0：按 iconId 分组防多图标交错；仅读循环线程访问）。 */
    private val taskbarIconBuffers = HashMap<String, java.io.ByteArrayOutputStream>()

    /** TILE_ICON 分帧累积缓冲（0.42.0：按 iconId 分组 + total/总量校验；仅读循环线程访问）。 */
    private val tileIconBuffers = HashMap<String, java.io.ByteArrayOutputStream>()

    /** FOLDER_THUMB 分帧累积缓冲（0.36.0：按 thumbId 分组；仅读循环线程访问）。 */
    private val folderThumbBuffers = HashMap<String, java.io.ByteArrayOutputStream>()

    private fun log(message: String) = mainHandler.post {
        logs.add("${timeFormat.format(Date())}  $message")
        while (logs.size > 200) logs.removeAt(0)
    }

    /** 统一状态出口：更新 UI 状态 + 通知前台服务刷新文案。 */
    private fun setStatus(text: String) {
        status.value = text
        onStatusChanged?.invoke(text)
    }

    /** 会话稳定标识：传输类型 + 对端展示名（PC 侧用自己的 bt:/lan: 键，双方各自本地唯一）。 */
    private fun peerKeyOf(link: LinkConnection): String =
        "${link.kind.name.lowercase()}:${link.peerLabel}"

    /** 文件互传发送出口（链路为空或写入异常都返回 false，调用方按链路断开处理）。 */
    private fun fileSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("MSG_FILE 消息发送失败: ${e.message}")
            false
        }
    }

    /** 音频镜像发送出口（AUDIO_REQ/STAT；同 fileSend 直调阻塞写语义）。 */
    private fun audioSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("AUDIO 消息发送失败: ${e.message}")
            false
        }
    }

    /** 麦克风发送出口（MIC_REQ/CFG/DATA；阻塞写在采集线程=天然背压）。 */
    private fun micSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("MIC 消息发送失败: ${e.message}")
            false
        }
    }

    /** 剪贴板发送出口（0.30.0：CLIPBOARD_IMAGE_ACK；同 fileSend 直调阻塞写语义）。 */
    private fun clipboardSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("CLIPBOARD 消息发送失败: ${e.message}")
            false
        }
    }

    /**
     * 文件夹请求出口（0.36.0：LIST_REQ/ACTION/THUMB_REQ/PREVIEW_REQ）。
     *
     * FolderController 由 Compose 点击/组合驱动，调用线程是主线程；局域网 Socket 写会触发
     * NetworkOnMainThreadException。这里统一投递到单线程发送器（保序），真实写失败由
     * FolderController 的 8s 超时兜底。
     */
    private val folderSender = java.util.concurrent.Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "simpletouch-folder-send").apply { isDaemon = true }
    }

    /** 同步发送出口（SYNC_*；单线程保序，SAF/Room 在 worker，不占主线程）。 */
    private val syncSender = java.util.concurrent.Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "simpletouch-sync-send").apply { isDaemon = true }
    }

    private fun syncSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            syncSender.execute {
                try {
                    link.send(message)
                } catch (e: Exception) {
                    log("SYNC 消息发送失败: ${e.javaClass.simpleName}: ${e.message}")
                }
            }
            true
        } catch (e: java.util.concurrent.RejectedExecutionException) {
            false
        }
    }

    private fun folderSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            folderSender.execute {
                try {
                    link.send(message)
                } catch (e: Exception) {
                    log("FOLDER 消息发送失败: ${e.javaClass.simpleName}: ${e.message}")
                    android.util.Log.e("SimpleTouch", "FOLDER send failed", e)
                }
            }
            true
        } catch (e: java.util.concurrent.RejectedExecutionException) {
            false
        }
    }

    fun onPermissionDenied() {
        setStatus("蓝牙权限被拒绝，无法监听")
    }

    /** 0.37.0：向当前链路发送控制消息（LAN_INFO_REQ 等；非输入事件通道）。 */
    fun sendControl(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("控制消息发送失败: ${e.message}")
            false
        }
    }

    /** 0.37.0：供 LanController 追加运行日志。 */
    fun addLog(message: String) = log(message)

    fun start() {
        if (btServer != null) return
        listenRetryAttempt = 0
        listening.value = true
        startListening()
    }

    /** 建 RFCOMM 监听；蓝牙不可用或监听失败时自动退避重试（蓝牙开关切换/适配器异常的正式解）。 */
    private fun startListening() {
        if (btServer != null) return
        if (adapter == null || !adapter.isEnabled) {
            setStatus("蓝牙不可用，待蓝牙就绪后自动重试…")
            scheduleRelisten()
            return
        }
        // 仅在无活动链路时清空对端能力：启动蓝牙监听不得抹掉已建立的 LAN 会话能力
        // （HELLO 之后才建立任何链路前的能力未知状态由各链路 onFrame(Hello) 覆盖）。
        if (!hasActiveLink() && transport.value == null) {
            setStatus("监听中…等待 PC 连接")
            peerCaps.value = Capabilities(textInject = false, clipboard = false, macros = false, consumer = false)
        }

        val s = RfcommServer(adapter, linkListener)
        btServer = s
        s.start()
    }

    /** 监听退避重试：2s×次数，15s 封顶；用户停止（listening=false）后不再触发。 */
    private fun scheduleRelisten() {
        btServer = null
        listenRetryAttempt++
        val delayMs = minOf(2000L * listenRetryAttempt, 15_000L)
        mainHandler.postDelayed({
            if (listening.value && btServer == null) {
                log("第 $listenRetryAttempt 次尝试重新监听…")
                startListening()
            }
        }, delayMs)
    }

    /**
     * 协议 §5：双方各自立即发 HELLO。caps=ATTACHMENT|AUDIO|CLIPBOARD_IMAGE：手机端 0.8.0 起具备文件互传能力、
     * 0.26.0 起具备音频镜像播放能力（MediaCodec AAC 全设备标配）、
     * 0.30.0 起具备剪贴板图片接收能力（BitmapFactory 全设备标配）——PC 端据此决定是否推图；
     * 0.31.0 起具备快捷粘贴发起能力（CLIPBOARD_PASTE，声明自身角色，供 PC 端展示）；
     * 0.33.0 起具备麦克风采集/编码能力（MIC，MediaCodec AAC 编码全设备标配；运行时权限另门控）；
     * 0.40.0 起进入协议 v2.0：ATTACHMENT（MSG_FILE_*）+ CHAT（MSG_TEXT/DELIVERED）。
     */
    private fun sendHello(link: LinkConnection) {
        try {
            link.send(
                StMessage.Hello(
                    ProtocolConsts.PROTOCOL_VERSION,
                    caps = ProtocolConsts.CapsBits.ATTACHMENT or ProtocolConsts.CapsBits.AUDIO or
                        ProtocolConsts.CapsBits.CLIPBOARD_IMAGE or ProtocolConsts.CapsBits.CLIPBOARD_PASTE or
                        ProtocolConsts.CapsBits.MIC or ProtocolConsts.CapsBits.FOLDER or
                        ProtocolConsts.CapsBits.LAN or ProtocolConsts.CapsBits.CHAT or
                        ProtocolConsts.CapsBits.FOLDER_SYNC or ProtocolConsts.CapsBits.TILES,
                    name = Build.MODEL ?: "Android",
                ),
            )
        } catch (e: Exception) {
            log("发送 HELLO 失败: ${e.message}")
        }
    }

    fun stop() {
        // 先落最终状态再关监听：onLinkClosed 回调据此区分「用户停止」与「意外断开」
        listening.value = false
        lanDeferUntil = 0L
        setStatus("已停止")
        fileTransfers.abort("已停止")
        chat.onDisconnected()
        folder.onDisconnected()
        sync.onDisconnected()
        folderThumbBuffers.clear()
        taskbarIconBuffers.clear()
                tileIconBuffers.clear()
                tile.onDisconnected()
                onTileSessionReset?.invoke()
        channel.value?.close()
        channel.value = null
        connectedAtMs.value = null
        transport.value = null
        KeyboardChannelHolder.channel = null
        activeLink?.close()
        activeLink = null
        btServer?.close()
        btServer = null
        onTransportChanged?.invoke(null)
    }
}
