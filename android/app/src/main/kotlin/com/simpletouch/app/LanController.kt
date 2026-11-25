package com.simpletouch.app

import android.os.Build
import android.os.Handler
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.net.LanAuthException
import com.simpletouch.net.LanClient
import com.simpletouch.net.LanCredentials
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import com.simpletouch.transport.LinkConnection
import com.simpletouch.transport.LinkKind
import com.simpletouch.transport.LinkListener
import java.util.concurrent.Executors

/**
 * 0.37.0 局域网直连控制器（手机 = Client）：
 * - 处理 PC 在蓝牙会话下发的 LAN_INFO（发现地址/端口/配对状态）；
 * - 首次配对/重新配对：LanClient.authenticate（配对码 → 设备令牌），保存 settings.lanPairs；
 * - P3 不做自动连接/业务会话（P5 接 SessionController 双源仲裁）。
 */
class LanController(
    private val settings: SettingsStore,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    private val sendControl: (StMessage) -> Boolean,
) {
    /** PC 最近下发的 LAN_INFO。 */
    val info = mutableStateOf<StMessage.LanInfo?>(null)

    /** 配对请求进行中。 */
    val pairing = mutableStateOf(false)

    /** 最近一次错误（UI 显示；成功后清空）。 */
    val error = mutableStateOf<String?>(null)

    /** 状态摘要（UI 卡片）：启动时按已配对簿初始化，避免「管理 1 / 未配对」自相矛盾。 */
    val status = mutableStateOf(
        when {
            settings.lanPairs.isEmpty() -> "未配对"
            settings.lanPairs.size == 1 -> "已配对: ${settings.lanPairs.first().name}"
            else -> "已配对: ${settings.lanPairs.size} 台 PC"
        }
    )

    val pairs: List<LanPair> get() = settings.lanPairs

    private val executor = Executors.newSingleThreadExecutor { r ->
        Thread(r, "simpletouch-lan").apply { isDaemon = false }
    }

    /** SessionController 在蓝牙读线程收到 LAN_INFO 后调用。 */
    fun onLanInfo(message: StMessage.LanInfo) {
        mainHandler.post {
            info.value = message
            val listening = message.flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
            val pairingEnabled = message.flags and ProtocolConsts.Lan.FLAG_PAIRING_ENABLED != 0
            val existing = settings.lanPairs.firstOrNull { it.pcId == message.pcId }
            if (existing != null) {
                val addresses = if (message.addresses.isNotEmpty()) message.addresses else existing.addresses
                val port = if (message.port > 0) message.port else existing.port
                if (addresses != existing.addresses || port != existing.port || message.name != existing.name) {
                    settings.upsertLanPair(
                        existing.copy(name = message.name, addresses = addresses.take(4), port = port)
                    )
                }
                status.value = if (listening) "已配对: ${message.name}" else "已配对: ${message.name}（PC 未监听）"
            } else {
                status.value = when {
                    !listening -> "PC 未启用局域网"
                    !pairingEnabled -> "PC 未启用配对"
                    message.addresses.isEmpty() -> "PC 地址未知"
                    else -> "发现 PC: ${message.name}"
                }
            }
            if (pairing.value) {
                // 配对过程中即使收到 INFO 也不覆盖进度状态
                return@post
            }
        }
    }

    /** 请求 PC 刷新 LAN_INFO（经当前蓝牙链路）。 */
    fun requestInfo(): Boolean = sendControl(StMessage.LanInfoRequest)

    /**
     * 首次配对/重新配对：输入 PC 自定义配对码，认证成功后保存 pcId + 32B 令牌。
     * [onResult] 在主线程回调（success, message）。
     */
    fun pair(address: String, port: Int, pairingCode: String, onResult: (Boolean, String) -> Unit) {
        if (pairing.value) return
        val host = address.trim()
        val code = pairingCode.trim()
        if (host.isEmpty()) {
            onResult(false, "请输入 PC 地址")
            return
        }
        if (port !in 1..65535) {
            onResult(false, "端口需为 1–65535")
            return
        }
        if (!isValidPairCode(code)) {
            onResult(false, "配对码需 6–32 位 ASCII 字母/数字")
            return
        }
        val deviceId = settings.lanDeviceId
        if (deviceId.length != 32) {
            onResult(false, "设备身份未初始化，请重启 App")
            return
        }

        pairing.value = true
        error.value = null
        executor.execute {
            try {
                val auth = LanClient(NoopListener).authenticate(
                    address = host,
                    port = port,
                    credentials = LanCredentials(pairingCode = code),
                    deviceIdHex = deviceId,
                    deviceName = Build.MODEL ?: "Android",
                    expectedPcId = null,
                )
                val token = auth.token
                if (token == null || token.size != 32) {
                    throw LanAuthException(ProtocolConsts.Lan.AuthError.AUTH_FAILED, "配对响应缺少令牌")
                }
                mainHandler.post {
                    val existing = settings.lanPairs.firstOrNull { it.pcId == auth.pcId }
                    val addresses = ((existing?.addresses ?: emptyList()) + host).distinct().take(4)
                    settings.upsertLanPair(
                        LanPair(
                            pcId = auth.pcId,
                            name = auth.pcName,
                            addresses = addresses,
                            port = port,
                            token = token,
                            lastTransport = "lan",
                            lastUsedAt = System.currentTimeMillis(),
                        )
                    )
                    settings.updateLastPcId(auth.pcId)
                    pairing.value = false
                    error.value = null
                    status.value = "已配对: ${auth.pcName}"
                    log("LAN 配对成功: ${auth.pcName}（${auth.pcId.take(8)}…）")
                    onResult(true, "配对成功")
                }
            } catch (e: LanAuthException) {
                val text = when (e.code) {
                    ProtocolConsts.Lan.AuthError.AUTH_FAILED -> "配对码错误或设备未授权"
                    ProtocolConsts.Lan.AuthError.PAIRING_DISABLED -> "PC 未启用配对"
                    ProtocolConsts.Lan.AuthError.RATE_LIMITED -> "配对尝试过多，请稍后再试"
                    ProtocolConsts.Lan.AuthError.BUSY -> "PC 正忙（已有其他设备在线）"
                    else -> "协议/版本错误"
                }
                mainHandler.post {
                    pairing.value = false
                    error.value = text
                    log("LAN 配对失败: code=${e.code}")
                    onResult(false, text)
                }
            } catch (e: Exception) {
                val text = "无法连接 PC（检查地址/防火墙/同一局域网）"
                mainHandler.post {
                    pairing.value = false
                    error.value = text
                    log("LAN 配对失败: ${e.message ?: e.javaClass.simpleName}")
                    onResult(false, text)
                }
            }
        }
    }

    fun forget(pcId: String) {
        settings.removeLanPair(pcId)
        mainHandler.post {
            status.value = when {
                settings.lanPairs.isEmpty() -> "未配对"
                else -> "已配对: ${settings.lanPairs.size} 台 PC"
            }
        }
        log("LAN 已忘记配对: $pcId")
    }

    /** 配对弹层预填地址（LAN_INFO 优先，其次已配对项）。 */
    fun suggestedEndpoint(): Pair<String, Int>? {
        val current = info.value
        if (current != null && current.addresses.isNotEmpty()) {
            return current.addresses.first() to current.port.coerceAtLeast(1)
        }
        val first = settings.lanPairs.firstOrNull()
        if (first != null && first.addresses.isNotEmpty()) {
            return first.addresses.first() to first.port
        }
        return null
    }

    private fun isValidPairCode(code: String): Boolean =
        code.length in 6..32 && code.all {
            it in '0'..'9' || it in 'A'..'Z' || it in 'a'..'z'
        }

    /** authenticate 不使用回调；保持 LinkListener 接口完整。 */
    private object NoopListener : LinkListener {
        override fun onLinkEstablished(link: LinkConnection): Boolean = false
        override fun onFrame(link: LinkConnection, seq: Int, message: StMessage) = Unit
        override fun onLinkClosed(link: LinkConnection, error: Exception?) = Unit
        override fun onTransportFailed(kind: LinkKind, error: Exception) = Unit
    }
}