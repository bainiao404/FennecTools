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

    /** 本端观察到的会话建立时刻（0.32.0 连接页展示已连接时长；断线/停止清空）。 */
    val connectedAtMs = mutableStateOf<Long?>(null)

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

    /** 文件夹缩略图到货回调（0.36.0，app 装配层接 FolderThumbStore.onThumbReceived）。 */
    var onFolderThumb: ((thumbId: String, png: ByteArray) -> Unit)? = null

    /** 0.37.0 局域网端点信息（PC 在蓝牙会话内下发 LAN_INFO；由 LanController 处理）。 */
    var onLanInfo: ((StMessage.LanInfo) -> Unit)? = null

    private val mainHandler = Handler(Looper.getMainLooper())
    private val timeFormat = SimpleDateFormat("HH:mm:ss", Locale.US)
    private val adapter = (context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter
    private var btServer: RfcommServer? = null

    /** 当前活动链路（P1 仅 RFCOMM；P2 起局域网 TCP 共用）。 */
    @Volatile
    private var activeLink: LinkConnection? = null

    /** 0.8.0 文件互传控制器（不走 LinkInputChannel 事件队列；直调 LinkConnection.send 阻塞写=背压）。 */
    val fileTransfers = FileTransferController(
        context.applicationContext,
        mainHandler,
        log = { msg -> log(msg) },
        send = { msg -> fileSend(msg) },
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

    /** 监听重试计数（连接成功归零；驱动 2s×n 封顶 15s 的重听退避）。 */
    private var listenRetryAttempt = 0

    /** TASKBAR_ICON 分帧累积缓冲（0.24.0：按 iconId 分组防多图标交错；仅读循环线程访问）。 */
    private val taskbarIconBuffers = HashMap<String, java.io.ByteArrayOutputStream>()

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

    /** 文件互传发送出口（链路为空或写入异常都返回 false，调用方按链路断开处理）。 */
    private fun fileSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("FILE 消息发送失败: ${e.message}")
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

    /** 文件夹请求出口（0.36.0：LIST_REQ/ACTION/THUMB_REQ/PREVIEW_REQ；小帧直调阻塞写）。 */
    private fun folderSend(message: StMessage): Boolean {
        val link = activeLink ?: return false
        return try {
            link.send(message)
            true
        } catch (e: Exception) {
            log("FOLDER 消息发送失败: ${e.message}")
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
        setStatus("监听中…等待 PC 连接")
        peerCaps.value = Capabilities(textInject = false, clipboard = false, macros = false, consumer = false)

        var s: RfcommServer? = null
        s = RfcommServer(adapter, object : LinkListener {
            override fun onLinkEstablished(link: LinkConnection): Boolean {
                if (activeLink != null) {
                    log("拒绝并发链路: ${link.peerLabel}")
                    return false
                }
                log("PC 已连接: ${link.peerLabel}")
                listenRetryAttempt = 0
                setStatus("已连接: ${link.peerLabel}")
                activeLink = link
                sendHello(link)
                val ch = LinkInputChannel(
                    link,
                    Capabilities(textInject = false, clipboard = false, macros = false, consumer = false),
                )
                mainHandler.post {
                    // 每个会话新建通道；旧通道已在 onLinkClosed 清理
                    channel.value = ch
                    connectedAtMs.value = System.currentTimeMillis()
                    // IME 服务与 MainActivity 同进程，经 holder 共享通道
                    KeyboardChannelHolder.channel = ch
                }
                return true
            }

            override fun onFrame(link: LinkConnection, seq: Int, message: StMessage) {
                when (message) {
                    is StMessage.Hello -> {
                        log("HELLO: ${message.name} ver=${message.version} caps=0x${Integer.toHexString(message.caps)}")
                        val caps = Capabilities.fromMask(message.caps)
                        mainHandler.post {
                            peerCaps.value = caps
                            KeyboardChannelHolder.caps = caps
                        }
                    }
                    is StMessage.Ready -> log("PC READY（注入器就绪）")
                    is StMessage.Ping -> {
                        // 协议 §5：PING 自动回显 PONG（PC 端以此测 RTT）
                        try {
                            link.send(StMessage.Pong(message.timestamp))
                        } catch (e: Exception) {
                            log("回 PONG 失败: ${e.message}")
                        }
                        log("PING seq=$seq → 已回 PONG")
                    }
                    is StMessage.ClipboardSet, is StMessage.ClipboardImage -> clipboard.handleFrame(message)
                    is StMessage.FileOffer, is StMessage.FileAccept, is StMessage.FileData,
                    is StMessage.FileCancel, is StMessage.FileResult,
                    -> fileTransfers.handleFrame(message)
                    is StMessage.AudioCfg, is StMessage.AudioData, is StMessage.AudioStop ->
                        audio.handleFrame(message)
                    is StMessage.AudioReq, is StMessage.AudioStat -> Unit // 仅手机→PC 方向
                    is StMessage.MicStat, is StMessage.MicStop -> mic.handleFrame(message)
                    is StMessage.MicReq, is StMessage.MicCfg, is StMessage.MicData -> Unit // 仅手机→PC 方向
                    is StMessage.TaskbarSync -> {
                        // 全量快照语义：整体替换（0.24.0）；PC 端 diff 变化才发，本侧无脑替换
                        mainHandler.post {
                            taskbarItems.value = message.items
                            log("TASKBAR_SYNC count=${message.items.size}")
                        }
                    }
                    is StMessage.TaskbarIcon -> {
                        // 图标分帧累积到 FIN（同 CLIPBOARD_SET 模式；按 iconId 分组防交错）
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
                    is StMessage.FolderSync, is StMessage.FolderList, is StMessage.FolderResult,
                    is StMessage.FolderPreview -> folder.handleFrame(message)
                    is StMessage.FolderThumb -> {
                        // 缩略图分帧累积到 FIN（同 TASKBAR_ICON；按 thumbId 分组）；超 512KB 丢弃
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
                    is StMessage.ClipboardPasteAck -> clipboard.handleFrame(message) // 0.31.0 快捷粘贴结果
                    is StMessage.LanInfo -> onLanInfo?.invoke(message) // 0.37.0 局域网端点
                    is StMessage.LanInfoRequest -> Unit // 仅手机→PC 方向（本侧发送）
                    is StMessage.Bye -> log("PC 优雅断开 (reason=${message.reason})")
                    is StMessage.Unknown -> Unit // 兼容规则：未知类型丢弃
                    else -> Unit
                }
            }

            override fun onLinkClosed(link: LinkConnection, error: Exception?) {
                log("连接断开: ${error?.message ?: "对端正常关闭"}")
                // 半包残留清理，防止跨会话污染
                taskbarIconBuffers.clear()
                folderThumbBuffers.clear()
                // 0.36.0：文件夹根/列表/预览状态随会话失效
                folder.onDisconnected()
                // 0.30.0：剪贴板文本/图片半包清理
                clipboard.onDisconnected()
                // 0.8.0：文件互传状态重置 + 半成品丢弃（协议 §4 清理规则）
                fileTransfers.abort("连接断开")
                // 0.26.0：音频镜像复位回落 IDLE
                audio.onDisconnected()
                // 0.33.0：麦克风采集/编码停止（不发帧），UI 复位
                mic.onDisconnected()
                mainHandler.post {
                    if (activeLink === link) {
                        channel.value?.close()
                        channel.value = null
                        activeLink = null
                        connectedAtMs.value = null
                        KeyboardChannelHolder.channel = null
                        taskbarItems.value = emptyList() // 快照随会话失效（0.24.0）
                    }
                }
                // M4：serverSocket 常驻继续监听，等 PC 退避重连；仅用户主动停止时才算结束
                if (!listening.value) return  // stop() 已设置最终状态
                setStatus("连接断开，等待 PC 重连…")
            }

            override fun onTransportFailed(kind: LinkKind, error: Exception) {
                log("${kind.name} 监听失败: ${error.message}")
                if (!listening.value) {  // 用户主动停止：落终态
                    setStatus("监听失败")
                    btServer = null
                    return
                }
                // 蓝牙开关/适配器异常：退避重试，前台服务保活下自动恢复监听
                scheduleRelisten()
            }
        })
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
     * 协议 §5：双方各自立即发 HELLO。caps=FILE|AUDIO|CLIPBOARD_IMAGE：手机端 0.8.0 起具备文件互传能力、
     * 0.26.0 起具备音频镜像播放能力（MediaCodec AAC 全设备标配）、
     * 0.30.0 起具备剪贴板图片接收能力（BitmapFactory 全设备标配）——PC 端据此决定是否推图；
     * 0.31.0 起具备快捷粘贴发起能力（CLIPBOARD_PASTE，声明自身角色，供 PC 端展示）；
     * 0.33.0 起具备麦克风采集/编码能力（MIC，MediaCodec AAC 编码全设备标配；运行时权限另门控）。
     */
    private fun sendHello(link: LinkConnection) {
        try {
            link.send(
                StMessage.Hello(
                    ProtocolConsts.PROTOCOL_VERSION,
                    caps = ProtocolConsts.CapsBits.FILE or ProtocolConsts.CapsBits.AUDIO or
                        ProtocolConsts.CapsBits.CLIPBOARD_IMAGE or ProtocolConsts.CapsBits.CLIPBOARD_PASTE or
                        ProtocolConsts.CapsBits.MIC or ProtocolConsts.CapsBits.FOLDER or
                        ProtocolConsts.CapsBits.LAN,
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
        setStatus("已停止")
        fileTransfers.abort("已停止")
        folder.onDisconnected()
        folderThumbBuffers.clear()
        taskbarIconBuffers.clear()
        channel.value?.close()
        channel.value = null
        connectedAtMs.value = null
        KeyboardChannelHolder.channel = null
        activeLink?.close()
        activeLink = null
        btServer?.close()
        btServer = null
    }
}
