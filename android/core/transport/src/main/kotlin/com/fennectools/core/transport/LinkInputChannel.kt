package com.fennectools.core.transport

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.InputChannel
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.protocol.TextFrameSplitter
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.util.concurrent.atomic.AtomicInteger

/** 非移动事件队列上限：正常输入远低于此值；满即说明链路/消费者严重阻塞。 */
internal const val INPUT_QUEUE_CAPACITY = 256

/**
 * InputChannel 的统一链路实现（0.37.0 P1 自 RfcommChannel 平移）：
 * 语义事件 → 协议消息 → [LinkConnection]（RFCOMM / 局域网 TCP 共用）。
 *
 * 线程模型：
 * - [send] 非阻塞，可在手势回调/主线程直接调用；
 * - PointerMove 只做增量累积（锁保护），由 16ms 定时循环合并发送（§4 数据流设计）；
 * - GamepadAxis 同走 16ms 循环的**最新值槽位**（0.23.0：状态帧合并限频 ≤62.5 帧/s，
 *   仅保留最新值、与上次已发值相同则跳过——丢旧保新，多摇杆组件并发安全）；
 * - 其余事件进**有界**内部队列（[INPUT_QUEUE_CAPACITY]），由单消费者协程按序发送
 *   （保证 down→up 等顺序）；链路阻塞导致队列满时丢弃新事件并计数，防止
 *   历史 256MB/ANR 的无界堆积（M4 复盘）。
 */
class LinkInputChannel(
    private val link: LinkConnection,
    override val capabilities: Capabilities,
) : InputChannel {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val queue = Channel<InputEvent>(INPUT_QUEUE_CAPACITY)
    private val dropped = AtomicInteger(0)
    private val lock = Any()
    private var accX = 0f
    private var accY = 0f

    /** GAMEPAD_AXIS 最新值槽位（pendingAxis=true 表示槽位有待发值；last*=上次已发值用于同值跳过）。 */
    private var pendingAxisX = 0
    private var pendingAxisY = 0
    private var pendingAxis = false
    private var lastAxisX = 0
    private var lastAxisY = 0

    /** 上一次派发的按键 down（用于识别快速 down→up 点按对，M1 已知问题 #2）。仅单消费者协程访问。 */
    private var lastDownButton = -1
    private var lastDownDispatchNanos = 0L

    @Volatile
    private var running = true

    init {
        // 16ms 移动/轴值合并循环
        scope.launch {
            while (isActive && running) {
                delay(FLUSH_INTERVAL_MS)
                val (dx, dy) = synchronized(lock) {
                    val x = accX; val y = accY; accX = 0f; accY = 0f
                    x to y
                }
                if (dx != 0f || dy != 0f) {
                    val ok = runCatching { sendMove(dx, dy) }
                    if (ok.isFailure) running = false
                }
                // 轴值状态帧：取最新值槽位，与上次已发值相同则跳过（零冗余帧）
                val axis = synchronized(lock) {
                    if (pendingAxis) {
                        pendingAxis = false
                        pendingAxisX to pendingAxisY
                    } else {
                        null
                    }
                }
                if (axis != null && (axis.first != lastAxisX || axis.second != lastAxisY)) {
                    val ok = runCatching { link.send(FtMessage.GamepadAxis(axis.first, axis.second)) }
                    if (ok.isFailure) {
                        running = false
                    } else {
                        lastAxisX = axis.first
                        lastAxisY = axis.second
                    }
                }
            }
        }
        // 非移动事件单消费者
        scope.launch {
            while (isActive && running) {
                val event = queue.receiveCatching().getOrNull() ?: break
                val ok = runCatching { dispatch(event) }
                if (ok.isFailure) running = false
            }
        }
    }

    override fun send(event: InputEvent) {
        // 通道已死（发送失败/已关闭）时丢弃事件，避免消费者不在时继续堆积。
        if (!running) return
        when (event) {
            is InputEvent.PointerMove -> synchronized(lock) {
                accX += event.dx
                accY += event.dy
            }
            is InputEvent.GamepadAxis -> synchronized(lock) {
                pendingAxisX = event.x
                pendingAxisY = event.y
                pendingAxis = true
            }
            else -> {
                val result = queue.trySend(event)
                if (result.isFailure) {
                    if (result.isClosed) running = false
                    else dropped.incrementAndGet()
                }
            }
        }
    }

    /** 队列满丢弃的事件数（诊断用；正常情况下恒 0）。 */
    val droppedEventCount: Int get() = dropped.get()

    private suspend fun dispatch(event: InputEvent) {
        when (event) {
            is InputEvent.PointerButton -> {
                val now = System.nanoTime()
                // 快速 down→up 点按对（<150ms）在中间补 45ms 间隙，避免同毫秒 down/up 被应用吞掉。
                // 注意：BT 链路可能把相邻小帧合并送达（见开发期验收归档 _dev/docs/archive），PC 端注入侧还会兜底补足
                if (!event.down && event.button == lastDownButton &&
                    now - lastDownDispatchNanos < TAP_PAIR_NANOS
                ) {
                    delay(TAP_GAP_MS)
                }
                if (event.down) {
                    lastDownButton = event.button
                    lastDownDispatchNanos = System.nanoTime()
                }
                link.send(
                    FtMessage.MouseButton(
                        event.button,
                        if (event.down) ProtocolConsts.PressAction.DOWN else ProtocolConsts.PressAction.UP,
                    )
                )
            }
            is InputEvent.PointerScroll -> link.send(
                FtMessage.MouseScroll(
                    event.dx.coerceIn(-127, 127).toByte(),
                    event.dy.coerceIn(-127, 127).toByte(),
                )
            )
            is InputEvent.KeyPress -> link.send(
                FtMessage.Key(
                    event.hidUsage,
                    if (event.down) ProtocolConsts.PressAction.DOWN else ProtocolConsts.PressAction.UP,
                    event.mods,
                )
            )
            is InputEvent.HotkeyTrigger -> link.send(FtMessage.Hotkey(event.presetId))
            is InputEvent.ConsumerAction -> link.send(FtMessage.Hotkey(event.presetId))
            is InputEvent.HotkeyKeys -> link.send(FtMessage.HotkeyKeys(event.steps))
            is InputEvent.GamepadTap -> link.send(FtMessage.GamepadTap(event.buttonId))
            is InputEvent.GamepadBtn -> link.send(
                FtMessage.GamepadBtn(event.buttonId, event.down),
            )
            is InputEvent.GamepadAxis -> Unit // 走合并槽位路径，不会入队
            is InputEvent.TextInput -> sendText(event.text)
            is InputEvent.ClipboardApplyContent -> sendClipboardApplyContent(event.text)
            is InputEvent.PointerMove -> Unit // 走合并路径，不会入队
            // 0.24.0 任务栏镜像：动作/图标请求低频点击语义，直入 UNLIMITED FIFO（与点按同路径）
            is InputEvent.TaskbarAction -> link.send(FtMessage.TaskbarAction(event.id, event.action))
            is InputEvent.TaskbarIconRequest -> link.send(FtMessage.TaskbarIconRequest(event.iconIdHex))
            // 0.42.0 画布磁贴板：点按/图标请求同为低频点击语义，直入 FIFO
            is InputEvent.TileAction -> link.send(FtMessage.TileAction(event.boardId, event.tileId))
            is InputEvent.TileIconRequest -> link.send(FtMessage.TileIconRequest(event.iconIdHex))
        }
    }

    /** TEXT 分帧发送：TextFrameSplitter 保证码点边界（protocol.md §4），末帧带 FIN。 */
    private suspend fun sendText(text: String) {
        val frames = TextFrameSplitter.split(text)
        frames.forEachIndexed { index, chunk ->
            link.send(FtMessage.Text(fin = index == frames.lastIndex, chunk))
        }
    }

    /** 协议 v3：文本页草稿 → CLIPBOARD_APPLY_CONTENT（分帧，手机→PC）。 */
    private suspend fun sendClipboardApplyContent(text: String) {
        val reqId = clipboardApplyReqId.incrementAndGet().let { if (it == 0) 1 else it }
        val total = text.toByteArray(Charsets.UTF_8).size
        val frames = TextFrameSplitter.split(
            text,
            reservedBytes = ProtocolConsts.ClipboardTable.APPLY_HEADER_BYTES,
        )
        frames.forEachIndexed { index, chunk ->
            link.send(
                FtMessage.ClipboardApplyContent(
                    reqId = reqId,
                    kind = ProtocolConsts.ClipboardTable.KIND_TEXT,
                    total = total,
                    fin = index == frames.lastIndex,
                    data = chunk,
                ),
            )
        }
    }

    private val clipboardApplyReqId = AtomicInteger(0)

    private fun sendMove(dx: Float, dy: Float) {
        link.send(
            FtMessage.MouseMove(
                clampToShort(dx).toShort(),
                clampToShort(dy).toShort(),
            )
        )
    }

    fun close() {
        running = false
        queue.close()
        scope.cancel()
    }

    private fun clampToShort(v: Float): Int = v.toInt().coerceIn(Short.MIN_VALUE.toInt(), Short.MAX_VALUE.toInt())

    private companion object {
        const val FLUSH_INTERVAL_MS = 16L

        /** 点按 down/up 间隙（M1 验收报告建议 40–60ms） */
        const val TAP_GAP_MS = 45L

        /** 判定为同一次点按的 down→up 间隔上限（拖拽 down…up 间隔远大于此值，不插间隙） */
        const val TAP_PAIR_NANOS = 150_000_000L
    }
}