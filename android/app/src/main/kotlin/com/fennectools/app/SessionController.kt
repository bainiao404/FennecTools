package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.bluetooth.BluetoothManager
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.fennectools.core.bluetooth.RfcommServer
import com.fennectools.core.audio.AudioStreamController
import com.fennectools.core.audio.MicStreamController
import com.fennectools.core.clipboard.ClipboardController
import com.fennectools.core.chat.FileTransferController
import com.fennectools.core.transport.KeyboardLinkState
import com.fennectools.core.chat.ChatController
import com.fennectools.core.workspace.FolderController
import com.fennectools.core.workspace.TileBoardController
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkInputChannel
import com.fennectools.core.transport.LinkKind
import com.fennectools.core.transport.LinkListener
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * M0 会话控制器：启动 RFCOMM 监听 → 双向 HELLO → 自动回 PONG（PC 端测 RTT）。
 * M4：serverSocket 常驻——会话断开后自动继续监听等 PC 退避重连，仅用户点「停止监听」才关闭。
 * 状态用 Compose State 托管，回调统一经主线程 Handler 切换。
 */
class SessionController(context: Context) : SessionPipelinePort {

    /** Process-level link view consumed by the IME through KeyboardLinkProvider. */
    val keyboardLink = KeyboardLinkState()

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
    val taskbarItems = mutableStateOf<List<FtMessage.TaskbarApp>>(emptyList())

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
    var onLanInfo: ((FtMessage.LanInfo) -> Unit)? = null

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
                when (LanPriorityPolicy.evaluate(now, lanDeferUntil, activeLink != null)) {
                    BluetoothAccept.DEFERRED_BY_LAN -> {
                        log("拒绝蓝牙链路：局域网优先窗口剩余 ${lanDeferUntil - now}ms")
                        return false
                    }
                    BluetoothAccept.BUSY -> {
                        log("拒绝并发链路: ${link.peerLabel}")
                        return false
                    }
                    BluetoothAccept.ACCEPT -> Unit
                }
            }

            val old = activeLink
            if (old != null && old !== link) {
                // 切换会话：旧链路的业务状态统一收尾（participants 一处注册）
                pipeline.onSessionDown(SessionCloseReason.TRANSPORT_SWITCH)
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
                keyboardLink.channel = ch
                onTransportChanged?.invoke(link.kind)
            }
            // 新链路接管后再关闭旧链路（避免旧 onLinkClosed 误清状态）
            if (old != null && old !== link && old.kind == LinkKind.LAN) {
                runCatching { old.close() }
            }
            return true
        }

        override fun onFrame(link: LinkConnection, seq: Int, message: FtMessage) {
            if (activeLink !== link) {
                if (message is FtMessage.Bye && message.reason == ProtocolConsts.ByeReason.TRANSPORT_SWITCH) {
                    log("PC 切换通道（BYE reason=5，旧链路关闭）")
                }
                return
            }
            // S1：类型分发走注册表；未注册类型（含仅手机→PC 方向/Unknown）显式忽略。
            pipeline.dispatch(link, message)
        }

        override fun onLinkClosed(link: LinkConnection, error: Exception?) {
            if (activeLink !== link) {
                log("旧链路关闭（已切换）: ${error?.message ?: "对端正常关闭"}")
                return
            }
            log("连接断开: ${error?.message ?: "对端正常关闭"}")
            // 业务域统一收尾（participants 一处注册，含分帧缓冲清理）
            pipeline.onSessionDown(SessionCloseReason.LINK_LOST)
            val kind = link.kind
            mainHandler.post {
                if (activeLink === link) {
                    closeInputChannel()
                    channel.value = null
                    activeLink = null
                    connectedAtMs.value = null
                    transport.value = null
                    keyboardLink.channel = null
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

    /** S1：全会话唯一发送出口（直写/保序队列策略集中于此）。 */
    private val sender = SessionFrameSender({ activeLink }, { message -> log(message) })

    /** 0.40.0 消息中心（Repository + 文本服务 + 共享附件引擎）。 */
    val chat = ChatController(
        context.applicationContext,
        send = { message -> sender.send(message) },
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
        send = { msg -> sender.send(msg) },
    )

    /** 0.33.0 手机麦克风输入控制器（采集/编码/阻塞发送自托管单线程；MIC_STAT/STOP 在 BT 读线程翻转）。 */
    val mic = MicStreamController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> sender.send(msg) },
    )

    /** 0.30.0 剪贴板同步控制器（文本+图片；ACK 直走 RfcommServer 阻塞写）。
     *  0.31.0：canPaste 门控 = 链路已建立且 PC 声明 caps.CLIPBOARD_PASTE（仅在主线程调用）。 */
    val clipboard = ClipboardController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> sender.send(msg, SessionFrameSender.Queue.CLIPBOARD) },
        canPaste = { channel.value != null && peerCaps.value.clipboardTables },
    )

    /** 0.36.0 PC 共享文件夹控制器（FOLDER_*；目录列表/动作/预览状态，缩略图分帧另存回调）。 */
    val folder = FolderController(
        mainHandler = mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> sender.send(msg, SessionFrameSender.Queue.FOLDER) },
    )

    /** 0.42.0 PC 磁贴板控制器（TILE_SYNC/ACTION/RESULT/ICON；内容只读）。 */
    val tile = TileBoardController(log = { msg -> log(msg) })

    /** 0.41.0 文件夹自动同步控制器（SYNC_*；SAF/Room/计划在单线程 worker）。 */
    val sync = SyncController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> sender.send(msg, SessionFrameSender.Queue.SYNC) },
        linkKind = { transport.value },
    )

    /** 监听重试计数（连接成功归零；驱动 2s×n 封顶 15s 的重听退避）。 */
    private var listenRetryAttempt = 0

    // S3：帧路由/参与者/会话信号迁至 SessionPipeline（本类只保留链路生命周期与端口实现）
    private val pipeline by lazy {
        SessionPipeline(
            chat, fileTransfers, audio, mic, clipboard, folder, sync, tile, mainHandler, this,
        )
    }

    /** 关闭输入通道；队列满丢过事件时留一条诊断日志（链路严重阻塞）。 */
    private fun closeInputChannel() {
        channel.value?.let { ch ->
            if (ch.droppedEventCount > 0) {
                log("输入队列阻塞，丢弃 ${ch.droppedEventCount} 个事件")
            }
            ch.close()
        }
    }

    private fun log(message: String) = mainHandler.post {
        logs.add("${timeFormat.format(Date())}  $message")
        while (logs.size > 200) logs.removeAt(0)
    }

    // ---------------- SessionPipelinePort：宿主状态/资源回调 ----------------

    override fun writeLog(message: String) {
        log(message)
    }

    override fun applyPeerCaps(caps: Capabilities) {
        peerCaps.value = caps
        keyboardLink.caps = caps
    }

    override fun applyTaskbarItems(items: List<FtMessage.TaskbarApp>) {
        taskbarItems.value = items
    }

    override fun dispatchLanInfo(message: FtMessage.LanInfo) {
        onLanInfo?.invoke(message)
    }

    override fun dispatchTaskbarIcon(iconId: String, png: ByteArray) {
        onTaskbarIcon?.invoke(iconId, png)
    }

    override fun dispatchTileIcon(iconId: String, png: ByteArray) {
        onTileIcon?.invoke(iconId, png)
    }

    override fun dispatchTileIconError(iconId: String) {
        onTileIconError?.invoke(iconId)
    }

    override fun dispatchFolderThumb(thumbId: String, png: ByteArray) {
        onFolderThumb?.invoke(thumbId, png)
    }

    override fun notifyTileSessionReset() {
        onTileSessionReset?.invoke()
    }

    /** 统一状态出口：更新 UI 状态 + 通知前台服务刷新文案。 */
    private fun setStatus(text: String) {
        status.value = text
        onStatusChanged?.invoke(text)
    }

    fun onPermissionDenied() {
        setStatus("蓝牙权限被拒绝，无法监听")
    }

    /** 0.37.0：向当前链路发送控制消息（LAN_INFO_REQ 等；非输入事件通道）。 */
    fun sendControl(message: FtMessage): Boolean = sender.send(message)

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
        val delayMs = RelistenPolicy.delayMs(listenRetryAttempt)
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
                FtMessage.Hello(
                    ProtocolConsts.PROTOCOL_VERSION,
                    caps = ProtocolConsts.CapsBits.ATTACHMENT or ProtocolConsts.CapsBits.AUDIO or
                        ProtocolConsts.CapsBits.CLIPBOARD_TABLES or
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
        // P0-1：stop() 与断线/切换共用同一收尾广播（此前漏 clipboard/audio/mic，
        // 且 activeLink 置空后 onLinkClosed 早退，导致音频焦点/AudioTrack/粘贴状态残留）。
        pipeline.onSessionDown(SessionCloseReason.USER_STOP)
        taskbarItems.value = emptyList()
        closeInputChannel()
        channel.value = null
        connectedAtMs.value = null
        transport.value = null
        keyboardLink.channel = null
        activeLink?.close()
        activeLink = null
        btServer?.close()
        btServer = null
        onTransportChanged?.invoke(null)
    }
}
